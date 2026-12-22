/*
 * 2-level swiss-like bucketized cuckoo hash table.
 * Works by first computing an initial hash of the key [of any type] which is
 * easier on the CPU. That hash in turn is used as a key with two different
 * stronger hash function generating unique hashes [almost] for two levels.
 *
 * This initial hashing idea allows us to support different types of keys as
 * well as use more efficient version of hash functions we are using.
 *
 * We are using rapidhash (https://github.com/Nicoshev/rapidhash) and
 * xxh3 (https://github.com/cyan4973/xxhash) as our hash functions.
 *
 * First bit of control byte dictates which hash is in use. 0 means first hash,
 * 1 means second. Rest 7 bits are fingerprint. All bit set in control byte
 * is empty.
 *
 * Variable length keys are supported, but values has to be of fixed size. For
 * variable length argument, we use pointers as keys which points to separate
 * copy of the key buffer. Variable length keys or string keys don't store
 * termination character.
 */


#ifndef MCC_MAP_H
#define MCC_MAP_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include "status.h"


/* No. of initial buckets. */
#define MAP_INIT_BUCKET_COUNT            8
/* No. of cuckoo eviction iteration (kicks). */
#define MAP_DEFAULT_CUCKOO_KICK_COUNT    512
#define MAP_MAX_CUCKOO_KICK_COUNT        1024


/* Create a "string" map. */
#define MAP_CREATE(map, type)                               \
    map_create(map, NULL, map_str_eq_fn, sizeof(char *),    \
    sizeof(type), MAP_DEFAULT_CUCKOO_KICK_COUNT, true)

/* Set a value in the map against a string key. */
#define MAP_SET(map, key, value)                            \
    map_set(map, key, strlen(key), value)

/* Get a value from the map using string key. */
#define MAP_GET(map, key)                                   \
    map_get(map, key, strlen(key))

/* Remove a value from the map using string key. */
#define MAP_FUCKOFF(map, key)                               \
    map_fuckoff(map, key, strlen(key))


/* 'map_key_t' and 'map_hash_t' are interchangeable. */
typedef uint64_t map_hash_t;
typedef map_hash_t map_key_t;

/* Hash function and equality function type. */
typedef map_key_t (*initial_hash_fn)(const void *restrict data, size_t size);
typedef bool (*equality_fn)(const void *restrict key,
    const void *restrict matched_key, size_t size);

/* Two level hash per element. */
typedef struct cuckoo_hash {
    map_hash_t x, y;
} cuckoo_hash_t;

/* 2-level swiss-style bucketized cuckoo hash map. */
typedef struct map {
    initial_hash_fn hasher;   /* initial hash key generator */
    equality_fn eq;           /* Checks whether two keys are equal */

    cuckoo_hash_t *hash;      /* stores current and neighboring hashes */
    uint8_t *ctrl;            /* control bytes per bucket element */
    void *keys;               /* flatten bucket element key buffer */
    void *values;             /* flatten bucket element value data */

    uint64_t nbuckets : 32;   /* no of buckets */
    uint64_t key_n : 32;      /* per element key size */

    uint64_t value_n : 32;    /* per element value size */
    uint64_t kicks : 31;      /* no of cuckoo kicks before rehash. */
    uint64_t is_str_key : 1;  /* variable length keys, e.g. strings */
} map_t;


/* Create a hash map. */
status_t map_create(
    map_t *restrict map,
    initial_hash_fn initial_hasher, equality_fn equality_fn,
    uint32_t key_n, uint32_t value_n, uint32_t kicks,
    bool str_key
);

/* String (or buffer like keys with termination) equality function. */
bool map_str_eq_fn(
    const void *restrict key,
    const void *restrict matched_key,
    size_t size
);

/* Insert a value into the map with given key. */
status_t map_set(
    map_t *restrict map,
    const void *restrict key, size_t size,
    const void *restrict value
);

/* Get a value from the map. If the key does not exists, returns NULL. */
void *map_get(const map_t *restrict map, const void *key, size_t size);

/* Delete a value from the map. Returns true on successful removal. */
bool map_fuckoff(map_t *restrict map, const void *key, size_t size);

/* Resets the entire hash map. */
void map_reset(map_t *restrict map);

/* Destroy a hash map. */
void map_release(map_t *restrict map);

#endif  /* MCC_MAP_H */
