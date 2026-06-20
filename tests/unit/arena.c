#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <cmocka.h>

#include "utils/arena.h"
#include "status.h"

/*************************************************************************/
/* Creation of Arena */
/*************************************************************************/

/* Create an arena with block size set to 64KB */
static void test_create_an_arena(void **state) {
    struct arena a;
    int status = arena_create(&a, 64*1024);
    assert_int_equal(MCC_OK, status);
    assert_null(a.tail);
    assert_int_equal(a.block_size, 64*1024);
    arena_release(&a);
}

/* Create an arena with block size set to 0 */
static void test_create_an_arena_size_0(void **state) {
    struct arena a;
    int status = arena_create(&a, 0);
    assert_int_equal(MCC_OK, status);
    assert_null(a.tail);
    assert_int_equal(a.block_size, ARENA_DEFAULT_BLOCK_SIZE);
    arena_release(&a);
}

/* Create an arena with a very large block size */
static void test_create_an_arena_large_block(void **state) {
    struct arena a;
    int status = arena_create(&a, 1024 * 1024);
    assert_int_equal(MCC_OK, status);
    assert_null(a.tail);
    assert_int_equal(a.block_size, 1024 * 1024);
    arena_release(&a);
}

/* Create an arena with block size set to 1 */
static void test_create_an_arena_tiny_block(void **state) {
    struct arena a;
    int status = arena_create(&a, 1);
    assert_int_equal(MCC_OK, status);
    assert_null(a.tail);
    assert_int_equal(a.block_size, 1);
    arena_release(&a);
}

/*************************************************************************/
/* Arena memory allocation */
/*************************************************************************/

/* Allocate memory in block of an arena */
static void test_arena_malloc(void **state) {
    struct arena a; 
    arena_create(&a, 0);
    
    arena_malloc(&a, 16*1024, 8);

    assert_non_null(a.tail);
    assert_int_equal(a.block_size, 64*1024);

    assert_int_equal(a.tail->capacity, 64*1024);
    assert_null(a.tail->next);
    assert_int_equal(a.tail->used, 16*1024);

    arena_release(&a);
}

/* Allocate memory to full capacity of a block in an arena */
static void test_arena_malloc_full_cap(void **state) {
    struct arena a; 
    arena_create(&a, 0);
    
    arena_malloc(&a, 64*1024, 8);

    assert_non_null(a.tail);
    assert_int_equal(a.block_size, 64*1024);

    /** 
     * Look at test_arena_malloc test case, the capacity is
     * exactly `64KB` but for a full capacity allocation it is
     * `64KB + offset`. This is a little confusing
    */
    assert_int_equal(a.tail->capacity, 64*1024 + 8);
    assert_null(a.tail->next);
    assert_int_equal(a.tail->used, 64*1024);

    arena_release(&a);
}

/* Allocate memory greater than capacity of a block in an arena*/
static void test_arena_malloc_greater_cap(void **state) {
    struct arena a; 
    arena_create(&a, 0);
    
    arena_malloc(&a, (64 + 16)*1024, 8);

    assert_non_null(a.tail);
    assert_int_equal(a.block_size, (64)*1024); // Don't panic, it's just the default block size

    assert_int_equal(a.tail->capacity, (64 + 16)*1024 + 8);
    assert_null(a.tail->next);
    assert_int_equal(a.tail->used, (64 + 16)*1024);

    arena_release(&a);
}

/* Allocate memory in an empty arena(NULL) */
static void test_arena_malloc_empty_arena(void **state) {
    void *res = arena_malloc(NULL, 0, 8);

    assert_null(res);
}

/* Allocate memory in an arena with size 0 */
static void test_arena_malloc_size_0(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);
    
    void *res = arena_malloc(&a, 0, 8);

    assert_non_null(res);
    assert_int_equal(a.tail->used, 0);
    
    arena_release(&a);
}

