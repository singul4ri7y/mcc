/*
 * Unit tests for include/utils/map.h and src/utils/map.c.
 *
 * The map is a two-level bucketized cuckoo has table. Keys are either
 * fixed-size blobs or copied C strings, and values are fixed-size blobs.
 * Every public entry point and both convenience macros are covered here.
 */

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cmocka.h>

#include "utils/map.h"
#include "status.h"

/* Mirrors map.c's first_hasher(), used only to predict bucket/fingerprint
   placement in the SIMD-specific tests. */
#include "utils/vendor/rapidhash/rapidhash.h"

/* Mirrors map.c's second_hasher(), used only to pick an eviction key whose
   alternate bucket is not full. */
#define XXH_INLINE_ALL
#include "utils/vendor/xxhash/xxhash.h"

#if defined(__unix__) || defined(__APPLE__)
#define MAP_TEST_HAVE_FORK 1
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#define MAP_TEST_HAVE_FORK 0
#endif

/* Mirrors MAP_ELEMENTS_PER_BUCKET and MAP_EMPTY_CONTROL_BYTE from map.c.
   They are private implementation constants, not part of map.h. */
#define TEST_BUCKET_ELEMENTS 32U
#define TEST_EMPTY_CTRL 0xFFU

/******************************************************************************/
/* Helpers */
/******************************************************************************/

typedef struct {
    int id;
    double score;
    char tag[8];
} test_value_t;

/* Key and hash functions for the custom hasher/equality test. Only the
   'id' member participates, so the second member must not affect lookup. */
typedef struct {
    int id;
    int ignored;
} pair_key_t;

static bool int_eq_fn(
    const void *restrict key, const void *restrict matched_key, size_t size
) {
    return memcmp(key, matched_key, size) == 0;
}

static unsigned int g_initial_hash_calls = 0;

static map_key_t pair_initial_hash(const void *restrict data, size_t size) {
    const pair_key_t *key = (const pair_key_t *) data;
    (void) size;
    g_initial_hash_calls++;
    return (map_key_t) (uint32_t) key->id;
}

static bool pair_eq_fn(
    const void *restrict key, const void *restrict matched_key, size_t size
) {
    const pair_key_t *left = (const pair_key_t *) key;
    const pair_key_t *right = (const pair_key_t *) matched_key;
    (void) size;
    return left->id == right->id;
}

/* Number of occupied control bytes. Used to prove that updates do not grow
   the table and that deletes/resets really release slots. */
static size_t occupied_count(const map_t *restrict map) {
    size_t count = 0;
    size_t total = (size_t) map->nbuckets * TEST_BUCKET_ELEMENTS;

    for(size_t i = 0; i < total; i++) {
        if(map->ctrl[i] != TEST_EMPTY_CTRL) count++;
    }

    return count;
}

/* Number of entries stored through their alternate (second) hash. The high
   bit of a control byte is set by insert() for second-hash placement. */
static size_t second_hash_count(const map_t *restrict map) {
    size_t count = 0;
    size_t total = (size_t) map->nbuckets * TEST_BUCKET_ELEMENTS;

    for(size_t i = 0; i < total; i++) {
        if(map->ctrl[i] != TEST_EMPTY_CTRL && (map->ctrl[i] & 0x80U))
            count++;
    }

    return count;
}

/* Returns the first copied string key pointer in the map. The test only
   calls this on a map with exactly one occupied slot. */
static const char *first_stored_string_key(const map_t *restrict map) {
    size_t total = (size_t) map->nbuckets * TEST_BUCKET_ELEMENTS;

    for(size_t i = 0; i < total; i++) {
        if(map->ctrl[i] != TEST_EMPTY_CTRL)
            return ((char *const *) map->keys)[i];
    }

    return NULL;
}

/* Exact copy of fingerprint() from map.c. The SIMD tests need to predict
   which control byte value a key gets before inserting it. */
static uint8_t test_fingerprint(map_hash_t hash) {
    int shift = 0x39;
    uint8_t fprint = (hash >> shift) & 0x7F;

    while(fprint == 0x7F && --shift)
        fprint = (hash >> shift) & 0x7F;

    if(fprint == 0xFF) fprint = 0x00;

    return fprint;
}

/* Collects deterministic integer keys whose first hash lands in bucket 0.
   With unique_fingerprint set, every key also has a different fingerprint,
   which lets a single bucket fill all 32 control-byte positions exactly
   once. This is what makes the SIMD mask test exhaustive. */
static size_t collect_bucket_zero_keys(
    int *restrict keys, size_t want, bool unique_fingerprint
) {
    bool seen[128] = { false };
    size_t found = 0;
    int candidate = 0;

    while(found < want && candidate < 2000000) {
        map_hash_t hash = rapidhash(&candidate, sizeof(candidate));
        candidate++;

        if((hash & (MAP_INIT_BUCKET_COUNT - 1)) != 0) continue;

        uint8_t fprint = test_fingerprint(hash);
        if(unique_fingerprint && seen[fprint]) continue;

        seen[fprint] = true;
        keys[found++] = candidate - 1;
    }

    return found;
}

/* Collects integer keys sharing bucket 0 and one fingerprint. Storing two
   of them puts equal control bytes at two positions, so find() must return
   both candidates and fetch()/existing() must disambiguate by full hash. */
static size_t collect_same_fingerprint_keys(
    int *restrict keys, size_t want
) {
    size_t found = 0;
    uint8_t target = 0;
    int candidate = 0;

    while(found < want && candidate < 5000000) {
        map_hash_t hash = rapidhash(&candidate, sizeof(candidate));
        candidate++;

        if((hash & (MAP_INIT_BUCKET_COUNT - 1)) != 0) continue;

        uint8_t fprint = test_fingerprint(hash);
        if(found == 0) target = fprint;
        else if(fprint != target) continue;

        keys[found++] = candidate - 1;
    }

    return found;
}

/* Finds a bucket-0 key whose alternate hash bucket is not 0. Inserting it
   after filling bucket 0 evicts one entry into a non-full bucket, which
   exercises the high control-bit (second hash) lookup path without causing
   a rehash. */
static int find_eviction_key(const int *restrict exclude, size_t count) {
    for(int candidate = 0; candidate < 2000000; candidate++) {
        map_hash_t first = rapidhash(&candidate, sizeof(candidate));
        if((first & (MAP_INIT_BUCKET_COUNT - 1)) != 0) continue;

        map_hash_t second = XXH3_64bits(&candidate, sizeof(candidate));
        if((second & (MAP_INIT_BUCKET_COUNT - 1)) == 0) continue;

        bool used = false;
        for(size_t i = 0; i < count; i++) {
            if(exclude[i] == candidate) {
                used = true;
                break;
            }
        }

        if(!used) return candidate;
    }

    return -1;
}

