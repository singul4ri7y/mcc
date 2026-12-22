#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include "utils/map.h"
#include "status.h"
#include "mcc.h"

/* Hash functions. */
#include "utils/vendor/rapidhash/rapidhash.h"

#define XXH_ENABLE_AUTOVECTORIZE
#define XXH_INLINE_ALL
#include "utils/vendor/xxhash/xxhash.h"


/* No. of elements per bucket. Is not subjected to change anytime soon. Must be
   a power of 2. */
#define MAP_ELEMENTS_PER_BUCKET    32
/* Denotes empty control byte. */
#define MAP_EMPTY_CONTROL_BYTE     0xFFU
/* Denotes empty probe index. */
#define MAP_EMPTY_PROBE_IDX        (uint32_t) noid

/* Helper for not enough memory error. */
#define NOMEM(field, res, label)                           \
if((field) == NULL) { res = STATUS_NOMEM; goto label; }


/* Forward declarations. */
static status_t insertion(
    map_t *restrict map,

    const void *restrict key,
    const cuckoo_hash_t *restrict hash,
    const void *restrict value
);


#if defined(__AVX2__)
#include <immintrin.h>

static inline uint32_t match(const uint8_t *ctrl, uint8_t looking_for) {
    const __m256i bucket = _mm256_loadu_si256((const __m256i *) ctrl);
    const __m256i needle = _mm256_set1_epi8((char) looking_for);
    return (uint32_t) _mm256_movemask_epi8(_mm256_cmpeq_epi8(bucket, needle));
}

#elif defined(__SSE4_1__) || defined(__SSE2__)
#include <immintrin.h>

static inline uint32_t match(const uint8_t *ctrl, uint8_t looking_for) {
    const __m128i needle = _mm_set1_epi8((char) looking_for);
    const __m128i bucket_lo = _mm_loadu_si128((const __m128i *) ctrl);
    const __m128i bucket_hi = _mm_loadu_si128((const __m128i *) (ctrl + 16));

    uint32_t m_lo = _mm_movemask_epi8(_mm_cmpeq_epi8(bucket_lo, needle));
    uint32_t m_hi = _mm_movemask_epi8(_mm_cmpeq_epi8(bucket_hi, needle));

    return m_lo | (m_hi << 0x10);
}

#else

static inline uint32_t match(const uint8_t *ctrl, uint8_t looking_for) {
    uint32_t mask = 0;
    for(unsigned i = 0; i < MAP_ELEMENTS_PER_BUCKET; i++)
        mask |= (uint32_t) (ctrl[i] == looking_for) << i;

    return mask;
}

#endif


/* Returns bucket index from hash. */
static inline uint32_t bucket(const map_t *restrict map, map_hash_t hash) {
    return hash & (map->nbuckets - 1);
}

/* Returns fingerprint of a hash (first 7-bit of hash). */
static inline uint8_t fingerprint(map_hash_t hash) {
    int shift = 0x39;  /* 57 */
    uint8_t fprint = (hash >> shift) & 0x7F;

    /* If our fingerprint results 0x7F and it's second hash, the control byte
       will result 0xFF, which denotes empty control byte. So, try avoiding that
       if possible. */
    /* This loop is simply moving around the 7-bit fingerprint window from MSB
       to LSB. */
    while(fprint == 0x7F && --shift)
        fprint = (hash >> shift) & 0x7F;

    /* If the fingerprint still ends up 0xFF, we have a serious problem because
       it denotes empty slot in a bucket. Instead set it to 0x00, which is
       better tradeoff. */
    if(fprint == 0xFF)
        fprint = 0x00;

    return fprint;
}

/* Free string keys. */
static inline void strkfree(map_t *restrict map) {
    if(!map->is_str_key || map->keys == NULL) goto end;

    char **keys = (char **) map->keys;
    size_t count = (size_t) map->nbuckets * MAP_ELEMENTS_PER_BUCKET;
    for(size_t i = 0; i < count; i++) {
        if(map->ctrl[i] == MAP_EMPTY_CONTROL_BYTE) continue;
        free(keys[i]);
    }

end:
    return;
}