/* Allocate memory with alignment not a power of 2 */
static void test_arena_malloc_align_not_power_of_2(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 3);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (sizeof(void *) - 1)) == 0);
    assert_int_equal(a.tail->used, 64);

    void *q = arena_malloc(&a, 32, 6);
    assert_non_null(q);
    assert_true(((uintptr_t)q & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

/* Allocate memory with alignment set to big power of 2 */
static void test_arena_malloc_align_big_power_of_2(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 64, 16);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

/* Allocate 2 blocks and check alignment */
static void test_arena_malloc_two_blocks(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p1 = arena_malloc(&a, 512, 8);
    assert_non_null(p1);

    void *p2 = arena_malloc(&a, 600, 8);
    assert_non_null(p2);

    assert_non_null(a.tail);
    assert_non_null(a.tail->next);
    assert_ptr_equal(p2, a.tail->data);
    assert_int_equal(a.tail->used, 600);
    assert_int_equal(a.tail->next->used, 512);

    arena_release(&a);
}

/* Allocate memory and store data */
static void test_arena_malloc_store_data(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *p = (char *)arena_malloc(&a, 16, 8);
    assert_non_null(p);

    const char *msg = "hello arena";
    memcpy(p, msg, strlen(msg) + 1);
    assert_string_equal(p, msg);

    arena_release(&a);
}

/* Allocate with alignment = 0 (should behave as sizeof(void*)) */
static void test_arena_malloc_align_0(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 0);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (sizeof(void *) - 1)) == 0);
    assert_int_equal(a.tail->used, 64);

    arena_release(&a);
}

