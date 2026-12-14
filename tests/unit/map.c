/*
 * Unit tests for include/utils/map.h and src/utils/map.c.
 *
 * The map is a two-level bucketized cuckoo hash table. Keys are either
 * fixed-size blobs or copied byte strings, and values are fixed-size blobs.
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

/* The normal build also links src/utils/map.c. Give the instrumented
   copy distinct names in both its declarations and its definitions. */
#define map_create     map_test_create
#define map_str_eq_fn  map_test_str_eq_fn
#define map_set        map_test_set
#define map_get        map_test_get
#define map_fuckoff    map_test_fuckoff
#define map_reset      map_test_reset
#define map_release    map_test_release
#include "utils/map.h"
#include "status.h"

/* Count allocations and inject failures only in the map implementation.
   Allocation numbers start at one. Including map.c also exposes rehash()
   to these tests without changing the public API. */
static size_t allocation_attempts;
static size_t allocation_to_fail;
static size_t live_allocations;

static void map_test_fail_allocation(size_t allocation) {
    allocation_attempts = 0;
    allocation_to_fail = allocation;
}

static void map_test_allow_allocations(void) {
    allocation_to_fail = 0;
}

static int reset_fault_injection(void **state) {
    map_test_allow_allocations();
    return 0;
}

static size_t map_test_allocation_attempts(void) {
    return allocation_attempts;
}

static size_t map_test_live_allocations(void) {
    return live_allocations;
}

static void *map_test_malloc(size_t size) {
    allocation_attempts++;
    if(allocation_attempts == allocation_to_fail) return NULL;
    void *ptr = malloc(size);
    if(ptr != NULL) live_allocations++;
    return ptr;
}

static void map_test_free(void *ptr) {
    if(ptr != NULL) live_allocations--;
    free(ptr);
}

/* The private remove() helper would conflict with stdio.h's remove(). */
#define remove map_test_remove
#define malloc map_test_malloc
#define free map_test_free
#include "../../src/utils/map.c"
#undef malloc
#undef free
#undef remove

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

/* Check the lookup before dereferencing it, evaluating it only once. */
#define assert_int_value(result, expected) do {         \
    const int *actual_ = (result);                     \
    assert_non_null(actual_);                          \
    assert_int_equal(*actual_, (expected));            \
} while(0)

/* All keys share both full hashes. This exercises equality even on misses. */
static map_key_t constant_hash(const void *restrict data, size_t size) {
    return 0;
}

static unsigned int g_initial_hash_calls = 0;

static map_key_t pair_initial_hash(const void *restrict data, size_t size) {
    const pair_key_t *key = (const pair_key_t *) data;
    assert_int_equal(size, sizeof(*key));
    g_initial_hash_calls++;
    return (map_key_t) (uint32_t) key->id;
}

static bool pair_eq_fn(
    const void *restrict key, const void *restrict matched_key, size_t size
) {
    const pair_key_t *left = (const pair_key_t *) key;
    const pair_key_t *right = (const pair_key_t *) matched_key;
    assert_int_equal(size, sizeof(*left));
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
        if(map->ctrl[i] != TEST_EMPTY_CTRL) {
            const char *stored;
            memcpy(&stored, (const char *) map->keys + i * map->key_n,
                sizeof(stored));
            return stored;
        }
    }

    return NULL;
}

/* Select ordinary seven-bit fingerprints so the expected control bytes
   are independent of map.c's handling of the reserved 0x7f pattern. */
static size_t collect_bucket_zero_keys(int *restrict keys, size_t want) {
    bool seen[128] = { false };
    size_t found = 0;
    int candidate = 0;

    while(found < want && candidate < 2000000) {
        map_hash_t hash = rapidhash(&candidate, sizeof(candidate));
        candidate++;

        if((hash & (MAP_INIT_BUCKET_COUNT - 1)) != 0) continue;

        uint8_t fprint = hash >> 57;
        if(fprint == 0x7F || seen[fprint]) continue;

        seen[fprint] = true;
        keys[found++] = candidate - 1;
    }

    return found;
}

/* The fingerprint matches multiple slots. find() filters by full hash. */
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

        uint8_t fprint = hash >> 57;
        if(fprint == 0x7F) continue;
        if(found == 0) target = fprint;
        else if(fprint != target) continue;

        keys[found++] = candidate - 1;
    }

    return found;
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