/******************************************************************************/
/* map_create */
/******************************************************************************/

/* A fixed-size map must expose exactly the requested key/value sizes, use
   the default kick count when zero is passed, and start with every control
   byte empty. The table metadata is inspected because map.h exposes it. */
static void test_create_fixed_map_sets_fields(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false);

    assert_int_equal(status, STATUS_OK);
    assert_null(map.hasher);
    assert_true(map.eq == int_eq_fn);
    assert_int_equal(map.nbuckets, MAP_INIT_BUCKET_COUNT);
    assert_int_equal(map.key_n, sizeof(int));
    assert_int_equal(map.value_n, sizeof(int));
    assert_int_equal(map.kicks, MAP_DEFAULT_CUCKOO_KICK_COUNT);
    assert_false(map.is_str_key);
    assert_non_null(map.hash);
    assert_non_null(map.ctrl);
    assert_non_null(map.keys);
    assert_non_null(map.values);
    assert_int_equal(occupied_count(&map), 0);

    map_release(&map);
}

/* For a string map the stored key is always a pointer, so a key_n smaller
   than sizeof(char *) must be raised to pointer size. Otherwise insert()
   would copy only part of the pointer and corrupt every key. */
static void test_create_string_map_forces_pointer_key_size(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, map_str_eq_fn, 1,
        sizeof(int), 0, true);

    assert_int_equal(status, STATUS_OK);
    assert_true(map.is_str_key);
    assert_int_equal(map.key_n, sizeof(char *));

    map_release(&map);

    /* Zero is also legal for a string map and must become pointer size. */
    status = map_create(&map, NULL, map_str_eq_fn, 0, sizeof(int), 0,
        true);
    assert_int_equal(status, STATUS_OK);
    assert_int_equal(map.key_n, sizeof(char *));
    map_release(&map);
}

/* A key size larger than a pointer is legal for string maps; the extra
   bytes are reserved per slot, so map_create must not shrink it. */
static void test_create_string_map_keeps_larger_key_n(void **state) {
    map_t map;
    uint32_t key_n = (uint32_t) sizeof(char *) + 8;
    status_t status = map_create(&map, NULL, map_str_eq_fn, key_n,
        sizeof(int), 0, true);

    assert_int_equal(status, STATUS_OK);
    assert_int_equal(map.key_n, key_n);

    map_release(&map);
}

/* A user-provided initial hasher is optional. When supplied it must be
   stored verbatim and later used by map_set/map_get/map_fuckoff. */
static void test_create_stores_custom_initial_hasher(void **state) {
    map_t map;
    status_t status = map_create(&map, pair_initial_hash, int_eq_fn,
        sizeof(pair_key_t), sizeof(int), 0, false);

    assert_int_equal(status, STATUS_OK);
    assert_true(map.hasher == pair_initial_hash);

    map_release(&map);
}

/* kicks == 0 is the documented "use the default" sentinel. A value of one
   is legal too and must be stored as-is. */
static void test_create_kicks_zero_uses_default(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);
    assert_int_equal(map.kicks, MAP_DEFAULT_CUCKOO_KICK_COUNT);
    map_release(&map);

    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 1, false), STATUS_OK);
    assert_int_equal(map.kicks, 1);
    map_release(&map);
}

/* MAP_MAX_CUCKOO_KICK_COUNT is an inclusive upper bound; the boundary value
   must be accepted so callers can request the most expensive insertion. */
static void test_create_kicks_max_boundary(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), MAP_MAX_CUCKOO_KICK_COUNT, false);

    assert_int_equal(status, STATUS_OK);
    assert_int_equal(map.kicks, MAP_MAX_CUCKOO_KICK_COUNT);

    map_release(&map);
}

/* One past the documented maximum must be rejected up front, not truncated
   into the 31-bit kicks bitfield. */
static void test_create_kicks_above_max_rejected(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), MAP_MAX_CUCKOO_KICK_COUNT + 1, false);

    assert_int_equal(status, STATUS_INVARG);
}

/* Values are copied by value_n bytes, so a zero value size is meaningless
   and must be rejected instead of creating a table of zero-width values. */
static void test_create_zero_value_size_rejected(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, int_eq_fn, sizeof(int), 0, 0,
        false);

    assert_int_equal(status, STATUS_INVARG);
}

/* A fixed-size key map needs a key width. Only string maps may pass zero
   because they replace it with pointer size. */
static void test_create_zero_fixed_key_size_rejected(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, int_eq_fn, 0, sizeof(int), 0,
        false);

    assert_int_equal(status, STATUS_INVARG);
}

/* map_create must reject a NULL destination before touching it. */
static void test_create_null_map_rejected(void **state) {
    status_t status = map_create(NULL, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false);

    assert_int_equal(status, STATUS_NOARG);
}

/* The equality callback is mandatory because every lookup needs it. A NULL
   callback is rejected even when the destination is valid. */
static void test_create_null_equality_rejected(void **state) {
    map_t map;
    status_t status = map_create(&map, NULL, NULL, sizeof(int), sizeof(int),
        0, false);

    assert_int_equal(status, STATUS_NOARG);
}

/* MAP_CREATE must produce a string-key map with pointer-sized keys and the
   requested value type size. */
static void test_map_macro_creates_string_map(void **state) {
    map_t map;
    status_t status = MAP_CREATE(&map, int);

    assert_int_equal(status, STATUS_OK);
    assert_true(map.is_str_key);
    assert_int_equal(map.key_n, sizeof(char *));
    assert_int_equal(map.value_n, sizeof(int));

    map_release(&map);
}

/******************************************************************************/
/* map_str_eq_fn */
/******************************************************************************/

/* The stored key argument is a pointer to the copied key, while the lookup
   key is passed directly. Equal contents of the requested length match. */
static void test_str_eq_fn_equal(void **state) {
    const char *stored = "hello";
    assert_true(map_str_eq_fn("hello", &stored, 5));
}

/* Same length but different content must not match. */
static void test_str_eq_fn_unequal_same_size(void **state) {
    const char *stored = "hello";
    assert_false(map_str_eq_fn("world", &stored, 5));
}

/* Equality is bounded by size. A shorter query compares only its own bytes,
   which is why map_set() always passes the full length. This documents the
   helper's contract rather than a map bug. */
static void test_str_eq_fn_bounded_prefix(void **state) {
    const char *stored = "hello";
    assert_true(map_str_eq_fn("hell", &stored, 4));
    assert_false(map_str_eq_fn("hell", &stored, 5));
}