/* Allocate with alignment smaller than sizeof(void*) */
static void test_arena_malloc_align_below_min(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p1 = arena_malloc(&a, 64, 1);
    assert_non_null(p1);
    assert_true(((uintptr_t)p1 & (sizeof(void *) - 1)) == 0);

    void *p2 = arena_malloc(&a, 64, 2);
    assert_non_null(p2);
    assert_true(((uintptr_t)p2 & (sizeof(void *) - 1)) == 0);

    void *p3 = arena_malloc(&a, 64, 4);
    assert_non_null(p3);
    assert_true(((uintptr_t)p3 & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

/* Allocate with alignment = 32 (power of 2, bigger than sizeof(void*)) */
static void test_arena_malloc_align_32(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 64, 32);
    assert_non_null(p);

    arena_release(&a);
}

/* Multiple small allocations in the same block */
static void test_arena_malloc_multiple_small(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p1 = arena_malloc(&a, 100, 8);
    assert_non_null(p1);
    assert_int_equal(a.tail->used, 100);

    void *p2 = arena_malloc(&a, 100, 8);
    assert_non_null(p2);
    assert_int_equal(a.tail->used, 204);

    void *p3 = arena_malloc(&a, 100, 8);
    assert_non_null(p3);
    assert_int_equal(a.tail->used, 308);

    assert_null(a.tail->next);
    assert_true((char*)p2 > (char*)p1);
    assert_true((char*)p3 > (char*)p2);
    assert_true((char*)p3 + 100 <= (char*)a.tail->data + a.tail->capacity);

    arena_release(&a);
}

/* Fill a block to exact capacity with multiple allocations */
static void test_arena_malloc_fill_block_exactly(void **state) {
    struct arena a;
    arena_create(&a, 2048);

    void *p1 = arena_malloc(&a, 512, 8);
    assert_non_null(p1);
    assert_int_equal(a.tail->used, 512);

    void *p2 = arena_malloc(&a, 512, 8);
    assert_non_null(p2);
    assert_int_equal(a.tail->used, 1024);

    void *p3 = arena_malloc(&a, 512, 8);
    assert_non_null(p3);
    assert_int_equal(a.tail->used, 1536);

    void *p4 = arena_malloc(&a, 512, 8);
    assert_non_null(p4);
    assert_int_equal(a.tail->used, 2048);

    /* Next allocation should create a new block */
    void *p5 = arena_malloc(&a, 512, 8);
    assert_non_null(p5);
    assert_non_null(a.tail->next);
    assert_int_equal(a.tail->used, 512);
    assert_int_equal(a.tail->next->used, 2048);

    arena_release(&a);
}

/* Create three blocks and verify the linked list chain */
static void test_arena_malloc_three_blocks(void **state) {
    struct arena a;
    arena_create(&a, 256);

    void *p1 = arena_malloc(&a, 200, 8);
    assert_non_null(p1);
    assert_null(a.tail->next);

    void *p2 = arena_malloc(&a, 200, 8);
    assert_non_null(p2);
    assert_non_null(a.tail->next);
    assert_null(a.tail->next->next);
    assert_int_equal(a.tail->capacity, 256);
    assert_int_equal(a.tail->next->capacity, 256);

    void *p3 = arena_malloc(&a, 200, 8);
    assert_non_null(p3);
    assert_non_null(a.tail->next);
    assert_non_null(a.tail->next->next);
    assert_null(a.tail->next->next->next);

    /* Three distinct blocks in reverse order */
    assert_ptr_equal(p3, a.tail->data);
    assert_ptr_equal(p2, a.tail->next->data);
    assert_ptr_equal(p1, a.tail->next->next->data);

    arena_release(&a);
}

/* Verify allocations don't overlap by writing distinct patterns */
static void test_arena_malloc_no_overlap(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *p1 = (char *)arena_malloc(&a, 32, 8);
    char *p2 = (char *)arena_malloc(&a, 32, 8);
    char *p3 = (char *)arena_malloc(&a, 32, 8);
    assert_non_null(p1);
    assert_non_null(p2);
    assert_non_null(p3);

    memset(p1, 0xAA, 32);
    memset(p2, 0xBB, 32);
    memset(p3, 0xCC, 32);

    for(int i = 0; i < 32; i++) {
        assert_true(p1[i] == (char)0xAA);
        assert_true(p2[i] == (char)0xBB);
        assert_true(p3[i] == (char)0xCC);
    }

    arena_release(&a);
}

/* Allocate with size = 0 when a block already exists */
static void test_arena_malloc_size_0_with_existing_block(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);
    assert_int_equal(a.tail->used, 512);

    void *p = arena_malloc(&a, 0, 8);
    assert_non_null(p);
    /* used should stay same since size=0 */
    assert_int_equal(a.tail->used, 512);

    arena_release(&a);
}

/*************************************************************************/
/* Arena zeroed allocation (arena_calloc) */
/*************************************************************************/

/* Allocate zeroed-out memory */
static void test_arena_calloc(void **state) {
    struct arena a;
    arena_create(&a, 0);

    int *arr = (int *)arena_calloc(&a, 10, sizeof(int), 8);
    assert_non_null(arr);
    for(int i = 0; i < 10; i++)
        assert_int_equal(arr[i], 0);

    arena_release(&a);
}

/* Allocate with overflow (count * size wraps around) */
static void test_arena_calloc_overflow(void **state) {
    struct arena a;
    arena_create(&a, 0);

    void *p = arena_calloc(&a, SIZE_MAX, 2, 8);
    assert_null(p);

    arena_release(&a);
}

/* Calloc with count = 0 */
static void test_arena_calloc_count_zero(void **state) {
    struct arena a;
    arena_create(&a, 0);

    void *p = arena_calloc(&a, 0, 100, 8);
    assert_non_null(p);

    arena_release(&a);
}

/* Calloc with size = 0 */
static void test_arena_calloc_size_zero(void **state) {
    struct arena a;
    arena_create(&a, 0);

    void *p = arena_calloc(&a, 100, 0, 8);
    assert_non_null(p);

    arena_release(&a);
}

/* Calloc with count = 1 (single element) */
static void test_arena_calloc_single(void **state) {
    struct arena a;
    arena_create(&a, 0);

    int *p = (int *)arena_calloc(&a, 1, sizeof(int), 8);
    assert_non_null(p);
    assert_int_equal(*p, 0);

    arena_release(&a);
}

/* Oversized calloc that creates a block larger than default */
static void test_arena_calloc_oversized(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    int *arr = (int *)arena_calloc(&a, 300, sizeof(int), 8);
    assert_non_null(arr);
    assert_int_equal(a.tail->capacity, 300 * (int)sizeof(int) + 8);
    for(int i = 0; i < 300; i++)
        assert_int_equal(arr[i], 0);

    arena_release(&a);
}

/*************************************************************************/
/* Arena reset */
/*************************************************************************/

/* Reset arena and verify blocks are reusable */
static void test_arena_reset(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);
    assert_int_equal(a.tail->used, 512);

    arena_reset(&a);
    assert_non_null(a.tail);
    assert_int_equal(a.tail->used, 0);

    void *p = arena_malloc(&a, 256, 8);
    assert_non_null(p);

    arena_release(&a);
}