/* String slots hold exactly one pointer regardless of the supplied size. */
static void test_create_string_map_forces_pointer_key_size(void **state) {
    const uint32_t sizes[] = { 0, 1, sizeof(void *), sizeof(void *) + 8 };
    for(size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        map_t map;
        int value = 7;
        assert_int_equal(map_create(&map, NULL, map_str_eq_fn, sizes[i],
            sizeof(int), 0, true), STATUS_OK);
        assert_true(map.is_str_key);
        assert_int_equal(map.key_n, sizeof(void *));
        assert_int_equal(MAP_SET(&map, "alpha", &value), STATUS_OK);
        assert_int_value(MAP_GET(&map, "alpha"), value);
        map_release(&map);
    }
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
    assert_true(map.eq == map_str_eq_fn);
    assert_null(map.hasher);
    assert_int_equal(map.kicks, MAP_DEFAULT_CUCKOO_KICK_COUNT);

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

/* The standalone callback compares exactly the supplied byte count. */
static void test_str_eq_fn_bounded_prefix(void **state) {
    const char *stored = "hello";
    assert_true(map_str_eq_fn("hellX", &stored, 4));
    assert_false(map_str_eq_fn("hellX", &stored, 5));
}

/* String maps support arbitrary buffers, not only NUL-terminated text, so
   embedded zero bytes must compare correctly. */
static void test_str_eq_fn_embedded_nul_bytes(void **state) {
    static const char stored_bytes[5] = { 'a', '\0', 'b', 'c', 'd' };
    const char *stored = stored_bytes;

    assert_true(map_str_eq_fn(stored_bytes, &stored, 5));
    assert_false(map_str_eq_fn("a\0bcX", &stored, 5));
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
    assert_ptr_not_equal(got, &value);
    assert_int_equal(*got, 7);
    assert_int_equal(occupied_count(&map), 1);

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
    uint32_t key = 100;
    int value = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(key),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key) - 1, &value),
        STATUS_INVARG);
    assert_null(map_get(&map, &key, sizeof(key) - 1));
    assert_false(map_fuckoff(&map, &key, sizeof(key) - 1));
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
    assert_int_equal(g_initial_hash_calls, 1);

    int *got = (int *) map_get(&map, &equivalent, sizeof(equivalent));
    assert_non_null(got);
    assert_int_equal(*got, 70);
    assert_null(map_get(&map, &other, sizeof(other)));

    value = 71;
    assert_int_equal(map_set(&map, &equivalent, sizeof(equivalent),
        &value), STATUS_OK);
    assert_int_value(map_get(&map, &key, sizeof(key)), 71);
    assert_int_equal(occupied_count(&map), 1);

    assert_true(map_fuckoff(&map, &equivalent, sizeof(equivalent)));
    assert_null(map_get(&map, &key, sizeof(key)));
    assert_int_equal(g_initial_hash_calls, 7);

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
    assert_memory_equal(stored, "alpha", strlen("alpha"));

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

    assert_int_value(MAP_GET(&map, "name"), 1);
    assert_int_value(MAP_GET(&map, "Name"), 2);
    assert_int_equal(occupied_count(&map), 2);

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
    assert_int_value(MAP_GET(&map, "duplicate"), 2);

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
    assert_int_value(map_get(&map, &key, sizeof(key)), 40);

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
    assert_int_value(MAP_GET(&map, "keep-me"), 9);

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
    for(int i = 0; i < 100; i++)
        assert_int_value(map_get(&map, &i, sizeof(i)), i);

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
        assert_int_value(MAP_GET(&map, key), cycle);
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
    assert_int_value(map_get(&map, &key, sizeof(key)), 2);

    map_release(&map);
}

/* Probe every old key, including slots beyond the initial capacity. */
static void test_reset_clears_fixed_map(void **state) {
    map_t map;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);
    for(int i = 0; i < 1000; i++)
        assert_int_equal(map_set(&map, &i, sizeof(i), &i), STATUS_OK);

    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    assert_int_equal(occupied_count(&map), 1000);
    map_reset(&map);
    assert_int_equal(occupied_count(&map), 0);
    for(int i = 0; i < 1000; i++)
        assert_null(map_get(&map, &i, sizeof(i)));

    map_release(&map);
}

/* Reset owns all live string copies, including those moved by rehash.
   Deleted slots must be skipped. ASan/LSan check both frees and leaks. */
static void test_reset_clears_string_map(void **state) {
    map_t map;
    char key[32];
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);

    for(int i = 0; i < 1000; i++) {
        snprintf(key, sizeof(key), "reset-%d", i);
        assert_int_equal(MAP_SET(&map, key, &i), STATUS_OK);
    }
    assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
    for(int i = 0; i < 1000; i += 4) {
        snprintf(key, sizeof(key), "reset-%d", i);
        assert_true(map_fuckoff(&map, key, strlen(key)));
    }
    assert_int_equal(occupied_count(&map), 750);

    map_reset(&map);
    assert_int_equal(occupied_count(&map), 0);
    for(int i = 0; i < 1000; i++) {
        snprintf(key, sizeof(key), "reset-%d", i);
        assert_null(MAP_GET(&map, key));
    }

    map_reset(&map);
    int value = -1;
    assert_int_equal(MAP_SET(&map, "reset-1", &value), STATUS_OK);
    assert_int_value(MAP_GET(&map, "reset-1"), value);
    assert_int_equal(occupied_count(&map), 1);
    map_release(&map);
}

/* Require a fresh insertion. Updating a surviving entry would hide a
   broken reset. */