/* String maps support arbitrary buffers, not only NUL-terminated text, so
   embedded zero bytes must compare correctly. */
static void test_str_eq_fn_embedded_nul_bytes(void **state) {
    static const char stored_bytes[5] = { 'a', '\0', 'b', 'c', 'd' };
    const char *stored = stored_bytes;

    assert_true(map_str_eq_fn(stored_bytes, &stored, 5));
    assert_false(map_str_eq_fn("ab\0cd", &stored, 5));
}

/* Both pointers and a zero length are invalid inputs and must return false
   instead of dereferencing or calling memcmp with a NULL pointer. */
static void test_str_eq_fn_null_arguments(void **state) {
    const char *stored = "hello";

    assert_false(map_str_eq_fn(NULL, &stored, 5));
    assert_false(map_str_eq_fn("hello", NULL, 5));
    assert_false(map_str_eq_fn("hello", &stored, 0));
}

/******************************************************************************/
/* Fixed-size keys: map_set / map_get */
/******************************************************************************/

/* Smallest useful round trip: one int key, one int value. The returned
   pointer must reference a copy of the value, not the caller's stack. */
static void test_fixed_set_get_single(void **state) {
    map_t map;
    int key = 42;
    int value = 7;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    int *got = (int *) map_get(&map, &key, sizeof(key));

    assert_non_null(got);
    assert_int_equal(*got, 7);
    assert_int_equal(occupied_count(&map), 1);

    map_release(&map);
}

/* Inserting many distinct keys must preserve every value, not only the last
   one, and must keep one occupied slot per unique key. */
static void test_fixed_set_get_many(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 1000; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }
    assert_int_equal(occupied_count(&map), 1000);

    for(int i = 0; i < 1000; i++) {
        int *got = (int *) map_get(&map, &i, sizeof(i));
        assert_non_null(got);
        assert_int_equal(*got, i);
    }

    map_release(&map);
}

/* Setting an existing key updates its value in place: no extra slot and no
   stale old value may remain. */
static void test_fixed_update_existing(void **state) {
    map_t map;
    int key = 9;
    int value = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    size_t before = occupied_count(&map);

    value = 2;
    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    value = 3;
    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);

    int *got = (int *) map_get(&map, &key, sizeof(key));
    assert_non_null(got);
    assert_int_equal(*got, 3);
    assert_int_equal(occupied_count(&map), before);

    map_release(&map);
}

/* map_set copies the key bytes. Mutating the caller's key afterwards must
   not change the stored entry, and looking up the mutated key must miss. */
static void test_fixed_set_copies_key(void **state) {
    map_t map;
    int key = 123;
    int lookup = 123;
    int value = 11;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    key = 999;

    int *got = (int *) map_get(&map, &lookup, sizeof(lookup));
    assert_non_null(got);
    assert_int_equal(*got, 11);
    assert_null(map_get(&map, &key, sizeof(key)));

    map_release(&map);
}

/* map_set copies the value bytes as well. Changing the source variable
   after insertion must not alter what map_get returns. */
static void test_fixed_set_copies_value(void **state) {
    map_t map;
    int key = 5;
    int value = 55;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    value = 99;

    int *got = (int *) map_get(&map, &key, sizeof(key));
    assert_non_null(got);
    assert_int_equal(*got, 55);

    map_release(&map);
}

/* Fixed keys are opaque bytes: zero bytes inside an integer key must not
   terminate or otherwise special-case the lookup. */
static void test_fixed_keys_with_zero_bytes(void **state) {
    map_t map;
    uint32_t keys[4] = { 0x00000000U, 0x01000000U, 0x00FF0000U,
        0xFF000000U };
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(uint32_t),
        sizeof(uint32_t), 0, false), STATUS_OK);

    for(size_t i = 0; i < 4; i++) {
        assert_int_equal(map_set(&map, &keys[i], sizeof(keys[i]),
            &keys[i]), STATUS_OK);
    }

    for(size_t i = 0; i < 4; i++) {
        uint32_t *got = (uint32_t *) map_get(&map, &keys[i],
            sizeof(keys[i]));
        assert_non_null(got);
        assert_int_equal(*got, keys[i]);
    }

    map_release(&map);
}

/* A key never inserted must return NULL, not a random value slot. */
static void test_fixed_get_missing(void **state) {
    map_t map;
    int key = 1;
    int missing = 2;
    int value = 10;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_null(map_get(&map, &missing, sizeof(missing)));

    map_release(&map);
}

/* For fixed-key maps the size must match key_n exactly. Passing another
   size is a caller error and must not hash a truncated/oversized key. */
static void test_fixed_size_mismatch_rejected(void **state) {
    map_t map;
    int key = 100;
    int value = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(short), &value),
        STATUS_INVARG);
    assert_null(map_get(&map, &key, sizeof(short)));
    assert_false(map_fuckoff(&map, &key, sizeof(short)));
    assert_int_equal(occupied_count(&map), 0);

    map_release(&map);
}

/* Every NULL input and a zero size must be rejected before hashing. */
static void test_fixed_set_null_arguments(void **state) {
    map_t map;
    int key = 1;
    int value = 2;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(NULL, &key, sizeof(key), &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, NULL, sizeof(key), &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, &key, 0, &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, &key, sizeof(key), NULL), STATUS_NOARG);

    map_release(&map);
}

/* Invalid lookups must return NULL, never dereference the caller's NULL. */
static void test_fixed_get_null_arguments(void **state) {
    map_t map;
    int key = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_null(map_get(NULL, &key, sizeof(key)));
    assert_null(map_get(&map, NULL, sizeof(key)));
    assert_null(map_get(&map, &key, 0));

    map_release(&map);
}

/* Value payloads can be structures. The full value_n bytes must survive the
   copy, including floating point fields and a character array. */
static void test_fixed_struct_value(void **state) {
    map_t map;
    int key = 1;
    test_value_t value = { 7, 3.14159, "seven" };
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(test_value_t), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    test_value_t *got = (test_value_t *) map_get(&map, &key, sizeof(key));

    assert_non_null(got);
    assert_int_equal(got->id, 7);
    assert_true(got->score == 3.14159);
    assert_memory_equal(got->tag, "seven", 6);

    map_release(&map);
}

/* A custom initial hasher and custom equality function must both be used.
   Only pair_key_t.id is hashed and compared, so a lookup with a different
   'ignored' member must still find the stored entry. */