/* Reset an empty arena (no blocks) */
static void test_arena_reset_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);
    assert_null(a.tail);

    arena_reset(&a);
    assert_null(a.tail);

    arena_release(&a);
}

/* Reset arena with multiple blocks - verify ALL blocks are reset */
static void test_arena_reset_multiple_blocks(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);
    assert_int_equal(a.tail->used, 200);
    assert_int_equal(a.tail->next->used, 200);
    assert_int_equal(a.tail->next->next->used, 200);

    arena_reset(&a);
    assert_int_equal(a.tail->used, 0);
    assert_int_equal(a.tail->next->used, 0);
    assert_int_equal(a.tail->next->next->used, 0);

    /* After reset, new allocation should go into the tail block */
    void *p = arena_malloc(&a, 128, 8);
    assert_non_null(p);
    assert_ptr_equal(p, a.tail->data);
    assert_int_equal(a.tail->used, 128);
    assert_int_equal(a.tail->next->used, 0);

    arena_release(&a);
}

/* Consecutive resets without intervening allocations */
static void test_arena_reset_twice(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);
    assert_int_equal(a.tail->used, 512);

    arena_reset(&a);
    assert_int_equal(a.tail->used, 0);

    arena_reset(&a);
    assert_int_equal(a.tail->used, 0);

    arena_release(&a);
}

/* Reset then allocate larger than block size */
static void test_arena_reset_then_oversized(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);
    arena_reset(&a);

    void *p = arena_malloc(&a, 2048, 8);
    assert_non_null(p);
    assert_int_equal(a.tail->capacity, 2048 + 8);
    assert_int_equal(a.tail->used, 2048);
    /* Old block still exists in chain after reset */
    assert_non_null(a.tail->next);
    assert_int_equal(a.tail->next->used, 0);

    arena_release(&a);
}

/*************************************************************************/
/* Arena string duplication */
/*************************************************************************/

/* Duplicate first n characters of a string */
static void test_arena_strndup(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello world", 5);
    assert_non_null(s);
    assert_string_equal(s, "hello");

    arena_release(&a);
}

/* Duplicate with n = 0 should return NULL */
static void test_arena_strndup_n_zero(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello", 0);
    assert_null(s);

    arena_release(&a);
}

/* Duplicate with n exactly equal to strlen(s) */
static void test_arena_strndup_n_equals_len(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello", 5);
    assert_non_null(s);
    assert_int_equal(strlen(s), 5);
    assert_string_equal(s, "hello");

    arena_release(&a);
}

/* Duplicate with n greater than strlen(s) */
static void test_arena_strndup_n_greater_than_len(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char buf[20];
    memcpy(buf, "hi\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 18);
    strcpy(buf, "hi");

    char *s = arena_strndup(&a, buf, 10);
    assert_non_null(s);
    assert_memory_equal(s, buf, 10);
    assert_true(s[10] == '\0');

    arena_release(&a);
}

/* Duplicate with empty source string and n > 0 */
static void test_arena_strndup_empty_src(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char buf[10];
    memset(buf, 0xAB, sizeof(buf));

    char *s = arena_strndup(&a, buf, 5);
    assert_non_null(s);
    assert_memory_equal(s, buf, 5);
    assert_true(s[5] == '\0');

    arena_release(&a);
}

/* Duplicate full string */
static void test_arena_strdup(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strdup(&a, "hello arena");
    assert_non_null(s);
    assert_string_equal(s, "hello arena");

    arena_release(&a);
}

/* Duplicate empty string */
static void test_arena_strdup_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strdup(&a, "");
    assert_null(s);

    arena_release(&a);
}