static void test_reset_then_set_works(void **state) {
    map_t map;
    int key = 1;
    int value = 1;
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    map_reset(&map);
    assert_null(map_get(&map, &key, sizeof(key)));
    assert_false(map_fuckoff(&map, &key, sizeof(key)));

    value = 2;
    assert_int_equal(map_set(&map, &key, sizeof(key), &value), STATUS_OK);
    assert_int_value(map_get(&map, &key, sizeof(key)), 2);

    map_release(&map);
}

static void test_reset_null_does_not_crash(void **state) {
    map_reset(NULL);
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

/* A caller may zero-initialize a map before attempting creation. */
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
    assert_null(MAP_GET(&map, "old"));
    assert_int_value(MAP_GET(&map, "new"), value);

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
    for(int i = 0; i < 1000; i++) {
        int expected = (i % 10 == 0) ? i + 5000 : i;
        assert_int_value(map_get(&map, &i, sizeof(i)), expected);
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
        else assert_int_value(got, i);
    }

    for(int i = 0; i < 1000; i += 3) {
        int updated = i + 1;
        assert_int_equal(map_set(&map, &i, sizeof(i), &updated), STATUS_OK);
    }
    for(int i = 0; i < 1000; i++)
        assert_int_value(map_get(&map, &i, sizeof(i)), i % 3 == 0 ? i + 1 : i);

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
    size_t found = collect_bucket_zero_keys(keys, TEST_BUCKET_ELEMENTS);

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
        assert_int_equal(map.ctrl[i], hash >> 57);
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
    int keys[TEST_BUCKET_ELEMENTS + 1];
    size_t found = TEST_BUCKET_ELEMENTS;
    assert_int_equal(collect_bucket_zero_keys(keys, found + 1), found + 1);

    /* The last resident of bucket zero gets kicked, not the extra key. */
    size_t victim = 0;
    while(victim < found && (XXH3_64bits(&keys[victim], sizeof(int))
        & (MAP_INIT_BUCKET_COUNT - 1)) == 0) victim++;
    assert_true(victim < found);
    int evicted = keys[victim];
    keys[victim] = keys[found - 1];
    keys[found - 1] = evicted;
    int extra = keys[found];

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
    assert_int_equal(second_hash_count(&map), 1);
    size_t bucket = XXH3_64bits(&evicted, sizeof(evicted))
        & (MAP_INIT_BUCKET_COUNT - 1);
    assert_true(map.ctrl[bucket * TEST_BUCKET_ELEMENTS] & 0x80U);
    assert_int_equal(map.hash[bucket * TEST_BUCKET_ELEMENTS].y,
        XXH3_64bits(&evicted, sizeof(evicted)));

    for(size_t i = 0; i < found; i++) {
        int *got = (int *) map_get(&map, &keys[i], sizeof(keys[i]));
        assert_non_null(got);
        assert_int_equal(*got, (int) i);
    }

    int *got = (int *) map_get(&map, &extra, sizeof(extra));
    assert_non_null(got);
    assert_int_equal(*got, extra_value);

    int updated = -1;
    assert_int_equal(map_set(&map, &evicted, sizeof(evicted), &updated),
        STATUS_OK);
    assert_int_value(map_get(&map, &evicted, sizeof(evicted)), updated);
    assert_int_equal(occupied_count(&map), found + 1);
    assert_true(map_fuckoff(&map, &evicted, sizeof(evicted)));
    assert_false(map_fuckoff(&map, &evicted, sizeof(evicted)));
    assert_null(map_get(&map, &evicted, sizeof(evicted)));
    assert_int_equal(second_hash_count(&map), 0);
    assert_int_value(map_get(&map, &extra, sizeof(extra)), extra_value);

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

static bool unexpected_equality(
    const void *restrict key, const void *restrict matched_key, size_t size
) {
    fail_msg("An absent fingerprint should skip equality");
    return false;
}

/* A key in the same bucket but with a fingerprint that was never stored
   makes match() return zero. map_get must return NULL without relying on
   the key equality callback being called. */
static void test_match_absent_fingerprint(void **state) {
    map_t map;
    int keys[2];
    size_t found = collect_bucket_zero_keys(keys, 2);

    assert_int_equal(found, 2);
    assert_int_equal(map_create(&map, NULL, unexpected_equality, sizeof(int),
        sizeof(int), 0, false), STATUS_OK);

    int value = 1;
    assert_int_equal(map_set(&map, &keys[0], sizeof(keys[0]), &value),
        STATUS_OK);
    assert_null(map_get(&map, &keys[1], sizeof(keys[1])));

    map_release(&map);
}

/* Full hashes match, so equality must reject earlier entries and misses. */
static void test_full_hash_collisions(void **state) {
    for(int string_keys = 0; string_keys <= 1; string_keys++) {
        map_t map;
        char key[32];
        assert_int_equal(map_create(&map, constant_hash,
            string_keys ? map_str_eq_fn : int_eq_fn,
            string_keys ? sizeof(char *) : sizeof(int), sizeof(int),
            0, string_keys), STATUS_OK);

        for(int i = 0; i < 40; i++) {
            snprintf(key, sizeof(key), "collision-%02d", i);
            assert_int_equal(map_set(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i), &i), STATUS_OK);
        }
        assert_int_equal(occupied_count(&map), 40);
        for(int i = 0; i < 40; i++) {
            snprintf(key, sizeof(key), "collision-%02d", i);
            assert_int_value(map_get(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i)), i);
        }

        int missing = 99;
        assert_null(map_get(&map, string_keys ? (void *) "collision-99" :
            &missing, string_keys ? strlen("collision-99") : sizeof(missing)));
        assert_false(map_fuckoff(&map,
            string_keys ? (void *) "collision-99" : &missing,
            string_keys ? strlen("collision-99") : sizeof(missing)));

        for(int i = 0; i < 40; i++) {
            int updated = i + 100;
            snprintf(key, sizeof(key), "collision-%02d", i);
            assert_int_equal(map_set(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i), &updated), STATUS_OK);
        }
        assert_int_equal(occupied_count(&map), 40);
        /* Delete in reverse order to keep unequal candidates in each probe. */
        for(int i = 39; i >= 0; i--) {
            snprintf(key, sizeof(key), "collision-%02d", i);
            assert_int_value(map_get(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i)), i + 100);
            assert_true(map_fuckoff(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i)));
            assert_null(map_get(&map, string_keys ? (void *) key : &i,
                string_keys ? strlen(key) : sizeof(i)));
            assert_int_equal(occupied_count(&map), i);
        }
        map_release(&map);
    }
}