static void test_fixed_custom_hash_and_equality(void **state) {
    map_t map;
    pair_key_t key = { 7, 1 };
    pair_key_t equivalent = { 7, 999 };
    pair_key_t other = { 8, 1 };
    int value = 70;
    g_initial_hash_calls = 0;

    assert_int_equal(map_create(&map, pair_initial_hash, pair_eq_fn,
        sizeof(pair_key_t), sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_true(g_initial_hash_calls > 0);

    int *got = (int *) map_get(&map, &equivalent, sizeof(equivalent));
    assert_non_null(got);
    assert_int_equal(*got, 70);
    assert_null(map_get(&map, &other, sizeof(other)));

    value = 71;
    assert_int_equal(map_set(&map, &equivalent, sizeof(equivalent),
        &value), STATUS_OK);
    got = (int *) map_get(&map, &key, sizeof(key));
    assert_int_equal(*got, 71);
    assert_int_equal(occupied_count(&map), 1);

    assert_true(map_fuckoff(&map, &equivalent, sizeof(equivalent)));
    assert_null(map_get(&map, &key, sizeof(key)));

    map_release(&map);
}

/******************************************************************************/
/* String keys: map_set / map_get / macros */
/******************************************************************************/

/* The MAP_CREATE/MAP_SET/MAP_GET macros are the normal public interface for
   parser scope tables. A literal key must round-trip through strlen(). */
static void test_string_macro_set_get(void **state) {
    map_t map;
    int value = 42;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "alpha", &value), STATUS_OK);
    int *got = (int *) MAP_GET(&map, "alpha");

    assert_non_null(got);
    assert_int_equal(*got, 42);
    assert_null(MAP_GET(&map, "beta"));

    map_release(&map);
}

/* Updating an existing string key must reuse the slot and replace only the
   value. It must not append a second copy of the key. */
static void test_string_update_existing_keeps_one_entry(void **state) {
    map_t map;
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "key", &value), STATUS_OK);
    size_t before = occupied_count(&map);

    value = 2;
    assert_int_equal(MAP_SET(&map, "key", &value), STATUS_OK);
    assert_int_equal(occupied_count(&map), before);

    int *got = (int *) MAP_GET(&map, "key");
    assert_non_null(got);
    assert_int_equal(*got, 2);

    map_release(&map);
}

/* String maps must copy the key, not retain the caller's pointer. The test
   also inspects the stored pointer so a future implementation that aliases
   caller memory is caught immediately. */
static void test_string_key_is_copied(void **state) {
    map_t map;
    char key[16] = "alpha";
    int value = 5;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
    const char *stored = first_stored_string_key(&map);

    assert_non_null(stored);
    assert_ptr_not_equal(stored, key);
    assert_memory_equal(stored, "alpha", 5);

    strcpy(key, "omega");
    int *got = (int *) MAP_GET(&map, "alpha");
    assert_non_null(got);
    assert_int_equal(*got, 5);
    assert_null(MAP_GET(&map, "omega"));

    map_release(&map);
}

/* A missing string key must return NULL. */
static void test_string_get_missing(void **state) {
    map_t map;
    int value = 5;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "present", &value), STATUS_OK);
    assert_null(MAP_GET(&map, "absent"));
    assert_null(MAP_GET(&map, "present but longer"));

    map_release(&map);
}

/* MAP_SET uses strlen(), so an empty literal has size zero. The map treats
   zero-length keys as invalid rather than storing an unreachable entry. */
static void test_string_empty_key_rejected(void **state) {
    map_t map;
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "", &value), STATUS_NOARG);
    assert_int_equal(occupied_count(&map), 0);
    assert_null(MAP_GET(&map, ""));

    map_release(&map);
}

/* Direct map_set with an explicit size allows binary string keys containing
   embedded NUL bytes, as long as every caller supplies the same length. */
static void test_string_embedded_nul_key(void **state) {
    map_t map;
    static const char key[5] = { 'a', '\0', 'b', 'c', 'd' };
    static const char same[5] = { 'a', '\0', 'b', 'c', 'd' };
    static const char different[5] = { 'a', '\0', 'b', 'c', 'x' };
    int value = 17;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(map_set(&map, key, sizeof(key), &value), STATUS_OK);
    int *got = (int *) map_get(&map, same, sizeof(same));
    assert_non_null(got);
    assert_int_equal(*got, 17);
    assert_null(map_get(&map, different, sizeof(different)));

    map_release(&map);
}

/* Long keys cross the hash functions' short-input branch and the copy in
   map_set; both must handle them without truncation. */
static void test_string_long_key(void **state) {
    map_t map;
    char key[512];
    char same[512];
    int value = 88;
    memset(key, 'x', sizeof(key) - 1);
    key[sizeof(key) - 1] = '\0';
    memcpy(same, key, sizeof(key));
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(map_set(&map, key, strlen(key), &value), STATUS_OK);
    int *got = (int *) map_get(&map, same, strlen(same));
    assert_non_null(got);
    assert_int_equal(*got, 88);

    map_release(&map);
}

/* Enough string entries to force several table doublings. Every key must
   still resolve after rehashing, which also proves copied key pointers are
   moved correctly rather than reallocated from stack memory. */
static void test_string_many_keys_rehash(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int i = 0; i < 1500; i++) {
        int value = i * 3;
        snprintf(key, sizeof(key), "key-%d", i);
        assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), 1500);

    for(int i = 0; i < 1500; i++) {
        snprintf(key, sizeof(key), "key-%d", i);
        int *got = (int *) MAP_GET(&map, key);
        assert_non_null(got);
        assert_int_equal(*got, i * 3);
    }

    map_release(&map);
}

/* String keys are case sensitive byte strings; no case folding is allowed. */
static void test_string_case_sensitive(void **state) {
    map_t map;
    int lower = 1;
    int upper = 2;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "name", &lower), STATUS_OK);
    assert_int_equal(MAP_SET(&map, "Name", &upper), STATUS_OK);

    assert_int_equal(*(int *) MAP_GET(&map, "name"), 1);
    assert_int_equal(*(int *) MAP_GET(&map, "Name"), 2);
    assert_int_equal(occupied_count(&map), 2);

    map_release(&map);
}

/* String-key maps reject the same NULL inputs as fixed-key maps. */
static void test_string_set_null_arguments(void **state) {
    map_t map;
    int value = 3;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(map_set(NULL, "key", 3, &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, NULL, 3, &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, "key", 0, &value), STATUS_NOARG);
    assert_int_equal(map_set(&map, "key", 3, NULL), STATUS_NOARG);

    map_release(&map);
}

/* String-key lookups also return NULL for invalid arguments. */
static void test_string_get_null_arguments(void **state) {
    map_t map;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_null(map_get(NULL, "key", 3));
    assert_null(map_get(&map, NULL, 3));
    assert_null(map_get(&map, "key", 0));

    map_release(&map);
}