/* Returns all the hash matched indicies. Generally it's only 1 index (provided
   that we are using good hashing functions) and in absolute worst case 32 (for
   a 32 element bucket). */
/* First find the appropriate bucket, match the fingerprint(s), return
   indicies from the bitset. */
static void find(
    const map_t *restrict map,
    uint32_t *restrict indicies,  /* must be 33 elements for worst case */
    map_hash_t hash,
    bool first_hash
) {
    memset(indicies, 0xFF, (MAP_ELEMENTS_PER_BUCKET + 1) * sizeof(*indicies));

    size_t offset = bucket(map, hash) * MAP_ELEMENTS_PER_BUCKET;
    uint8_t look_for = fingerprint(hash);
    if(!first_hash) look_for |= (1 << 0x07);

    /* Get the match bitmasks. LSB is the first element. */
    uint32_t mask = match(map->ctrl + offset, look_for);

    int stride = 0;
    int idx_loc = 0;
    while(mask) {
        /* We have a match fingerprint in this bucket element. Now try matching
           the hash. */
        if(mask & 0x01) {
            uint32_t index = (uint32_t) offset + idx_loc;
            const cuckoo_hash_t *hashset = &map->hash[index];

            if(hashset->x == hash || hashset->y == hash)
                indicies[stride++] = index;
        }

        mask >>= 0x01;
        idx_loc++;
    }
}

/* Fetches value if we have a key match. */
static inline void *fetch(
    const map_t *restrict map,
    const void *restrict key, size_t size,
    const uint32_t *restrict probe
) {
    void *res = NULL;
    while(*probe != MAP_EMPTY_PROBE_IDX) {
        void *matched_key = (char *) map->keys + (size_t) *probe * map->key_n;
        /* We have found our key. */
        if(map->eq(key, matched_key, size)) {
            res = (char *) map->values + (*probe * map->value_n);
            goto end;
        }

        probe++;
    }

end:
    return res;
}

/* Updates value if we have a key match. */
static inline bool existing(
    const map_t *restrict map,
    const void *restrict key, size_t size,
    const void *restrict value,
    const uint32_t *restrict probe
) {
    bool updated = false;
    while(*probe != MAP_EMPTY_PROBE_IDX) {
        void *matched_key = (char *) map->keys + (size_t) *probe * map->key_n;
        /* Key found, update value. */
        if(map->eq(key, matched_key, size)) {
            memcpy((char *) map->values + (*probe * map->value_n), value,
                map->value_n);

            updated = true;
            goto end;
        }

        probe++;
    }

end:
    return updated;
}

/* Removes a key pair if we have a match. Returns true on successful removal. */
static inline bool remove(
    map_t *restrict map,
    const void *restrict key, size_t size,
    const uint32_t *restrict probe
) {
    bool res = false;
    while(*probe != MAP_EMPTY_PROBE_IDX) {
        void *matched_key = (char *) map->keys + (size_t) *probe * map->key_n;
        /* Key found. */
        if(map->eq(key, matched_key, size)) {
            /* Obliterate control byte. */
            map->ctrl[*probe] = MAP_EMPTY_CONTROL_BYTE;
            /* Clear string allocation if string type map. */
            if(map->is_str_key) free(*(void **) matched_key);

            res = true;
            goto end;
        }

        probe++;
    }

end:
    return res;
}

/* Lookup a key. Returns the lookup value. */
static void *lookup(
    const map_t *restrict map,
    const void *restrict key, size_t size,
    const cuckoo_hash_t *restrict hash
) {
    void *res = NULL;
    uint32_t indicies[MAP_ELEMENTS_PER_BUCKET + 1] = { 0 };

    /* Try first hash. */
    find(map, indicies, hash->x, true);
    res = fetch(map, key, size, indicies);
    if(res != NULL) goto end;

    /* Now second hash. */
    find(map, indicies, hash->y, false);
    res = fetch(map, key, size, indicies);

end:
    return res;
}