/* Cover every partial map_create allocation, for both ownership modes. */
static void test_create_allocation_failures(void **state) {
    size_t baseline = map_test_live_allocations();
    for(int strings = 0; strings <= 1; strings++) {
        for(size_t allocation = 1; allocation <= 4; allocation++) {
            map_t map;
            map_test_fail_allocation(allocation);
            status_t result = map_create(&map, NULL,
                strings ? map_str_eq_fn : int_eq_fn,
                strings ? sizeof(char *) : sizeof(int), sizeof(int),
                0, strings);
            map_test_allow_allocations();
            assert_int_equal(result, STATUS_NOMEM);
            assert_int_equal(map_test_allocation_attempts(), allocation);
            assert_int_equal(map_test_live_allocations(), baseline);
        }
    }
}

static void test_string_copy_allocation_failure(void **state) {
    map_t map;
    int value = 42;
    size_t baseline = map_test_live_allocations();
    assert_int_equal(MAP_CREATE(&map, int), STATUS_OK);
    assert_int_equal(MAP_SET(&map, "existing", &value), STATUS_OK);
    size_t live = map_test_live_allocations();
    map_test_fail_allocation(1);
    status_t result = MAP_SET(&map, "new-key", &value);
    map_test_allow_allocations();
    assert_int_equal(result, STATUS_NOMEM);
    assert_int_equal(map_test_allocation_attempts(), 1);
    assert_int_equal(map_test_live_allocations(), live);
    assert_int_equal(occupied_count(&map), 1);
    assert_int_value(MAP_GET(&map, "existing"), value);
    assert_null(MAP_GET(&map, "new-key"));

    /* Updating an existing key needs no new key allocation. */
    map_test_fail_allocation(1);
    value++;
    result = MAP_SET(&map, "existing", &value);
    map_test_allow_allocations();
    assert_int_equal(result, STATUS_OK);
    assert_int_equal(map_test_allocation_attempts(), 0);
    assert_int_value(MAP_GET(&map, "existing"), value);
    assert_int_equal(MAP_SET(&map, "new-key", &value), STATUS_OK);
    map_release(&map);
    assert_int_equal(map_test_live_allocations(), baseline);
}

static void check_rehash_entries(map_t *map, bool strings) {
    char key[32];
    assert_int_equal(occupied_count(map), 100);
    for(int i = 0; i < 100; i++) {
        snprintf(key, sizeof(key), "rehash-%d", i);
        assert_int_value(map_get(map, strings ? (void *) key : &i,
            strings ? strlen(key) : sizeof(i)), i);
    }
}