/* Values in a string-key map use the same fixed-size copy path, so a struct
   payload must round-trip byte for byte. */
static void test_string_struct_value(void **state) {
    map_t map;
    test_value_t value = { 11, 2.5, "eleven" };
    assert_int_equal(map_create(&map, NULL, map_str_eq_fn, sizeof(char *),
        sizeof(test_value_t), 0, true), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "struct", &value), STATUS_OK);
    test_value_t *got = (test_value_t *) MAP_GET(&map, "struct");

    assert_non_null(got);
    assert_int_equal(got->id, 11);
    assert_true(got->score == 2.5);
    assert_memory_equal(got->tag, "eleven", 7);

    map_release(&map);
}

/* Re-setting the same text from a different pointer must be treated as an
   update. If lookup missed, map_set would allocate a second key copy and
   the table would contain a duplicate; the occupied count catches that. */
static void test_string_duplicate_pointer_updates(void **state) {
    map_t map;
    char first[16] = "duplicate";
    char second[16] = "duplicate";
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, first, &value), STATUS_OK);
    value = 2;
    assert_int_equal(MAP_SET(&map, second, &value), STATUS_OK);

    assert_int_equal(occupied_count(&map), 1);
    assert_int_equal(*(int *) MAP_GET(&map, "duplicate"), 2);

    map_release(&map);
}

/******************************************************************************/
/* map_fuckoff (deletion) */
/******************************************************************************/

/* Deleting an existing fixed key must remove it while leaving its former
   value inaccessible through map_get. */
static void test_delete_fixed_existing(void **state) {
    map_t map;
    int key = 4;
    int value = 40;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_true(map_fuckoff(&map, &key, sizeof(key)));
    assert_null(map_get(&map, &key, sizeof(key)));
    assert_int_equal(occupied_count(&map), 0);

    map_release(&map);
}

/* Deleting a missing fixed key reports false and changes nothing. */
static void test_delete_fixed_missing(void **state) {
    map_t map;
    int key = 4;
    int missing = 5;
    int value = 40;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_false(map_fuckoff(&map, &missing, sizeof(missing)));
    assert_int_equal(occupied_count(&map), 1);
    assert_int_equal(*(int *) map_get(&map, &key, sizeof(key)), 40);

    map_release(&map);
}

/* Deleting a string key must free its copied key storage and make the text
   unreachable. LeakSanitizer validates the free through map_release(). */
static void test_delete_string_existing(void **state) {
    map_t map;
    int value = 9;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "remove-me", &value), STATUS_OK);
    assert_true(map_fuckoff(&map, "remove-me", 9));
    assert_null(MAP_GET(&map, "remove-me"));
    assert_int_equal(occupied_count(&map), 0);

    map_release(&map);
}

/* Deleting missing text reports false and leaves the map untouched. */
static void test_delete_string_missing(void **state) {
    map_t map;
    int value = 9;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "keep-me", &value), STATUS_OK);
    assert_false(map_fuckoff(&map, "remove-me", 9));
    assert_int_equal(occupied_count(&map), 1);
    assert_int_equal(*(int *) MAP_GET(&map, "keep-me"), 9);

    map_release(&map);
}

/* A second delete must not double-free the stored string key; the control
   byte is already empty, so the operation must simply return false. */
static void test_delete_string_twice(void **state) {
    map_t map;
    int value = 9;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "once", &value), STATUS_OK);
    assert_true(map_fuckoff(&map, "once", 4));
    assert_false(map_fuckoff(&map, "once", 4));

    map_release(&map);
}

/* Deleting one entry must not disturb any neighboring entry, including keys
   that shared its bucket or fingerprint. */
static void test_delete_preserves_other_entries(void **state) {
    map_t map;
    int values[200];
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 200; i++) {
        values[i] = i * 10;
        assert_int_equal(map_set(&map, &i, sizeof(i), &values[i]),
            STATUS_OK);
    }

    for(int i = 0; i < 200; i += 2) {
        assert_true(map_fuckoff(&map, &i, sizeof(i)));
    }

    for(int i = 0; i < 200; i++) {
        int *got = (int *) map_get(&map, &i, sizeof(i));
        if(i % 2 == 0) {
            assert_null(got);
        } else {
            assert_non_null(got);
            assert_int_equal(*got, values[i]);
        }
    }

    map_release(&map);
}

/* Deleting every entry must leave an empty but reusable table. */
static void test_delete_all_then_reuse(void **state) {
    map_t map;
    int values[100];
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 100; i++) {
        values[i] = i;
        assert_int_equal(map_set(&map, &i, sizeof(i), &values[i]),
            STATUS_OK);
    }
    for(int i = 0; i < 100; i++) {
        assert_true(map_fuckoff(&map, &i, sizeof(i)));
    }

    assert_int_equal(occupied_count(&map), 0);
    for(int i = 0; i < 100; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &values[i]),
            STATUS_OK);
    }
    assert_int_equal(occupied_count(&map), 100);
    int key = 57;
    assert_int_equal(*(int *) map_get(&map, &key, sizeof(key)), 57);

    map_release(&map);
}

/* Invalid delete arguments must return false without touching the map. */
static void test_delete_null_arguments(void **state) {
    map_t map;
    int key = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_false(map_fuckoff(NULL, &key, sizeof(key)));
    assert_false(map_fuckoff(&map, NULL, sizeof(key)));
    assert_false(map_fuckoff(&map, &key, 0));

    map_release(&map);
}

/* Repeated insert/delete cycles on string keys exercise slot reuse and make
   sure the previous key copy is freed before a new one takes its place. */
static void test_delete_and_reinsert_cycles(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int cycle = 0; cycle < 200; cycle++) {
        int value = cycle;
        snprintf(key, sizeof(key), "cycle-%d", cycle);
        assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
        assert_int_equal(*(int *) MAP_GET(&map, key), cycle);
        assert_true(map_fuckoff(&map, key, strlen(key)));
        assert_null(MAP_GET(&map, key));
    }

    assert_int_equal(occupied_count(&map), 0);
    map_release(&map);
}

/******************************************************************************/
/* map_reset */
/******************************************************************************/

/* Resetting an already empty fixed map must stay empty and be reusable. */
static void test_reset_empty_fixed_map(void **state) {
    map_t map;
    int key = 1;
    int value = 2;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    map_reset(&map);
    assert_int_equal(occupied_count(&map), 0);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_int_equal(*(int *) map_get(&map, &key, sizeof(key)), 2);

    map_release(&map);
}