/* Updates an already existing key. Similar to lookup subroutine. */
static void update(
    map_t *restrict map,
    const void *restrict key, size_t size,
    const cuckoo_hash_t *restrict hash,
    const void *restrict value
) {
    uint32_t indicies[MAP_ELEMENTS_PER_BUCKET + 1] = { 0 };

    /* Try first hash. */
    find(map, indicies, hash->x, true);
    bool updated = existing(map, key, size, value, indicies);
    if(updated) goto end;

    /* Now second hash. */
    find(map, indicies, hash->y, false);
    existing(map, key, size, value, indicies);

end:
    return;
}

/* Map table rehash. Doubles the bucket count, other than that all the rules of
   rehashing applies. */
static status_t rehash(map_t *restrict map) {
    status_t res = STATUS_OK;

    if(map->nbuckets > (UINT32_MAX >> 0x01)) {
        res = STATUS_NOMEM;
        goto end;
    }

    /* Create a new mirror map with larger bucket counts. */
    map_t grown = *map;
    grown.nbuckets = (map->nbuckets << 0x01);
    grown.hash = NULL;
    grown.ctrl = NULL;
    grown.keys = NULL;
    grown.values = NULL;

    size_t old_elem_count = (size_t) map->nbuckets * MAP_ELEMENTS_PER_BUCKET;
    size_t new_elem_count = (size_t) grown.nbuckets * MAP_ELEMENTS_PER_BUCKET;

    grown.hash = malloc(new_elem_count * sizeof(*grown.hash));
    NOMEM(grown.hash, res, shit);

    grown.ctrl = malloc(new_elem_count * sizeof(*grown.ctrl));
    NOMEM(grown.ctrl, res, shit);
    memset(grown.ctrl, MAP_EMPTY_CONTROL_BYTE, new_elem_count *
        sizeof(*grown.ctrl));

    /* Extra key elements for temporary usage during insertion. */
    grown.keys = malloc((new_elem_count + 2) * map->key_n);
    NOMEM(grown.keys, res, shit);

    /* Extra value elements same as keys. */
    grown.values = malloc((new_elem_count + 2) * map->value_n);
    NOMEM(grown.values, res, shit);

    /* Now reinsert the key-value pairs with newly computed buckets (due to
     * change in size). */
    for(size_t i = 0; i < old_elem_count; i++) {
        if(map->ctrl[i] == MAP_EMPTY_CONTROL_BYTE) continue;

        res = insertion(&grown,
            (const char *) map->keys + (i * map->key_n),
            &map->hash[i],
            (const char *) map->values + (i * map->value_n));
        if(!STATUS_ISOK(res)) goto shit;
    }

    /* Copy out the scratch slots. */
    new_elem_count = (size_t) grown.nbuckets * MAP_ELEMENTS_PER_BUCKET;
    memcpy((char *) grown.keys + new_elem_count * map->key_n,
        (const char *) map->keys + old_elem_count * map->key_n,
        2 * map->key_n);
    memcpy((char *) grown.values + new_elem_count * map->value_n,
        (const char *) map->values + old_elem_count * map->value_n,
        2 * map->value_n);

    /* Table successfully rehashed. */
    free(map->ctrl);
    free(map->hash);
    free(map->keys);
    free(map->values);

    *map = grown;
    goto end;

shit:
    free(grown.ctrl);
    free(grown.hash);
    free(grown.keys);
    free(grown.values);

end:
    return res;
}