/* Direct rehash failure must release only temporary storage. */
static void test_rehash_allocation_failures(void **state) {
    size_t baseline = map_test_live_allocations();
    for(int strings = 0; strings <= 1; strings++) {
        map_t map;
        char key[32];
        assert_int_equal(map_create(&map, NULL,
            strings ? map_str_eq_fn : int_eq_fn,
            strings ? sizeof(char *) : sizeof(int), sizeof(int),
            0, strings), STATUS_OK);
        for(int i = 0; i < 100; i++) {
            snprintf(key, sizeof(key), "rehash-%d", i);
            assert_int_equal(map_set(&map, strings ? (void *) key : &i,
                strings ? strlen(key) : sizeof(i), &i), STATUS_OK);
        }
        map_t original = map;
        size_t live = map_test_live_allocations();
        for(size_t allocation = 1; allocation <= 4; allocation++) {
            map_test_fail_allocation(allocation);
            status_t result = rehash(&map);
            map_test_allow_allocations();
            assert_int_equal(result, STATUS_NOMEM);
            assert_int_equal(map_test_allocation_attempts(), allocation);
            assert_int_equal(map_test_live_allocations(), live);
            assert_ptr_equal(map.keys, original.keys);
            assert_ptr_equal(map.values, original.values);
            assert_ptr_equal(map.ctrl, original.ctrl);
            assert_ptr_equal(map.hash, original.hash);
            assert_int_equal(map.nbuckets, original.nbuckets);
            check_rehash_entries(&map, strings);
        }
        assert_int_equal(rehash(&map), STATUS_OK);
        assert_int_equal(map.nbuckets, original.nbuckets * 2);
        check_rehash_entries(&map, strings);
        map_reset(&map);
        map_release(&map);
        assert_int_equal(map_test_live_allocations(), baseline);
    }
}

static map_key_t integer_initial_hash(const void *restrict data, size_t size) {
    return (map_key_t) *(const int *) data;
}

static map_key_t decimal_initial_hash(const void *restrict data, size_t size) {
    const unsigned char *digits = data;
    map_key_t result = 0;
    for(size_t i = 0; i < size; i++) {
        assert_true(digits[i] >= '0' && digits[i] <= '9');
        result = result * 10 + (digits[i] - '0');
    }
    return result;
}

/* Fill two distinct candidate buckets with different full hashes. Doubling
   the table can separate these keys, allowing a successful retry. */
static void find_growth_keys(int keys[65]) {
    size_t found = 0;
    for(int candidate = 0; candidate < 100000 && found < 65; candidate++) {
        map_key_t initial = (map_key_t) candidate;
        if((rapidhash(&initial, sizeof(initial)) & 7) == 0 &&
            (XXH3_64bits(&initial, sizeof(initial)) & 7) == 1)
            keys[found++] = candidate;
    }
    assert_int_equal(found, 65);
}

static void check_growth_rollback(bool strings) {
    int keys[65];
    find_growth_keys(keys);
    size_t baseline = map_test_live_allocations();
    const uint32_t kicks[] = { 2, 1, 3, 8, MAP_MAX_CUCKOO_KICK_COUNT };
    for(size_t limit = 0; limit < sizeof(kicks) / sizeof(kicks[0]); limit++) {
        for(size_t allocation = 1; allocation <= 4; allocation++) {
            map_t map;
            char key[32];
            assert_int_equal(map_create(&map,
                strings ? decimal_initial_hash : integer_initial_hash,
                strings ? map_str_eq_fn : int_eq_fn,
                strings ? sizeof(char *) : sizeof(int), sizeof(int),
                kicks[limit], strings), STATUS_OK);
            for(int i = 0; i < 64; i++) {
                snprintf(key, sizeof(key), "%d", keys[i]);
                assert_int_equal(map_set(&map, strings ? (void *) key : &keys[i],
                    strings ? strlen(key) : sizeof(keys[i]), &i), STATUS_OK);
            }
            assert_int_equal(map.nbuckets, MAP_INIT_BUCKET_COUNT);
            assert_int_equal(occupied_count(&map), 64);
            map_t original = map;
            size_t live = map_test_live_allocations();
            int value = 64;
            snprintf(key, sizeof(key), "%d", keys[64]);
            map_test_fail_allocation(allocation + strings);
            status_t result = map_set(&map,
                strings ? (void *) key : &keys[64],
                strings ? strlen(key) : sizeof(keys[64]), &value);
            map_test_allow_allocations();
            assert_int_equal(result, STATUS_NOMEM);
            assert_int_equal(map_test_allocation_attempts(), allocation + strings);
            assert_int_equal(map_test_live_allocations(), live);
            assert_int_equal(map.nbuckets, original.nbuckets);
            assert_ptr_equal(map.keys, original.keys);
            assert_ptr_equal(map.values, original.values);
            assert_ptr_equal(map.ctrl, original.ctrl);
            assert_ptr_equal(map.hash, original.hash);
            assert_int_equal(occupied_count(&map), 64);
            /* Check the attempted value is absent before looking up a string
               whose temporary copy has already been freed on failure. */
            if(strings) {
                for(size_t slot = 0; slot < map.nbuckets * TEST_BUCKET_ELEMENTS; slot++)
                    if(map.ctrl[slot] != TEST_EMPTY_CTRL)
                        assert_int_not_equal(((int *) map.values)[slot], value);
            }
            assert_null(map_get(&map, strings ? (void *) key : &keys[64],
                strings ? strlen(key) : sizeof(keys[64])));
            for(int i = 0; i < 64; i++) {
                snprintf(key, sizeof(key), "%d", keys[i]);
                assert_int_value(map_get(&map, strings ? (void *) key : &keys[i],
                    strings ? strlen(key) : sizeof(keys[i])), i);
            }
            snprintf(key, sizeof(key), "%d", keys[64]);
            assert_int_equal(map_set(&map, strings ? (void *) key : &keys[64],
                strings ? strlen(key) : sizeof(keys[64]), &value), STATUS_OK);
            assert_true(map.nbuckets > original.nbuckets);
            assert_int_equal(occupied_count(&map), 65);
            for(int i = 0; i <= 64; i++) {
                snprintf(key, sizeof(key), "%d", keys[i]);
                assert_int_value(map_get(&map, strings ? (void *) key : &keys[i],
                    strings ? strlen(key) : sizeof(keys[i])), i);
            }
            map_release(&map);
            assert_int_equal(map_test_live_allocations(), baseline);
        }
    }
}