/* KNOWN FAILURE: map_reset() passes sizeof(total_size) to memset(), so only
   the first sizeof(size_t) control bytes are cleared. All other entries
   remain live and map_get() still returns them. The test records both
   symptoms: the occupied count is non-zero and an old key is still found.
   Observed on x86-64: after_reset is 92 instead of 0 (8 of 100 slots were
   cleared). Source is intentionally not modified. */
static void test_reset_clears_fixed_map(void **state) {
    map_t map;
    int values[100];
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 100; i++) {
        values[i] = i;
        assert_int_equal(map_set(&map, &i, sizeof(i), &values[i]),
            STATUS_OK);
    }

    /* Precondition: entries live beyond the first 8 ctrl bytes, otherwise
       this test could accidentally pass on a machine with a tiny table. */
    assert_true(occupied_count(&map) > sizeof(size_t));

    map_reset(&map);
    size_t after_reset = occupied_count(&map);
    int *still_there = (int *) map_get(&map, &values[99], sizeof(int));
    bool found_after_reset = still_there != NULL;

    map_release(&map);

    assert_int_equal(after_reset, 0);
    assert_false(found_after_reset);
}

/* KNOWN FAILURE AND KNOWN LEAK: the same truncated memset leaves most string
   entries alive. The first sizeof(size_t) slots lose their ctrl bytes, so
   map_release() can no longer see them and their key copies leak. Releasing
   before the assertions keeps the failure report limited to the source
   bug instead of leaking the whole map. Observed on x86-64: after_reset is
   92 instead of 0 and LeakSanitizer reports 8 leaked key copies. */
static void test_reset_clears_string_map(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int i = 0; i < 100; i++) {
        int value = i;
        snprintf(key, sizeof(key), "reset-%d", i);
        assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
    }

    assert_true(occupied_count(&map) > sizeof(size_t));

    map_reset(&map);
    size_t after_reset = occupied_count(&map);

    snprintf(key, sizeof(key), "reset-%d", 99);
    int *still_there = (int *) MAP_GET(&map, key);
    bool found_after_reset = still_there != NULL;

    map_release(&map);

    assert_int_equal(after_reset, 0);
    assert_false(found_after_reset);
}

/* Even though the current reset is incomplete, a reset fixed-key map must
   remain usable: setting the key again succeeds and returns the new value.
   A fixed key is used here so this test does not allocate string storage
   and therefore does not add another leak to the reset bug report. */
static void test_reset_then_set_works(void **state) {
    map_t map;
    int key = 1;
    int value = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    map_reset(&map);

    value = 2;
    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_int_equal(*(int *) map_get(&map, &key, sizeof(key)), 2);

    map_release(&map);
}

/* Calling reset twice in a row on an empty map must be a harmless no-op. */
static void test_reset_twice_empty(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    map_reset(&map);
    map_reset(&map);
    assert_int_equal(occupied_count(&map), 0);

    map_release(&map);
}

/* KNOWN FAILURE: map_reset() has no NULL check and dereferences the map
   immediately. The fork keeps the crash in a child so cmocka can report
   the failure and continue with the remaining tests. The parent expects a
   normal zero exit; any signal or non-zero status fails the test.
   Limitation: fork() is POSIX-only, Windows builds skip this check. */
static void test_reset_null_does_not_crash(void **state) {
#if MAP_TEST_HAVE_FORK
    fflush(NULL);
    pid_t pid = fork();
    assert_true(pid >= 0);

    if(pid == 0) {
        /* cmocka and ASan install SIGSEGV handlers in the parent. Restore
           the default disposition so the child dies immediately instead of
           long-jumping back into cmocka and replaying the test list. */
        signal(SIGSEGV, SIG_DFL);
        signal(SIGABRT, SIG_DFL);
        map_reset(NULL);
        _exit(0);
    }

    int status = 0;
    assert_int_equal(waitpid(pid, &status, 0), pid);
    assert_true(WIFEXITED(status));
    assert_int_equal(WEXITSTATUS(status), 0);
#else
    skip();
#endif
}

/******************************************************************************/
/* map_release */
/******************************************************************************/

/* Releasing an empty map must free all four allocations and NULL every data
   pointer so a later release cannot double free. */
static void test_release_empty_map(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    map_release(&map);

    assert_null(map.hash);
    assert_null(map.ctrl);
    assert_null(map.keys);
    assert_null(map.values);
}

/* Releasing a populated fixed map must free the table even with many
   occupied slots; LeakSanitizer checks every allocation. */
static void test_release_populated_fixed_map(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 500; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }

    map_release(&map);
}

/* A populated string map owns one heap copy per key. Release must walk the
   control bytes and free every copy; LeakSanitizer is the assertion here. */
static void test_release_populated_string_map(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int i = 0; i < 500; i++) {
        int value = i;
        snprintf(key, sizeof(key), "release-%d", i);
        assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
    }

    map_release(&map);
}

/* Deleted string keys are already freed, so release must skip their empty
   slots. Releasing after a delete therefore proves there is no double free. */
static void test_release_after_delete(void **state) {
    map_t map;
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "gone", &value), STATUS_OK);
    assert_int_equal(MAP_SET(&map, "kept", &value), STATUS_OK);
    assert_true(map_fuckoff(&map, "gone", 4));

    map_release(&map);
}

/* map_release(NULL) is explicitly guarded and must be a no-op. */
static void test_release_null(void **state) {
    map_release(NULL);
}

/* A zeroed, never-created map must also be safe to release. This is the
   state map_create leaves behind after an early argument failure. */
static void test_release_zeroed_struct(void **state) {
    map_t map;
    memset(&map, 0, sizeof(map));

    map_release(&map);

    assert_null(map.hash);
    assert_null(map.ctrl);
    assert_null(map.keys);
    assert_null(map.values);
}

/* A second release sees NULL pointers and must not free them again. */
static void test_release_twice(void **state) {
    map_t map;
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "key", &value), STATUS_OK);
    map_release(&map);
    map_release(&map);
}

/* After release, map_create must be able to reuse the same map_t for a new
   table; map_create memsets the structure before allocating. */
static void test_release_then_recreate(void **state) {
    map_t map;
    int value = 1;
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    assert_int_equal(MAP_SET(&map, "old", &value), STATUS_OK);
    map_release(&map);

    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);
    assert_int_equal(MAP_SET(&map, "new", &value), STATUS_OK);
    assert_non_null(MAP_GET(&map, "new"));

    map_release(&map);
}

/* Releasing after several rehashes must free the final table, not the
   original one; this catches stale pointers after map_t replacement. */
static void test_release_after_many_rehashes(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 2000; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    map_release(&map);
}

/******************************************************************************/
/* Growth and rehashing */
/******************************************************************************/

/* A large fixed-key load forces the cuckoo insertion loop to run out of
   kicks and double the table. All keys must survive the rebuild. */