/* Inject a value into the map. Returns true for cuckoo eviction. */
static inline bool inject(
    map_t *restrict map,
    const void *restrict key,
    const cuckoo_hash_t *restrict hash,
    const void *restrict value,
    bool is_first_hash,

    /* To store evicted  */
    void *restrict evict_key, void *restrict evict_value,
    cuckoo_hash_t *restrict evict_hash,
    bool *evict_is_first_hash
) {
    bool evicted = false;

    map_hash_t hash_in_use = is_first_hash ? hash->x : hash->y;
    uint8_t control_byte = fingerprint(hash_in_use);
    if(!is_first_hash) control_byte |= (1 << 0x07);

    size_t offset = bucket(map, hash_in_use) * MAP_ELEMENTS_PER_BUCKET;
    size_t insertion_offset = 0;

    /* Search for empty slots in the bucket. */
    uint32_t mask = match(map->ctrl + offset, MAP_EMPTY_CONTROL_BYTE);
    /* No emtpy slot in bucket, we need to evict the last element. */
    if(mask == 0) {
        evicted = true;

        size_t eviction_offset = offset + MAP_ELEMENTS_PER_BUCKET - 1;
        memcpy(evict_key, (const char *) map->keys + eviction_offset *
            map->key_n, map->key_n);
        memcpy(evict_value, (const char *) map->values + eviction_offset *
            map->value_n, map->value_n);
        memcpy(evict_hash, map->hash + eviction_offset, sizeof(cuckoo_hash_t));
        *evict_is_first_hash = !(map->ctrl[eviction_offset] >> 0x07);

        insertion_offset = eviction_offset;
    } else {
        int idx_loc = 0;
        while(mask) {
            if(mask & 0x01) {
                insertion_offset = offset + idx_loc;
                break;
            }

            mask >>= 0x01;
            idx_loc++;
        }
    }

    /* Insertion procedure. */
    map->ctrl[insertion_offset] = control_byte;
    memcpy(map->hash + insertion_offset, hash, sizeof(cuckoo_hash_t));
    memcpy((char *) map->keys + insertion_offset * map->key_n, key,
        map->key_n);
    memcpy((char *) map->values + insertion_offset * map->value_n, value,
        map->value_n);

    return evicted;
}

/* Insertion loop based on maximum kicks. */
static status_t insertion(
    map_t *restrict map,
    const void *restrict key,
    const cuckoo_hash_t *restrict hash,
    const void *restrict value
) {
    status_t res = STATUS_OK;

    /* First insertion. */
    size_t offset = map->nbuckets * MAP_ELEMENTS_PER_BUCKET;  /* total elem. */
    cuckoo_hash_t evict_hash = { 0 };
    bool evict_is_first_hash = false;
    void *evict_key = (char *) map->keys + offset * map->key_n;
    void *evict_value = (char *) map->values + offset * map->value_n;
    bool evicted = inject(map, key, hash, value, true, evict_key, evict_value,
        &evict_hash, &evict_is_first_hash);

    /* Temporary values to store insertion parameters. */
    cuckoo_hash_t inject_hash = evict_hash;
    void *inject_key = (char *) map->keys + (offset + 1) * map->key_n;
    void *inject_value = (char *) map->values + (offset + 1) * map->value_n;
    int kicks = map->kicks;

    while(evicted && kicks) {
        inject_hash = evict_hash;
        memcpy(inject_key, evict_key, map->key_n);
        memcpy(inject_value, evict_value, map->value_n);

        /* Now try injecting the kick value back to the map, but this time
           with alternate hash. */
        evicted = inject(map, inject_key, &inject_hash, inject_value,
            evict_is_first_hash ^ 0x01, evict_key, evict_value, &evict_hash,
            &evict_is_first_hash);

        kicks--;
    }

    /* We ran out of our maximum kicks. */
    if(evicted) {
        res = rehash(map);
        if(!STATUS_ISOK(res)) goto end;

        /* Rehash changes the bucket count, hence recompute the scratch location
           to avoid the [might-be] dangling pointer. */
        offset = map->nbuckets * MAP_ELEMENTS_PER_BUCKET;
        evict_key = (char *) map->keys + offset * map->key_n;
        evict_value = (char *) map->values + offset * map->value_n;
        inject_key = (char *) map->keys + (offset + 1) * map->key_n;
        inject_value = (char *) map->values + (offset + 1) * map->value_n;

        inject_hash = evict_hash;
        memcpy(inject_key, evict_key, map->key_n);
        memcpy(inject_value, evict_value, map->value_n);

        res = insertion(map, inject_key, &inject_hash, inject_value);
    }

end:
    return res;
}