static void test_set_growth_allocation_failures(void **state) {
    check_growth_rollback(false);
}

static void test_string_growth_failure_preserves_keys(void **state) {
    check_growth_rollback(true);
}

/* Build a valid source layout whose reinsert order needs another rehash.
   Buckets 0 and 1 fill before the final key in bucket 2 is visited. That key
   first evicts from 0, then from 1, exhausting the single allowed kick. */
static void test_recursive_rehash_allocation_failures(void **state) {
    int keys[65];
    size_t first = 0, second = 0;
    bool last = false;
    for(int candidate = 0; candidate < 100000; candidate++) {
        map_key_t initial = (map_key_t) candidate;
        unsigned x = rapidhash(&initial, sizeof(initial)) & 15;
        unsigned y = XXH3_64bits(&initial, sizeof(initial)) & 15;
        if(x == 0 && y == 1 && first < 32) keys[first++] = candidate;
        if(x == 1 && y == 2 && second < 32) keys[32 + second++] = candidate;
        if(x == 0 && y == 2 && !last) { keys[64] = candidate; last = true; }
        if(first == 32 && second == 32 && last) break;
    }
    assert_int_equal(first, 32);
    assert_int_equal(second, 32);
    assert_true(last);
    size_t baseline = map_test_live_allocations();
    for(int strings = 0; strings <= 1; strings++) {
        map_t map;
        char key[32];
        assert_int_equal(map_create(&map,
            strings ? decimal_initial_hash : integer_initial_hash,
            strings ? map_str_eq_fn : int_eq_fn,
            strings ? sizeof(char *) : sizeof(int), sizeof(int),
            1, strings), STATUS_OK);
        /* First 31 A keys, then C, then 32 B keys, then the final A key. */
        for(int step = 0; step < 65; step++) {
            int index = step < 31 ? step : step == 31 ? 64 :
                step < 64 ? step : 31;
            snprintf(key, sizeof(key), "%d", keys[index]);
            assert_int_equal(map_set(&map, strings ? (void *) key : &keys[index],
                strings ? strlen(key) : sizeof(keys[index]), &index), STATUS_OK);
        }
        assert_int_equal(map.nbuckets, MAP_INIT_BUCKET_COUNT);
        assert_int_equal(occupied_count(&map), 65);
        map_t original = map;
        size_t live = map_test_live_allocations();
        for(size_t allocation = 5; allocation <= 8; allocation++) {
            map_test_fail_allocation(allocation);
            status_t result = rehash(&map);
            map_test_allow_allocations();
            assert_int_equal(result, STATUS_NOMEM);
            assert_int_equal(map_test_allocation_attempts(), allocation);
            assert_int_equal(map_test_live_allocations(), live);
            assert_int_equal(map.nbuckets, original.nbuckets);
            assert_ptr_equal(map.keys, original.keys);
            assert_ptr_equal(map.values, original.values);
            assert_ptr_equal(map.ctrl, original.ctrl);
            assert_ptr_equal(map.hash, original.hash);
            assert_int_equal(occupied_count(&map), 65);
            for(int i = 0; i < 65; i++) {
                snprintf(key, sizeof(key), "%d", keys[i]);
                assert_int_value(map_get(&map, strings ? (void *) key : &keys[i],
                    strings ? strlen(key) : sizeof(keys[i])), i);
            }
        }
        assert_int_equal(rehash(&map), STATUS_OK);
        assert_true(map.nbuckets > original.nbuckets * 2);
        for(int i = 0; i < 65; i++) {
            snprintf(key, sizeof(key), "%d", keys[i]);
            assert_int_value(map_get(&map, strings ? (void *) key : &keys[i],
                strings ? strlen(key) : sizeof(keys[i])), i);
        }
        map_release(&map);
        assert_int_equal(map_test_live_allocations(), baseline);
    }
}

/* All seven-bit windows are full. Adding the second-hash flag must
   still produce an occupied control byte (upstream #69). */
static void test_fingerprint_window_exhaustion(void **state) {
    uint8_t fp = fingerprint(UINT64_MAX);
    assert_true(fp <= 0x7F);
    assert_int_not_equal(fp | 0x80U, TEST_EMPTY_CTRL);
}

/* Compare every possible search byte against an independent linear scan,
   including repeated matches, the top bit, and the empty marker. */