/* Duplicate a long string */
static void test_arena_strdup_long(void **state) {
    struct arena a;
    arena_create(&a, 0);

    const char *long_str =
        "aaaaaaaaaabbbbbbbbbbccccccccccddddddddddeeeeeeeeee"
        "ffffffffffgggggggggghhhhhhhhhhiiiiiiiiiijjjjjjjjjj";
    char *s = arena_strdup(&a, long_str);
    assert_non_null(s);
    assert_string_equal(s, long_str);
    assert_int_equal(strlen(s), 100);

    arena_release(&a);
}

/*************************************************************************/
/* Arena release */
/*************************************************************************/

/* Release an arena with no allocations */
static void test_arena_release_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);
    arena_release(&a);
}

/* Release an arena with multiple blocks */
static void test_arena_release_multiple_blocks(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);

    arena_release(&a);
}

/*************************************************************************/

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_create_an_arena),
        cmocka_unit_test(test_create_an_arena_size_0),
        cmocka_unit_test(test_create_an_arena_large_block),
        cmocka_unit_test(test_create_an_arena_tiny_block),

        cmocka_unit_test(test_arena_malloc),
        cmocka_unit_test(test_arena_malloc_full_cap),
        cmocka_unit_test(test_arena_malloc_greater_cap),
        cmocka_unit_test(test_arena_malloc_empty_arena),
        cmocka_unit_test(test_arena_malloc_size_0),
        cmocka_unit_test(test_arena_malloc_align_not_power_of_2),
        cmocka_unit_test(test_arena_malloc_align_big_power_of_2),
        cmocka_unit_test(test_arena_malloc_two_blocks),
        cmocka_unit_test(test_arena_malloc_store_data),
        cmocka_unit_test(test_arena_malloc_align_0),
        cmocka_unit_test(test_arena_malloc_align_below_min),
        cmocka_unit_test(test_arena_malloc_align_32),
        cmocka_unit_test(test_arena_malloc_multiple_small),
        cmocka_unit_test(test_arena_malloc_fill_block_exactly),
        cmocka_unit_test(test_arena_malloc_three_blocks),
        cmocka_unit_test(test_arena_malloc_no_overlap),
        cmocka_unit_test(test_arena_malloc_size_0_with_existing_block),

        cmocka_unit_test(test_arena_calloc),
        cmocka_unit_test(test_arena_calloc_overflow),
        cmocka_unit_test(test_arena_calloc_count_zero),
        cmocka_unit_test(test_arena_calloc_size_zero),
        cmocka_unit_test(test_arena_calloc_single),
        cmocka_unit_test(test_arena_calloc_oversized),

        cmocka_unit_test(test_arena_reset),
        cmocka_unit_test(test_arena_reset_empty),
        cmocka_unit_test(test_arena_reset_multiple_blocks),
        cmocka_unit_test(test_arena_reset_twice),
        cmocka_unit_test(test_arena_reset_then_oversized),

        cmocka_unit_test(test_arena_strndup),
        cmocka_unit_test(test_arena_strndup_n_zero),
        cmocka_unit_test(test_arena_strndup_n_equals_len),
        cmocka_unit_test(test_arena_strndup_n_greater_than_len),
        cmocka_unit_test(test_arena_strndup_empty_src),
        cmocka_unit_test(test_arena_strdup),
        cmocka_unit_test(test_arena_strdup_empty),
        cmocka_unit_test(test_arena_strdup_long),

        cmocka_unit_test(test_arena_release_empty),
        cmocka_unit_test(test_arena_release_multiple_blocks),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