/* Delete a key/value pair. */
static bool deletion(
    map_t *restrict map,
    const void *restrict key, size_t size,
    const cuckoo_hash_t *restrict hash
) {
    bool res = false;
    uint32_t indicies[MAP_ELEMENTS_PER_BUCKET + 1] = { 0 };

    /* Try first hash. */
    find(map, indicies, hash->x, true);
    res = remove(map, key, size, indicies);
    if(res) goto end;

    /* No luck with first hash. */
    find(map, indicies, hash->y, false);
    res = remove(map, key, size, indicies);

end:
    return res;
}

/* Our first hashing function, uses rapidhash. */
static map_hash_t first_hasher(const void *restrict key, size_t size) {
    return (map_hash_t) rapidhash(key, size);
}

/* Second hashing function, uses xxhash3. */
static map_hash_t second_hasher(const void *restrict key, size_t size) {
    return (map_hash_t) XXH3_64bits(key, size);
}

/* Perform both hashes on a key. */
#define GOLDEN_RATIO_U64    0x3FF9E3779B97F4A8ULL
static void hashout(
    const map_t *restrict map,
    const void *restrict key, size_t size,
    cuckoo_hash_t *restrict hash
) {
    hash->x = 0ULL;
    hash->y = 0ULL;

    /* Perform initial hash. */
    if(map->hasher != NULL) {
        map_key_t init_hash = map->hasher(key, size);
        hash->x = first_hasher(&init_hash, sizeof(map_key_t));
        hash->y = second_hasher(&init_hash, sizeof(map_key_t));
    } else {
        hash->x = first_hasher(key, size);
        hash->y = second_hasher(key, size);
    }

    /* Even though we are using two different hasing algorithm, there might be
       one in a quadrillion chance (or maybe less) that two hashes are the
       same. Account for that. */
    if(hash->x == hash->y)
        hash->y = hash->x ^ GOLDEN_RATIO_U64;
}


/* Create a hash map. */
status_t map_create(
    map_t *restrict map,
    initial_hash_fn initial_hasher, equality_fn eq,
    uint32_t key_n, uint32_t value_n, uint32_t kicks,
    bool is_str_key
) {
    status_t res = STATUS_OK;
    if(map == NULL || eq == NULL) {
        res = STATUS_NOARG;
        goto end;
    }

    if(value_n == 0 || kicks > MAP_MAX_CUCKOO_KICK_COUNT) {
        res = STATUS_INVARG;
        goto end;
    }

    if(!is_str_key && key_n == 0) {
        res = STATUS_INVARG;
        goto end;
    }

    memset(map, 0, sizeof(*map));
    /* Functions. */
    map->hasher = initial_hasher;
    map->eq = eq;
    /* Key-value sizes. */
    map->key_n = (is_str_key && key_n != sizeof(void *)) ? sizeof(void *) :
        key_n;
    map->value_n = value_n;
    map->kicks = (kicks != 0) ? kicks : MAP_DEFAULT_CUCKOO_KICK_COUNT;
    map->nbuckets = MAP_INIT_BUCKET_COUNT;
    map->is_str_key = is_str_key;  /* is map a string map? */

    size_t element_count = (size_t) map->nbuckets * MAP_ELEMENTS_PER_BUCKET;
    /* Cuckoo neighboring hashes. */
    map->hash = (cuckoo_hash_t *) malloc(element_count * sizeof(cuckoo_hash_t));
    NOMEM(map->hash, res, fail);

    /* Control bytes. */
    map->ctrl = (uint8_t *) malloc(element_count * sizeof(*map->ctrl));
    NOMEM(map->ctrl, res, fail);
    memset(map->ctrl, MAP_EMPTY_CONTROL_BYTE, element_count *
        sizeof(*map->ctrl));

    /* Keys. Extra key is used as temporary evicted key holder during
       insertion. */
    map->keys = malloc((element_count + 2) * map->key_n);
    NOMEM(map->keys, res, fail);

    /* Data/values. Extra value is used as temporary evicted value holder
       during insertion, same as key. */
    map->values = malloc((element_count + 2) * map->value_n);
    NOMEM(map->values, res, fail);

    goto end;

fail:
    free(map->ctrl);
    free(map->hash);
    free(map->keys);
    free(map->values);

end:
    return res;
}