static void test_match_against_linear_scan(void **state) {
    uint8_t controls[TEST_BUCKET_ELEMENTS + 1];
    for(unsigned round = 0; round < 32; round++) {
        for(unsigned i = 0; i < TEST_BUCKET_ELEMENTS; i++)
            controls[i + 1] = (uint8_t) (round * 8 + i % 9);
        for(unsigned byte = 0; byte <= UINT8_MAX; byte++) {
            uint32_t expected = 0;
            for(unsigned i = 0; i < TEST_BUCKET_ELEMENTS; i++)
                if(controls[i + 1] == byte) expected |= UINT32_C(1) << i;
            assert_int_equal(match(controls + 1, (uint8_t) byte), expected);
        }
    }
}

/* A direct-address reference table independent of hashing and placement.
   Positive values identify the last write. Zero means absent. */
enum { MODEL_KEYS = 1024 };

static uint32_t next_sample(uint32_t *seed) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static void check_model_entry(const map_t *map, int id, int expected, int step) {
    char name[32];
    snprintf(name, sizeof(name), "symbol_%d", id);
    const int *actual = map->is_str_key ? MAP_GET(map, name) :
        map_get(map, &id, sizeof(id));
    if(expected ? (!actual || *actual != expected) : actual != NULL)
        fail_msg("step %d, key %d, expected %d (0 = absent), got %s%d",
            step, id, expected, actual ? "" : "absent ", actual ? *actual : 0);
}

static void check_model(const map_t *map, const int *model, int step) {
    size_t count = 0;
    for(int i = 0; i < MODEL_KEYS; i++) {
        check_model_entry(map, i, model[i], step);
        if(model[i]) count++;
    }
    assert_int_equal(occupied_count(map), count);
}

static void run_model(bool strings) {
    size_t baseline = map_test_live_allocations();
    map_t map;
    assert_int_equal(map_create(&map, NULL, strings ? map_str_eq_fn : int_eq_fn,
        strings ? sizeof(char *) : sizeof(int), sizeof(int), 8, strings), STATUS_OK);
    int model[MODEL_KEYS] = { 0 };
    uint32_t seed = UINT32_C(0xC0FFEE);
    for(int step = 1; step <= 16384; step++) {
        int id = next_sample(&seed) % MODEL_KEYS;
        unsigned op = next_sample(&seed) % 4;
        char name[32];
        snprintf(name, sizeof(name), "symbol_%d", id);
        const void *key = strings ? (const void *) name : (const void *) &id;
        size_t size = strings ? strlen(name) : sizeof(id);
        if(op < 2) {
            assert_int_equal(map_set(&map, key, size, &step), STATUS_OK);
            model[id] = step;
        } else if(op == 2) {
            bool deleted = map_fuckoff(&map, key, size);
            if(deleted != (model[id] != 0))
                fail_msg("unexpected deletion at step %d, key %d", step, id);
            model[id] = 0;
        }
        check_model_entry(&map, id, model[id], step);
        if(step % 256 == 0) check_model(&map, model, step);
        if(step % 4096 == 0) {
            assert_true(map.nbuckets > MAP_INIT_BUCKET_COUNT);
            map_reset(&map);
            memset(model, 0, sizeof(model));
            check_model(&map, model, step);
        }
    }
    map_release(&map);
    assert_int_equal(map_test_live_allocations(), baseline);
}

static void test_fixed_randomized_operations(void **state) {
    run_model(false);
}

static void test_string_randomized_operations(void **state) {
    run_model(true);
}

/* Keep both candidate buckets in use while rotating holes among keys
   with identical hashes. Check survivors before filling the holes. */
static void test_collision_churn(void **state) {
    size_t baseline = map_test_live_allocations();
    map_t map;
    assert_int_equal(map_create(&map, constant_hash, map_str_eq_fn,
        sizeof(char *), sizeof(int), 0, true), STATUS_OK);
    int model[48] = { 0 };
    for(int round = 0; round < 64; round++) {
        for(int i = 0; i < 48; i++) {
            char key[16];
            snprintf(key, sizeof(key), "id_%02d", i);
            if(round && (i + round) % 3 == 0) {
                assert_true(MAP_FUCKOFF(&map, key));
                assert_null(MAP_GET(&map, key));
                model[i] = 0;
            } else if(round) {
                assert_int_value(MAP_GET(&map, key), model[i]);
            }
        }
        for(int i = 0; i < 48; i++) {
            char key[16];
            snprintf(key, sizeof(key), "id_%02d", i);
            if(!model[i]) {
                model[i] = 1 + round * 48 + i;
                assert_int_equal(MAP_SET(&map, key, &model[i]), STATUS_OK);
            }
            assert_int_value(MAP_GET(&map, key), model[i]);
        }
        assert_int_equal(occupied_count(&map), 48);
    }
    map_release(&map);
    assert_int_equal(map_test_live_allocations(), baseline);
}

/* Odd-sized values exercise every byte of the stride. Keep a second map
   alive through bulk deletion, regrowth and release of the first. */