static void test_growth_fixed_many_keys(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 2000; i++) {
        int value = i * 2;
        assert_int_equal(map_set(&map, &i, sizeof(i), &value), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), 2000);

    for(int i = 0; i < 2000; i++) {
        int *got = (int *) map_get(&map, &i, sizeof(i));
        assert_non_null(got);
        assert_int_equal(*got, i * 2);
    }

    map_release(&map);
}

/* String maps rehash by moving copied key pointers into the new key array.
   Every pointer must still address the same text and every value must
   still match its key. */
static void test_growth_string_many_keys(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int i = 0; i < 1500; i++) {
        int value = i + 1000;
        snprintf(key, sizeof(key), "grow-%d", i);
        assert_int_equal(MAP_SET(&map, key, &value), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), 1500);

    for(int i = 0; i < 1500; i++) {
        snprintf(key, sizeof(key), "grow-%d", i);
        int *got = (int *) MAP_GET(&map, key);
        assert_non_null(got);
        assert_int_equal(*got, i + 1000);
    }

    map_release(&map);
}

/* With only one cuckoo kick the insertion loop rehashes much sooner. The
   map must still accept a moderate load and resolve every key afterwards. */
static void test_growth_small_kick_count(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 1, false), STATUS_OK);

    for(int i = 0; i < 300; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    for(int i = 0; i < 300; i++) {
        int *got = (int *) map_get(&map, &i, sizeof(i));
        assert_non_null(got);
        assert_int_equal(*got, i);
    }

    map_release(&map);
}

/* Updating keys after growth must hit the already-rehashed table and keep
   the entry count stable. */
static void test_growth_preserves_updates(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 1000; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }

    size_t before = occupied_count(&map);
    for(int i = 0; i < 1000; i += 10) {
        int value = i + 5000;
        assert_int_equal(map_set(&map, &i, sizeof(i), &value), STATUS_OK);
    }

    assert_int_equal(occupied_count(&map), before);
    for(int i = 0; i < 1000; i += 10) {
        assert_int_equal(*(int *) map_get(&map, &i, sizeof(i)), i + 5000);
    }

    map_release(&map);
}

/* Deleting from a grown table must leave the table consistent and usable. */
static void test_growth_after_delete(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(int i = 0; i < 1000; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }
    for(int i = 0; i < 1000; i += 3) {
        assert_true(map_fuckoff(&map, &i, sizeof(i)));
    }

    for(int i = 0; i < 1000; i++) {
        int *got = (int *) map_get(&map, &i, sizeof(i));
        if(i % 3 == 0) assert_null(got);
        else assert_int_equal(*got, i);
    }

    map_release(&map);
}

/* bucket() relies on nbuckets being a power of two. Rehashing doubles the
   count, so the invariant must hold before and after growth. */
static void test_growth_bucket_count_power_of_two(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map.nbuckets & (map.nbuckets - 1), 0);

    for(int i = 0; i < 1000; i++) {
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);
    }

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    assert_int_equal(map.nbuckets & (map.nbuckets - 1), 0);

    map_release(&map);
}

/******************************************************************************/
/* SIMD match() coverage */
/******************************************************************************/

/* Fills one physical bucket with 32 keys that have distinct fingerprints.
   Each lookup therefore probes a different bit of the 32-bit match mask.
   On AVX2 this is one 32-byte compare, on SSE the two 16-byte halves, and
   on other targets the scalar loop. If any backend loses a bit, at least
   one key becomes unreachable. */
static void test_match_all_bucket_positions(void **state) {
    map_t map;
    int keys[TEST_BUCKET_ELEMENTS];
    size_t found = collect_bucket_zero_keys(keys,
        TEST_BUCKET_ELEMENTS, true);

    assert_int_equal(found, TEST_BUCKET_ELEMENTS);
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(size_t i = 0; i < found; i++) {
        int value = (int) i;
        assert_int_equal(map_set(&map, &keys[i], sizeof(keys[i]),
            &value), STATUS_OK);
    }

    /* Still eight buckets: exactly one full bucket must not rehash. */
    assert_int_equal(map.nbuckets, MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), TEST_BUCKET_ELEMENTS);

    for(size_t i = 0; i < found; i++) {
        map_hash_t hash = rapidhash(&keys[i], sizeof(keys[i]));
        assert_int_equal(map.ctrl[i], test_fingerprint(hash));
        assert_int_equal(map.ctrl[i] & 0x80U, 0);

        int *got = (int *) map_get(&map, &keys[i], sizeof(keys[i]));
        assert_non_null(got);
        assert_int_equal(*got, (int) i);
    }

    map_release(&map);
}

/* After the bucket is full, one more key with the same first bucket evicts
   the last occupant. The evicted key is reinserted through its alternate
   hash, whose control byte has the high bit set. Both hashes must remain
   retrievable, which exercises the second-half of find(). */
static void test_match_second_hash_after_eviction(void **state) {
    map_t map;
    int keys[TEST_BUCKET_ELEMENTS];
    size_t found = collect_bucket_zero_keys(keys,
        TEST_BUCKET_ELEMENTS, true);

    assert_int_equal(found, TEST_BUCKET_ELEMENTS);
    int extra = find_eviction_key(keys, found);
    assert_true(extra >= 0);

    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    for(size_t i = 0; i < found; i++) {
        int value = (int) i;
        assert_int_equal(map_set(&map, &keys[i], sizeof(keys[i]),
            &value), STATUS_OK);
    }

    int extra_value = 1000;
    assert_int_equal(map_set(&map, &extra, sizeof(extra), &extra_value),
        STATUS_OK);

    assert_int_equal(map.nbuckets, MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), TEST_BUCKET_ELEMENTS + 1);
    assert_true(second_hash_count(&map) > 0);

    for(size_t i = 0; i < found; i++) {
        int *got = (int *) map_get(&map, &keys[i], sizeof(keys[i]));
        assert_non_null(got);
        assert_int_equal(*got, (int) i);
    }

    int *got = (int *) map_get(&map, &extra, sizeof(extra));
    assert_non_null(got);
    assert_int_equal(*got, extra_value);

    map_release(&map);
}

/* Two keys with the same bucket and the same control-byte fingerprint make
   match() return two set bits. The full-hash check and equality callback
   must pick the right slot, and a third key with that fingerprint must not
   match either stored hash. */