/* String (or buffer like keys with termination) equality function. */
bool map_str_eq_fn(
    const void *restrict key,
    const void *restrict matched_key,
    size_t size
) {
    bool res = false;
    if(key == NULL || matched_key == NULL || size == 0)
        goto end;

    res = !memcmp(key, *(const char **) matched_key, size * sizeof(char));

end:
    return res;
}

/* Insert a value into the map with given key. */
status_t map_set(
    map_t *restrict map,
    const void *restrict key, size_t size,
    const void *restrict value
) {
    status_t res = STATUS_OK;
    if(map == NULL || key == NULL || size == 0 || value == NULL) {
        res = STATUS_NOARG;
        goto end;
    }

    if(!map->is_str_key && map->key_n != size) {
        res = STATUS_INVARG;
        goto end;
    }

    cuckoo_hash_t hash = { 0 };
    hashout(map, key, size, &hash);
    if(lookup(map, key, size, &hash) != NULL) {
        update(map, key, size, &hash, value);
        goto end;
    }

    void *suppliment = NULL;
    if(map->is_str_key) {
        suppliment = malloc(size * sizeof(char));
        if(suppliment == NULL) {
            res = STATUS_NOMEM;
            goto end;
        }

        memcpy(suppliment, key, size * sizeof(char));
        key = &suppliment;
    }

    res = insertion(map, key, &hash, value);
    if(!STATUS_ISOK(res) && map->is_str_key)
        free(suppliment);

end:
    return res;
}

/* Get a value from the map. If the key does not exists, returns NULL. */
void *map_get(const map_t *restrict map, const void *key, size_t size) {
    void *res = NULL;
    if(map == NULL || key == NULL || size == 0)
        goto end;

    if(!map->is_str_key && map->key_n != size)
        goto end;

    cuckoo_hash_t hash = { 0 };
    hashout(map, key, size, &hash);
    res = lookup(map, key, size, &hash);

end:
    return res;
}

/* Delete a value from the map. Returns true on successful removal. */
bool map_fuckoff(map_t *restrict map, const void *key, size_t size) {
    bool res = false;
    if(map == NULL || key == NULL || size == 0)
        goto end;

    if(!map->is_str_key && map->key_n != size)
        goto end;

    cuckoo_hash_t hash = { 0 };
    hashout(map, key, size, &hash);
    res = deletion(map, key, size, &hash);

end:
    return res;
}

/* Resets the entire hash map. */
void map_reset(map_t *restrict map) {
    if(map == NULL) goto end;

    /* Free string keys if used in map. */
    strkfree(map);

    size_t total_size = map->nbuckets * MAP_ELEMENTS_PER_BUCKET;
    memset(map->ctrl, MAP_EMPTY_CONTROL_BYTE, total_size * sizeof(char));

end:
    return;
}

/* Destroy a hash map. */
void map_release(map_t *restrict map) {
    if(map == NULL) goto end;

    /* Free string keys. */
    strkfree(map);

    if(map->hash != NULL) { free(map->hash); map->hash = NULL; }
    if(map->ctrl != NULL) { free(map->ctrl); map->ctrl = NULL; }
    if(map->keys != NULL) { free(map->keys); map->keys = NULL; }
    if(map->values != NULL) { free(map->values); map->values = NULL; }

end:
    return;
}