static void test_large_values_across_regrowth(void **state) {
    size_t baseline = map_test_live_allocations();
    map_t map, other;
    unsigned char bytes[513];
    assert_int_equal(map_create(&map, NULL, int_eq_fn, sizeof(int),
        sizeof(bytes), 0, false), STATUS_OK);
    assert_int_equal(MAP_CREATE(&other, int), STATUS_OK);
    int marker = 42;
    assert_int_equal(MAP_SET(&other, "symbol", &marker), STATUS_OK);
    size_t buckets_before_delete = 0;
    for(int i = 0; i < 2048; i++) {
        for(size_t j = 0; j < sizeof(bytes); j++)
            bytes[j] = (unsigned char) ((j % 2 ? i : i >> 8) + j * 17);
        assert_int_equal(map_set(&map, &i, sizeof(i), bytes), STATUS_OK);
        if(i == 511) {
            buckets_before_delete = map.nbuckets;
            for(int k = 0; k < 480; k++)
                assert_true(map_fuckoff(&map, &k, sizeof(k)));
            assert_int_equal(occupied_count(&map), 32);
            assert_int_value(MAP_GET(&other, "symbol"), marker);
        }
    }
    assert_true(map.nbuckets > buckets_before_delete);
    assert_int_equal(occupied_count(&map), 2048 - 480);
    for(int i = 0; i < 2048; i++) {
        const unsigned char *actual = map_get(&map, &i, sizeof(i));
        if(i < 480) {
            assert_null(actual);
            continue;
        }
        assert_non_null(actual);
        for(size_t j = 0; j < sizeof(bytes); j++)
            bytes[j] = (unsigned char) ((j % 2 ? i : i >> 8) + j * 17);
        assert_memory_equal(actual, bytes, sizeof(bytes));
    }
    map_release(&map);
    assert_int_value(MAP_GET(&other, "symbol"), marker);
    map_release(&other);
    assert_int_equal(map_test_live_allocations(), baseline);
}

/******************************************************************************/
/* Main */
/******************************************************************************/

int main(int argc, char **argv) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_fingerprint_window_exhaustion),
        cmocka_unit_test(test_match_against_linear_scan),
        cmocka_unit_test(test_fixed_randomized_operations),
        cmocka_unit_test(test_string_randomized_operations),
        cmocka_unit_test(test_collision_churn),
        cmocka_unit_test(test_large_values_across_regrowth),
        cmocka_unit_test(test_full_hash_collisions),
        cmocka_unit_test_teardown(test_create_allocation_failures,
            reset_fault_injection),
        cmocka_unit_test_teardown(test_string_copy_allocation_failure,
            reset_fault_injection),
        cmocka_unit_test_teardown(test_rehash_allocation_failures,
            reset_fault_injection),
        cmocka_unit_test_teardown(test_set_growth_allocation_failures,
            reset_fault_injection),
        cmocka_unit_test_teardown(test_string_growth_failure_preserves_keys,
            reset_fault_injection),
        cmocka_unit_test_teardown(test_recursive_rehash_allocation_failures,
            reset_fault_injection),
        /* map_create */
        cmocka_unit_test(test_create_fixed_map_sets_fields),
        cmocka_unit_test(test_create_string_map_forces_pointer_key_size),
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
        cmocka_unit_test(test_string_key_is_copied),
        cmocka_unit_test(test_string_get_missing),
        cmocka_unit_test(test_string_empty_key_rejected),
        cmocka_unit_test(test_string_embedded_nul_key),
        cmocka_unit_test(test_string_long_key),
        cmocka_unit_test(test_string_many_keys_rehash),
        cmocka_unit_test(test_string_case_sensitive),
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
        cmocka_unit_test(test_reset_null_does_not_crash),

        /* map_release */
        cmocka_unit_test(test_release_empty_map),
        cmocka_unit_test(test_release_after_delete),
        cmocka_unit_test(test_release_null),
        cmocka_unit_test(test_release_zeroed_struct),
        cmocka_unit_test(test_release_twice),
        cmocka_unit_test(test_release_then_recreate),

        /* Growth and rehashing */
        cmocka_unit_test(test_growth_fixed_many_keys),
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

    /* Use the registered tests as the single source of names for coverage. */
    size_t count = sizeof(tests) / sizeof(tests[0]);
    if(argc == 2 && strcmp(argv[1], "--list") == 0) {
        for(size_t i = 0; i < count; i++) puts(tests[i].name);
        return 0;
    }
    if(argc == 2) {
        for(size_t i = 0; i < count; i++) {
            if(strcmp(argv[1], tests[i].name) == 0) {
                const struct CMUnitTest selected[] = { tests[i] };
                return cmocka_run_group_tests(selected, NULL, NULL);
            }
        }
    }
    if(argc != 1) {
        fprintf(stderr, "Usage: %s [--list | test_name]\n", argv[0]);
        return 2;
    }
    return cmocka_run_group_tests(tests, NULL, NULL);
}