static void test_match_duplicate_fingerprint(void **state) {
    map_t map;
    int keys[3];
    size_t found = collect_same_fingerprint_keys(keys, 3);

    assert_int_equal(found, 3);
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    int first_value = 10;
    int second_value = 20;
    assert_int_equal(map_set(&map, &keys[0], sizeof(keys[0]),
        &first_value), STATUS_OK);
    assert_int_equal(map_set(&map, &keys[1], sizeof(keys[1]),
        &second_value), STATUS_OK);

    assert_int_equal(occupied_count(&map), 2);
    assert_int_equal(map.ctrl[0], map.ctrl[1]);

    int *got = (int *) map_get(&map, &keys[0], sizeof(keys[0]));
    assert_non_null(got);
    assert_int_equal(*got, first_value);

    got = (int *) map_get(&map, &keys[1], sizeof(keys[1]));
    assert_non_null(got);
    assert_int_equal(*got, second_value);

    /* Same fingerprint, different full hash: lookup must stop after the
       hash comparison and return NULL instead of the first candidate. */
    assert_null(map_get(&map, &keys[2], sizeof(keys[2])));

    map_release(&map);
}

/* A key in the same bucket but with a fingerprint that was never stored
   makes match() return zero. map_get must return NULL without relying on
   the key equality callback being called. */
static void test_match_absent_fingerprint(void **state) {
    map_t map;
    int keys[2];
    size_t found = collect_bucket_zero_keys(keys, 2, true);

    assert_int_equal(found, 2);
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    int value = 1;
    assert_int_equal(map_set(&map, &keys[0], sizeof(keys[0]), &value),
        STATUS_OK);
    assert_null(map_get(&map, &keys[1], sizeof(keys[1])));

    map_release(&map);
}

/******************************************************************************/
/* Main */
/******************************************************************************/

int main(void) {
    const struct CMUnitTest tests[] = {
        /* map_create */
        cmocka_unit_test(test_create_fixed_map_sets_fields),
        cmocka_unit_test(test_create_string_map_forces_pointer_key_size),
        cmocka_unit_test(test_create_string_map_keeps_larger_key_n),
        cmocka_unit_test(test_create_stores_custom_initial_hasher),
        cmocka_unit_test(test_create_kicks_zero_uses_default),
        cmocka_unit_test(test_create_kicks_max_boundary),
        cmocka_unit_test(test_create_kicks_above_max_rejected),
        cmocka_unit_test(test_create_zero_value_size_rejected),
        cmocka_unit_test(test_create_zero_fixed_key_size_rejected),
        cmocka_unit_test(test_create_null_map_rejected),
        cmocka_unit_test(test_create_null_equality_rejected),
        cmocka_unit_test(test_map_macro_creates_string_map),

        /* map_str_eq_fn */
        cmocka_unit_test(test_str_eq_fn_equal),
        cmocka_unit_test(test_str_eq_fn_unequal_same_size),
        cmocka_unit_test(test_str_eq_fn_bounded_prefix),
        cmocka_unit_test(test_str_eq_fn_embedded_nul_bytes),
        cmocka_unit_test(test_str_eq_fn_null_arguments),

        /* Fixed keys: set/get */
        cmocka_unit_test(test_fixed_set_get_single),
        cmocka_unit_test(test_fixed_set_get_many),
        cmocka_unit_test(test_fixed_update_existing),
        cmocka_unit_test(test_fixed_set_copies_key),
        cmocka_unit_test(test_fixed_set_copies_value),
        cmocka_unit_test(test_fixed_keys_with_zero_bytes),
        cmocka_unit_test(test_fixed_get_missing),
        cmocka_unit_test(test_fixed_size_mismatch_rejected),
        cmocka_unit_test(test_fixed_set_null_arguments),
        cmocka_unit_test(test_fixed_get_null_arguments),
        cmocka_unit_test(test_fixed_struct_value),
        cmocka_unit_test(test_fixed_custom_hash_and_equality),

        /* String keys: set/get/macros */
        cmocka_unit_test(test_string_macro_set_get),
        cmocka_unit_test(test_string_update_existing_keeps_one_entry),
        cmocka_unit_test(test_string_key_is_copied),
        cmocka_unit_test(test_string_get_missing),
        cmocka_unit_test(test_string_empty_key_rejected),
        cmocka_unit_test(test_string_embedded_nul_key),
        cmocka_unit_test(test_string_long_key),
        cmocka_unit_test(test_string_many_keys_rehash),
        cmocka_unit_test(test_string_case_sensitive),
        cmocka_unit_test(test_string_set_null_arguments),
        cmocka_unit_test(test_string_get_null_arguments),
        cmocka_unit_test(test_string_struct_value),
        cmocka_unit_test(test_string_duplicate_pointer_updates),

        /* map_fuckoff */
        cmocka_unit_test(test_delete_fixed_existing),
        cmocka_unit_test(test_delete_fixed_missing),
        cmocka_unit_test(test_delete_string_existing),
        cmocka_unit_test(test_delete_string_missing),
        cmocka_unit_test(test_delete_string_twice),
        cmocka_unit_test(test_delete_preserves_other_entries),
        cmocka_unit_test(test_delete_all_then_reuse),
        cmocka_unit_test(test_delete_null_arguments),
        cmocka_unit_test(test_delete_and_reinsert_cycles),

        /* map_reset */
        cmocka_unit_test(test_reset_empty_fixed_map),
        cmocka_unit_test(test_reset_clears_fixed_map),
        cmocka_unit_test(test_reset_clears_string_map),
        cmocka_unit_test(test_reset_then_set_works),
        cmocka_unit_test(test_reset_twice_empty),
        cmocka_unit_test(test_reset_null_does_not_crash),

        /* map_release */
        cmocka_unit_test(test_release_empty_map),
        cmocka_unit_test(test_release_populated_fixed_map),
        cmocka_unit_test(test_release_populated_string_map),
        cmocka_unit_test(test_release_after_delete),
        cmocka_unit_test(test_release_null),
        cmocka_unit_test(test_release_zeroed_struct),
        cmocka_unit_test(test_release_twice),
        cmocka_unit_test(test_release_then_recreate),
        cmocka_unit_test(test_release_after_many_rehashes),

        /* Growth and rehashing */
        cmocka_unit_test(test_growth_fixed_many_keys),
        cmocka_unit_test(test_growth_string_many_keys),
        cmocka_unit_test(test_growth_small_kick_count),
        cmocka_unit_test(test_growth_preserves_updates),
        cmocka_unit_test(test_growth_after_delete),
        cmocka_unit_test(test_growth_bucket_count_power_of_two),

        /* SIMD match */
        cmocka_unit_test(test_match_all_bucket_positions),
        cmocka_unit_test(test_match_second_hash_after_eviction),
        cmocka_unit_test(test_match_duplicate_fingerprint),
        cmocka_unit_test(test_match_absent_fingerprint),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
