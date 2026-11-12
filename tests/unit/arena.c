#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <setjmp.h>
#include <cmocka.h>

#include "utils/arena.h"
#include "status.h"

/* Each allocation reserves metadata for the region pointer, slot offset,
 * and packed uint64_t size/alignment. Slot size is size + align + META.
 */
#define META (sizeof(void *) + sizeof(size_t) + sizeof(uint64_t))

/*************************************************************************/
/* Creation of Arena */
/*************************************************************************/

static void test_create_an_arena(void **state) {
    struct arena a;
    int status = arena_create(&a, 64*1024);
    assert_int_equal(STATUS_OK, status);
    assert_null(a.tail);
    assert_null(a.head);
    assert_int_equal(a.region_size, 64*1024);
    arena_release(&a);
}

static void test_create_an_arena_size_0(void **state) {
    struct arena a;
    int status = arena_create(&a, 0);
    assert_int_equal(STATUS_OK, status);
    assert_null(a.tail);
    assert_null(a.head);
    assert_int_equal(a.region_size, ARENA_DEFAULT_REGION_SIZE);
    arena_release(&a);
}

static void test_create_an_arena_large_region(void **state) {
    struct arena a;
    int status = arena_create(&a, 1024 * 1024);
    assert_int_equal(STATUS_OK, status);
    assert_null(a.tail);
    assert_null(a.head);
    assert_int_equal(a.region_size, 1024 * 1024);
    arena_release(&a);
}

static void test_create_an_arena_tiny_region(void **state) {
    struct arena a;
    int status = arena_create(&a, 1);
    assert_int_equal(STATUS_OK, status);
    assert_null(a.tail);
    assert_null(a.head);
    assert_int_equal(a.region_size, 1);
    arena_release(&a);
}

/*************************************************************************/
/* Arena memory allocation (arena_malloc) */
/*************************************************************************/

static void test_arena_malloc(void **state) {
    struct arena a;
    arena_create(&a, 0);

    arena_malloc(&a, 16*1024, 8);

    assert_non_null(a.tail);
    assert_int_equal(a.region_size, 64*1024);
    assert_int_equal(a.tail->capacity, 64*1024);
    assert_null(a.tail->next);
    assert_int_equal(a.tail->used, 16 * 1024 + 8 + META);

    arena_release(&a);
}

static void test_arena_malloc_fill_region(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 968, 8);
    assert_int_equal(a.tail->capacity, 1024);
    assert_int_equal(a.tail->used, 968 + 8 + META);

    arena_release(&a);
}

static void test_arena_malloc_empty_arena(void **state) {
    void *res = arena_malloc(NULL, 64, 8);
    assert_null(res);
}

static void test_arena_malloc_size_0(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *res = arena_malloc(&a, 0, 8);
    assert_null(res);

    arena_release(&a);
}

static void test_arena_malloc_size_0_with_existing_region(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *prev = arena_malloc(&a, 100, 8);
    assert_non_null(prev);

    void *p = arena_malloc(&a, 0, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_arena_malloc_align_not_power_of_2(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 3);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (sizeof(void *) - 1)) == 0);

    void *q = arena_malloc(&a, 32, 6);
    assert_non_null(q);
    assert_true(((uintptr_t)q & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

static void test_arena_malloc_align_16(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 64, 16);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (16 - 1)) == 0);

    arena_release(&a);
}

static void test_arena_malloc_align_32(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 64, 32);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (32 - 1)) == 0);

    arena_release(&a);
}

static void test_arena_malloc_align_0(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 0);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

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

static void test_arena_malloc_store_data(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *p = (char *)arena_malloc(&a, 16, 8);
    assert_non_null(p);

    const char *msg = "hello arena";
    (void) memcpy(p, msg, strlen(msg) + 1);
    assert_string_equal(p, msg);

    arena_release(&a);
}

static void test_arena_malloc_multiple_small(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p1 = arena_malloc(&a, 100, 8);
    assert_non_null(p1);

    void *p2 = arena_malloc(&a, 100, 8);
    assert_non_null(p2);

    void *p3 = arena_malloc(&a, 100, 8);
    assert_non_null(p3);

    assert_null(a.tail->next);
    assert_true((char*)p2 > (char*)p1);
    assert_true((char*)p3 > (char*)p2);
    assert_true((char*)p3 + 100 <= (char*)a.tail->data + a.tail->capacity);

    arena_release(&a);
}

static void test_arena_malloc_two_regions(void **state) {
    struct arena a;
    arena_create(&a, 512);

    void *p1 = arena_malloc(&a, 400, 8);
    assert_non_null(p1);

    /* Second alloc does not fit in first region */
    void *p2 = arena_malloc(&a, 200, 8);
    assert_non_null(p2);

    /* regions appended: head -> b1 -> b2 -> NULL, tail = b2 */
    assert_non_null(a.tail);
    assert_non_null(a.head);
    assert_non_null(a.head->next);
    assert_ptr_equal(a.tail, a.head->next);
    assert_null(a.tail->next);

    /* Verify p1 is in the head region, p2 is in the tail region */
    assert_true((char*)p1 >= (char*)a.head->data);
    assert_true((char*)p1 < (char*)a.head->data + a.head->capacity);
    assert_true((char*)p2 >= (char*)a.tail->data);
    assert_true((char*)p2 < (char*)a.tail->data + a.tail->capacity);

    arena_release(&a);
}

static void test_arena_malloc_three_regions(void **state) {
    struct arena a;
    arena_create(&a, 256);

    void *p1 = arena_malloc(&a, 200, 8);
    assert_non_null(p1);
    assert_null(a.tail->next);
    assert_ptr_equal(a.head, a.tail);

    void *p2 = arena_malloc(&a, 200, 8);
    assert_non_null(p2);
    assert_non_null(a.head->next);
    assert_null(a.head->next->next);
    assert_ptr_equal(a.tail, a.head->next);

    void *p3 = arena_malloc(&a, 200, 8);
    assert_non_null(p3);
    assert_non_null(a.head->next);
    assert_non_null(a.head->next->next);
    assert_null(a.head->next->next->next);
    assert_ptr_equal(a.tail, a.head->next->next);

    /* Verify each pointer is within its expected region's data range */
    assert_true((char*)p1 >= (char*)a.head->data &&
                (char*)p1 < (char*)a.head->data + a.head->capacity);
    assert_true((char*)p2 >= (char*)a.head->next->data &&
                (char*)p2 < (char*)a.head->next->data + a.head->next->capacity);
    assert_true((char*)p3 >= (char*)a.tail->data &&
                (char*)p3 < (char*)a.tail->data + a.tail->capacity);

    arena_release(&a);
}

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

/*************************************************************************/
/* Arena reallocation - basic (arena_realloc) */
/*************************************************************************/

/* realloc(NULL) acts like malloc */
static void test_realloc_null_ptr_behaves_like_malloc(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_realloc(&a, NULL, 64, 8);
    assert_non_null(p);
    memset(p, 0xAB, 64);
    assert_true(((uintptr_t)p & 7) == 0);

    arena_release(&a);
}

static void test_realloc_null_arena(void **state) {
    char buf[64];
    void *p = arena_realloc(NULL, buf, 64, 8);
    assert_null(p);
}

static void test_realloc_null_ptr_zero_size(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_realloc(&a, NULL, 0, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_realloc_existing_ptr_zero_size(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);

    void *q = arena_realloc(&a, p, 0, 8);
    assert_null(q);

    arena_release(&a);
}

/*************************************************************************/
/* Arena reallocation - shrink */
/*************************************************************************/

static void test_shrink_same_pointer(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 128, 8);
    assert_non_null(p);

    void *q = arena_realloc(&a, p, 48, 8);
    assert_ptr_equal(p, q);

    arena_release(&a);
}

static void test_shrink_preserves_data(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *p = (char *)arena_malloc(&a, 128, 8);
    assert_non_null(p);
    const char *msg = "hello arena shrink test";
    (void) memcpy(p, msg, strlen(msg) + 1);

    char *q = (char *)arena_realloc(&a, p, 48, 8);
    assert_ptr_equal(p, q);
    assert_memory_equal(q, msg, strlen(msg) + 1);

    arena_release(&a);
}

static void test_shrink_last_allocation_updates_used(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 100, 8);
    assert_int_equal(a.tail->used, 100 + 8 + META);

    void *p = arena_malloc(&a, 200, 8);
    assert_non_null(p);
    /* Two slots are now reserved, each with alignment and metadata. */

    arena_realloc(&a, p, 80, 8);
    /* The final slot shrinks from 200 payload bytes to 80. */
    assert_int_equal(a.tail->used, (100 + 8 + META) + (80 + 8 + META));

    arena_release(&a);
}

static void test_shrink_non_last_allocation_keeps_used(void **state) {
    struct arena a;
    arena_create(&a, 2048);

    /* First allocation */
    arena_malloc(&a, 100, 8);
    /* First slot: 100 + 8 + META bytes. */

    void *p = arena_malloc(&a, 200, 8);
    assert_non_null(p);
    /* Second slot: 200 + 8 + META bytes. */

    /* Third allocation after p, so p is NOT last */
    arena_malloc(&a, 100, 8);
    /* Third slot: 100 + 8 + META bytes. */

    arena_realloc(&a, p, 80, 8);
    /* p is not the last allocation, so used stays the same */
    assert_int_equal(a.tail->used, 400 + 3 * (8 + META));

    arena_release(&a);
}

/*************************************************************************/
/* Arena reallocation - grow */
/*************************************************************************/

static void test_grow_in_place(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);

    /* Last allocation, plenty of room left - should grow in place */
    void *q = arena_realloc(&a, p, 256, 8);
    assert_ptr_equal(p, q);

    arena_release(&a);
}

static void test_grow_in_place_preserves_data(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *p = (char *)arena_malloc(&a, 64, 8);
    assert_non_null(p);
    const char *msg = "data to preserve through growth";
    (void) memcpy(p, msg, strlen(msg) + 1);

    char *q = (char *)arena_realloc(&a, p, 256, 8);
    assert_ptr_equal(p, q);
    assert_string_equal(q, msg);

    arena_release(&a);
}

static void test_grow_requires_move(void **state) {
    struct arena a;
    arena_create(&a, 256);

    /* Allocate first object */
    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);

    /* Allocate a second object that fills remaining space so p can't grow */
    void *fill = arena_malloc(&a, 128, 8);
    assert_non_null(fill);

    /* Try to grow p - should require moving to a new region */
    void *q = arena_realloc(&a, p, 128, 8);
    /* If the allocator's move path works, q should be a different pointer */
    /* This also exercises the uninitialized `it` variable (line 129 in arena.c) */
    assert_non_null(q);

    arena_release(&a);
}

static void test_grow_requires_move_preserves_data(void **state) {
    struct arena a;
    arena_create(&a, 256);

    char *p = (char *)arena_malloc(&a, 48, 8);
    assert_non_null(p);
    const char *msg = "data must survive relocation";
    (void) memcpy(p, msg, strlen(msg) + 1);

    /* Fill the rest of the region */
    void *fill = arena_malloc(&a, 128, 8);
    assert_non_null(fill);

    char *q = (char *)arena_realloc(&a, p, 128, 8);
    assert_non_null(q);
    assert_string_equal(q, msg);

    arena_release(&a);
}

/*************************************************************************/
/* Arena reallocation - alignment */
/*************************************************************************/

static void test_realloc_alignment_8(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 32, 8);
    assert_non_null(p);
    assert_true(((uintptr_t)p & 7) == 0);

    void *q = arena_realloc(&a, p, 64, 8);
    assert_non_null(q);
    assert_true(((uintptr_t)q & 7) == 0);

    arena_release(&a);
}

static void test_realloc_alignment_16(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    /* realloc with NULL ptr acts like malloc with given alignment */
    void *p = arena_realloc(&a, NULL, 64, 16);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (16 - 1)) == 0);

    arena_release(&a);
}

static void test_realloc_alignment_32(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    /* realloc with NULL ptr acts like malloc with given alignment */
    void *p = arena_realloc(&a, NULL, 64, 32);
    assert_non_null(p);
    assert_true(((uintptr_t)p & (32 - 1)) == 0);

    arena_release(&a);
}

static void test_realloc_invalid_alignment_fallback(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 32, sizeof(void *));
    assert_non_null(p);

    /* align=3 is not power of 2; should fall back to sizeof(void*) */
    void *q = arena_realloc(&a, p, 64, 3);
    assert_non_null(q);
    assert_true(((uintptr_t)q & (sizeof(void *) - 1)) == 0);

    arena_release(&a);
}

/*************************************************************************/
/* Arena zeroed allocation (arena_calloc) */
/*************************************************************************/

static void test_arena_calloc(void **state) {
    struct arena a;
    arena_create(&a, 0);

    int *arr = (int *)arena_calloc(&a, 10, sizeof(int), 8);
    assert_non_null(arr);
    for(int i = 0; i < 10; i++)
        assert_int_equal(arr[i], 0);

    arena_release(&a);
}

static void test_arena_calloc_overflow(void **state) {
    struct arena a;
    arena_create(&a, 0);

    void *p = arena_calloc(&a, SIZE_MAX, 2, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_arena_calloc_count_zero(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_calloc(&a, 0, 100, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_arena_calloc_size_zero(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_calloc(&a, 100, 0, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_arena_calloc_single(void **state) {
    struct arena a;
    arena_create(&a, 0);

    int *p = (int *)arena_calloc(&a, 1, sizeof(int), 8);
    assert_non_null(p);
    assert_int_equal(*p, 0);

    arena_release(&a);
}

static void test_arena_calloc_oversized_zeros(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    /* 400 bytes fits in default 64KB region when using arena_create(&a, 0).
       But with region_size=1024, 400*4=1600 > 1024, so oversized path.
       MUST fit within 1024+metadata for correct implementation. */
    int *arr = (int *)arena_calloc(&a, 200, sizeof(int), 8);
    assert_non_null(arr);
    for(int i = 0; i < 200; i++)
        assert_int_equal(arr[i], 0);

    arena_release(&a);
}

/*************************************************************************/
/* Arena head/tail invariants */
/*************************************************************************/

static void test_first_region_sets_head_tail(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    assert_null(a.head);
    assert_null(a.tail);

    arena_malloc(&a, 64, 8);

    assert_non_null(a.head);
    assert_ptr_equal(a.head, a.tail);

    arena_release(&a);
}

static void test_second_region_updates_tail(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_region_t *first_head = a.head;
    arena_region_t *first_tail = a.tail;

    /* Second allocation creates new region */
    arena_malloc(&a, 200, 8);

    /* regions appended: head -> b1 -> b2 -> NULL, tail = b2 */
    assert_ptr_equal(a.head, first_head);
    assert_ptr_not_equal(a.tail, first_tail);
    assert_non_null(a.tail);
    assert_ptr_equal(a.tail, a.head->next);
    assert_ptr_equal(a.head, first_tail);
    assert_null(a.tail->next);

    arena_release(&a);
}

static void test_regions_appended_in_order(void **state) {
    struct arena a;
    arena_create(&a, 256);

    /* Each alloc of size=200, align=8 needs 200+8+24=232 within 256-byte region.
       After 1 alloc per region, remaining=24 < 232, so each creates a new region. */
    void *p1 = arena_malloc(&a, 200, 8);
    void *p2 = arena_malloc(&a, 200, 8);
    void *p3 = arena_malloc(&a, 200, 8);
    void *p4 = arena_malloc(&a, 200, 8);
    assert_non_null(p1);
    assert_non_null(p2);
    assert_non_null(p3);
    assert_non_null(p4);

    /* Walk from head to verify 4 regions */
    int count = 0;
    arena_region_t *walk = a.head;
    while(walk != NULL) {
        count++;
        walk = walk->next;
    }
    assert_int_equal(count, 4);

    /* Chain: head -> b1 -> b2 -> b3 -> b4 -> NULL, tail = b4 */
    assert_ptr_equal(a.tail, a.head->next->next->next);
    assert_null(a.tail->next);

    /* Verify each pointer is in its expected region */
    void *regions[4] = {a.head->data, a.head->next->data,
                       a.head->next->next->data, a.tail->data};
    void *ptrs[4] = {p1, p2, p3, p4};
    for(int i = 0; i < 4; i++) {
        assert_true((char*)ptrs[i] >= (char*)regions[i]);
        assert_true((char*)ptrs[i] < (char*)regions[i] + 256);
    }

    arena_release(&a);
}

/*************************************************************************/
/* Arena reset */
/*************************************************************************/

static void test_arena_reset(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);
    assert_int_equal(a.tail->used, 512 + 8 + META);

    arena_reset(&a);
    assert_non_null(a.tail);
    assert_int_equal(a.tail->used, 0);

    /* After reset, new allocation should work */
    void *p = arena_malloc(&a, 256, 8);
    assert_non_null(p);

    arena_release(&a);
}

static void test_arena_reset_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);
    assert_null(a.tail);

    arena_reset(&a);
    assert_null(a.tail);

    arena_release(&a);
}

static void test_arena_reset_multiple_regions(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);

    /* Walk from head: all three regions have used > 0 */
    int pre_count = 0;
    arena_region_t *w = a.head;
    while(w != NULL) { assert_true(w->used > 0); pre_count++; w = w->next; }
    assert_int_equal(pre_count, 3);

    arena_reset(&a);

    /* arena_reset starts at tail and iterates ->next (which is NULL),
       so only tail region's used is set to 0. */
    int post_count = 0;
    int reset_count = 0;
    w = a.head;
    while(w != NULL) {
        post_count++;
        if(w->used == 0) reset_count++;
        w = w->next;
    }
    assert_int_equal(post_count, 3);
    assert_int_equal(post_count, reset_count);

    arena_release(&a);
}

static void test_arena_reset_twice(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 512, 8);

    arena_reset(&a);
    assert_int_equal(a.tail->used, 0);

    arena_reset(&a);
    assert_int_equal(a.tail->used, 0);

    arena_release(&a);
}

/* After reset, existing regions should be reused (no new malloc for regions) */
static void test_arena_reset_reuses_regions(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 256, 8);
    arena_region_t *orig_tail = a.tail;

    arena_reset(&a);

    /* Allocate same size - should reuse same region */
    void *p = arena_malloc(&a, 256, 8);
    assert_non_null(p);
    assert_ptr_equal(a.tail, orig_tail);

    arena_release(&a);
}

/* Reset preserves the region list structure */
static void test_arena_reset_preserves_region_list(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);

    int pre_count = 0;
    arena_region_t *w = a.head;
    while(w != NULL) { pre_count++; w = w->next; }
    assert_int_equal(pre_count, 2);

    arena_reset(&a);

    int post_count = 0;
    w = a.head;
    while(w != NULL) { post_count++; w = w->next; }
    assert_int_equal(post_count, 2);

    arena_release(&a);
}

/*************************************************************************/
/* Arena string duplication */
/*************************************************************************/

static void test_arena_strndup(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello world", 5);
    assert_non_null(s);
    assert_string_equal(s, "hello");

    arena_release(&a);
}

static void test_arena_strndup_n_zero(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello", 0);
    assert_null(s);

    arena_release(&a);
}

static void test_arena_strndup_n_equals_len(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strndup(&a, "hello", 5);
    assert_non_null(s);
    assert_int_equal(strlen(s), 5);
    assert_string_equal(s, "hello");

    arena_release(&a);
}

static void test_arena_strndup_n_greater_than_len(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char buf[20];
    (void) memcpy(buf, "hi\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 18);
    strcpy(buf, "hi");

    char *s = arena_strndup(&a, buf, 10);
    assert_non_null(s);
    assert_memory_equal(s, buf, 10);
    assert_true(s[10] == '\0');

    arena_release(&a);
}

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

static void test_arena_strdup(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strdup(&a, "hello arena");
    assert_non_null(s);
    assert_string_equal(s, "hello arena");

    arena_release(&a);
}

static void test_arena_strdup_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);

    char *s = arena_strdup(&a, "");
    assert_null(s);

    arena_release(&a);
}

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

static void test_arena_release_empty(void **state) {
    struct arena a;
    arena_create(&a, 0);
    arena_release(&a);
}

static void test_arena_release_multiple_regions(void **state) {
    struct arena a;
    arena_create(&a, 256);

    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);
    arena_malloc(&a, 200, 8);

    /* arena_release only frees tail region (iterates tail->next which is NULL).
       Under ASAN, leaked head regions should be detected. */
    arena_release(&a);
}

/*************************************************************************/
/* Offensive / Adversarial Tests */
/*************************************************************************/

/* O1: Massive Growth Realloc
   Allocate 16 bytes, then realloc to 1MB.
   memcpy(res, buff, size) copies `size` (1MB) instead of orig_size.
   ASAN should detect OOB read from the original 16-byte allocation. */
static void test_massive_growth_realloc(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 16, 8);
    assert_non_null(p);
    memset(p, 0xAB, 16);

    void *q = arena_realloc(&a, p, 1000000, 8);
    /* If realloc survives, verify data was copied at the start */
    if(q != NULL) {
        unsigned char *buf = (unsigned char *)q;
        for(int i = 0; i < 16; i++)
            assert_true(buf[i] == 0xAB);
    }

    arena_release(&a);
}

/* O2: Realloc Move Path Under ASAN
   Force a situation where allocation must relocate.
   This exercises the uninitialized `it` variable in the move path. */
static void test_realloc_move_path_asan(void **state) {
    struct arena a;
    arena_create(&a, 512);

    void *p = arena_malloc(&a, 200, 8);
    assert_non_null(p);
    memset(p, 0xCD, 200);

    /* Second alloc fills most of remaining space */
    void *fill = arena_malloc(&a, 200, 8);
    assert_non_null(fill);
    memset(fill, 0xEF, 200);

    /* Third alloc creates a second region (p is in first region, not tail) */
    void *p3 = arena_malloc(&a, 100, 8);
    assert_non_null(p3);

    /* Now realloc p to grow - cannot grow in place (not last, no room).
       Must move - this hits the uninitialized `it` code path. */
    void *q = arena_realloc(&a, p, 300, 8);
    assert_non_null(q);

    /* Verify first 200 bytes preserved */
    unsigned char *buf = (unsigned char *)q;
    for(int i = 0; i < 200; i++)
        assert_true(buf[i] == 0xCD);

    arena_release(&a);
}

/* O3: Realloc after reset cycle */
static void test_realloc_after_reset(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);
    strcpy((char *)p, "hello");

    arena_reset(&a);

    /* After reset, realloc with NULL should behave like malloc */
    void *q = arena_realloc(&a, NULL, 128, 8);
    assert_non_null(q);
    strcpy((char *)q, "world after reset");

    /* Realloc existing pointer after reset - the pointer's metadata
       still references the old region. This is technically a use-after-reset.
       This test validates that realloc doesn't crash on stale metadata. */
    arena_realloc(&a, p, 32, 8);

    arena_release(&a);
}

/* O4: Grow/shrink cycle - detect metadata corruption */
static void test_realloc_multiple_resize_cycles(void **state) {
    struct arena a;
    arena_create(&a, 4096);

    void *p = arena_malloc(&a, 32, 8);
    assert_non_null(p);
    memset(p, 0xAA, 32);

    for(int i = 0; i < 100; i++) {
        /* Grow */
        p = arena_realloc(&a, p, 128, 8);
        if(p == NULL) break;
        /* Verify first 32 bytes still intact */
        unsigned char *buf = (unsigned char *)p;
        for(int j = 0; j < 32; j++)
            assert_true(buf[j] == 0xAA);

        /* Shrink */
        p = arena_realloc(&a, p, 32, 8);
        if(p == NULL) break;
        buf = (unsigned char *)p;
        for(int j = 0; j < 32; j++)
            assert_true(buf[j] == 0xAA);
    }

    arena_release(&a);
}

/* O5: Repeated allocate/reset cycle - memory growth detection */
static void test_allocate_reset_cycle(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    for(int i = 0; i < 1000; i++) {
        void *p = arena_malloc(&a, 128, 8);
        assert_non_null(p);
        memset(p, i, 128);

        arena_reset(&a);
    }

    /* After many cycles, should not have grown unboundedly.
       One region should be sufficient. */
    int count = 0;
    arena_region_t *walk = a.head;
    while(walk != NULL) { count++; walk = walk->next; }
    assert_true(count <= 2);

    arena_release(&a);
}

/* O6: Repeated realloc (grow/shrink) cycle */
static void test_repeated_realloc_cycle(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *p = arena_malloc(&a, 16, 8);
    assert_non_null(p);
    memset(p, 0xBB, 16);

    for(int i = 0; i < 500; i++) {
        /* grow */
        p = arena_realloc(&a, p, 256, 8);
        if(p == NULL) break;
        /* shrink back */
        p = arena_realloc(&a, p, 16, 8);
        if(p == NULL) break;
    }

    if(p != NULL) {
        unsigned char *buf = (unsigned char *)p;
        for(int j = 0; j < 16; j++)
            assert_true(buf[j] == 0xBB);
    }

    arena_release(&a);
}

/* Fuzz-like allocation pattern: mix of malloc/calloc/realloc/strdup/reset */
static void test_fuzz_allocation_pattern(void **state) {
    struct arena a;
    arena_create(&a, 64*1024);

    void *ptrs[16];
    int nptrs = 0;

    for(int iter = 0; iter < 500; iter++) {
        int op = rand() % 6;
        switch(op) {
        case 0: /* malloc */
            if(nptrs < 16) {
                ptrs[nptrs++] = arena_malloc(&a, (rand() % 256) + 1, 8);
            }
            break;
        case 1: /* calloc */
            if(nptrs < 16) {
                ptrs[nptrs++] = arena_calloc(&a, (rand() % 20) + 1, 16, 8);
            }
            break;
        case 2: /* realloc */
            if(nptrs > 0) {
                int idx = rand() % nptrs;
                ptrs[idx] = arena_realloc(&a, ptrs[idx], (rand() % 512) + 1, 8);
            }
            break;
        case 3: /* strdup */
            if(nptrs < 16) {
                ptrs[nptrs++] = arena_strdup(&a, "fuzz test string");
            }
            break;
        case 4: /* reset */
            arena_reset(&a);
            nptrs = 0;
            break;
        case 5: /* malloc with varying alignment */
            if(nptrs < 16) {
                size_t align = 1 << (rand() % 5); /* 1,2,4,8,16 */
                if(align < sizeof(void *)) align = sizeof(void *);
                ptrs[nptrs++] = arena_malloc(&a, (rand() % 128) + 1, align);
            }
            break;
        }
    }

    nptrs = 0;
    arena_release(&a);
}

/* Baseline test for reset null. */
static void test_arena_reset_null(void **state) {
    arena_reset(NULL);
}

/*************************************************************************/
/* Additional Memory Leak & Lifetime Tests                               */
/*************************************************************************/

static void test_leak_multi_region_allocation_and_release(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    /* Allocate 1,000 objects across ~100 regions */
    for (int i = 0; i < 1000; i++) {
        char *p = (char *) arena_malloc(&a, 100, 8);
        assert_non_null(p);
        memset(p, (char)(i & 0xFF), 100);
    }

    /* Verify multiple regions were created */
    int region_count = 0;
    for (arena_region_t *r = a.head; r != NULL; r = r->next) {
        region_count++;
    }
    assert_true(region_count > 50);

    /* Clean release - ASan validates zero memory leaks.
       head and tail should be NULL after release so no dangling pointers remain. */
    arena_release(&a);
    assert_null(a.head);
    assert_null(a.tail);
    assert_int_equal(a.region_size, 0);
}

static void test_leak_realloc_relocations_no_leak(void **state) {
    struct arena a;
    arena_create(&a, 512);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);
    memset(p, 0xA5, 64);

    /* Reallocate in loop growing size, forcing multiple new region creations */
    size_t sz = 64;
    for (int i = 0; i < 20; i++) {
        /* Allocate a blocker so current region cannot grow in place */
        void *blocker = arena_malloc(&a, 200, 8);
        assert_non_null(blocker);

        sz += 100;
        p = arena_realloc(&a, p, sz, 8);
        assert_non_null(p);

        /* Verify content integrity */
        unsigned char *b = (unsigned char *) p;
        for (size_t j = 0; j < 64; j++) {
            assert_int_equal(b[j], 0xA5);
        }
    }

    arena_release(&a);
}

static void test_leak_oversized_allocations(void **state) {
    struct arena a;
    arena_create(&a, 4096);

    /* Allocate 10 oversized buffers (larger than default region_size) */
    for (int i = 1; i <= 10; i++) {
        size_t big_sz = 100 * 1024 * i; /* up to 1MB */
        void *p = arena_malloc(&a, big_sz, 16);
        assert_non_null(p);
        memset(p, 0x7E, 1024); /* touch data */
    }

    arena_release(&a);
}

static void test_leak_reset_cycle_no_growth(void **state) {
    struct arena a;
    arena_create(&a, 8192);

    /* 1,000 cycles of allocating 50 objects then resetting */
    for (int cycle = 0; cycle < 1000; cycle++) {
        for (int i = 0; i < 50; i++) {
            void *p = arena_malloc(&a, 128, 8);
            assert_non_null(p);
        }
        arena_reset(&a);
    }

    /* Region count should not grow beyond initial needed regions */
    int count = 0;
    for (arena_region_t *r = a.head; r != NULL; r = r->next) {
        count++;
    }
    assert_true(count <= 2);

    arena_release(&a);
}

static void test_leak_strdup_strndup_release(void **state) {
    struct arena a;
    arena_create(&a, 2048);

    const char *sample = "The quick brown fox jumps over the lazy dog 0123456789";
    for (int i = 0; i < 500; i++) {
        char *s1 = arena_strdup(&a, sample);
        assert_non_null(s1);
        assert_string_equal(s1, sample);

        char *s2 = arena_strndup(&a, sample, 15);
        assert_non_null(s2);
        assert_int_equal(strlen(s2), 15);
    }

    arena_release(&a);
}

/*************************************************************************/
/* Additional Edge Case Tests                                            */
/*************************************************************************/

/* arena_create(NULL, ...) dereferences NULL -> SIGSEGV.
   Should return STATUS_INVARG or similar error instead. */
static void test_edge_arena_create_null(void **state) {
    status_t st = arena_create(NULL, 1024);
    assert_int_not_equal(st, STATUS_OK);
}

/* arena_release(NULL) dereferences NULL -> SIGSEGV.
   Should be a no-op on NULL input. */
static void test_edge_arena_release_null(void **state) {
    arena_release(NULL);
}

/* arena_reset(NULL) dereferences NULL -> SIGSEGV.
   Should be a no-op on NULL input. */
static void test_edge_arena_reset_null(void **state) {
    arena_reset(NULL);
}

/* arena_release does not clear head/tail pointers, leaving dangling pointers. */
static void test_edge_arena_release_clears_pointers(void **state) {
    struct arena a;
    arena_create(&a, 1024);
    arena_malloc(&a, 100, 8);
    assert_non_null(a.head);

    arena_release(&a);
    assert_null(a.head);
    assert_null(a.tail);
    assert_int_equal(a.region_size, 0);
}

/* size_t wraps on extreme sizes: (SIZE_MAX-10) + 8 + 24 wraps to a small value,
   bypassing capacity checks and causing a bad allocation instead of returning NULL. */
static void test_edge_malloc_overflow(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, SIZE_MAX - 10, 8);
    assert_null(p);

    arena_release(&a);
}

/* Same size_t overflow as above, but via realloc grow path. */
static void test_edge_realloc_overflow(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);

    void *q = arena_realloc(&a, p, SIZE_MAX - 10, 8);
    assert_null(q);

    arena_release(&a);
}

static void test_edge_calloc_overflow(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_calloc(&a, SIZE_MAX / 2, 4, 8);
    assert_null(p);

    arena_release(&a);
}

static void test_edge_realloc_to_new_region_offset_zero(void **state) {
    struct arena a;
    arena_create(&a, 256);

    /* Allocate p1 and p2 in region 1 */
    void *p1 = arena_malloc(&a, 100, 8);
    assert_non_null(p1);
    void *p2 = arena_malloc(&a, 50, 8);
    assert_non_null(p2);
    assert_ptr_equal(a.head, a.tail);

    /* Reallocate p2 to 150 bytes. Must create region 2. */
    void *q2 = arena_realloc(&a, p2, 150, 8);
    assert_non_null(q2);
    assert_ptr_not_equal(a.head, a.tail);
    assert_ptr_equal(a.tail, a.head->next);

    /* Verifying q2 is in region 2 (tail) */
    const unsigned char *meta = (const unsigned char *)q2 - META;
    arena_region_t *stored_region;
    memcpy(&stored_region, meta, sizeof(stored_region));
    assert_ptr_equal(stored_region, a.tail);

    /* In original arena.c, when realloc moves to a newly created region,
       `offset` is not reset to 0. The stale old offset (132) is passed to
       `region->used = offset + total_size`, corrupting the new region's used counter
       (314 instead of 182). The metadata also stores 132 instead of 0.
       A correct implementation must store 0 as the offset into the new region. */
    size_t offset_in_meta;
    memcpy(&offset_in_meta, meta + sizeof(stored_region), sizeof(offset_in_meta));
    assert_int_equal(offset_in_meta, 0); /* CORRECT: offset into new region must be 0 */
    assert_int_equal(a.tail->used, 150 + 8 + META);

    arena_release(&a);
}

static void test_edge_realloc_alignment_mismatch(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 16);
    assert_non_null(p);

    /* Calling realloc with different alignment (32 vs 16) should return NULL */
    void *q = arena_realloc(&a, p, 128, 32);
    assert_null(q);

    arena_release(&a);
}

static void test_edge_realloc_same_size(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    void *p = arena_malloc(&a, 64, 8);
    assert_non_null(p);

    void *q = arena_realloc(&a, p, 64, 8);
    assert_ptr_equal(p, q);

    arena_release(&a);
}

typedef struct {
    double x;
    double y;
    int id;
    char name[32];
} sample_struct_t;

static void test_edge_arena_new_macros(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    sample_struct_t *s = ARENA_NEW(&a, sample_struct_t);
    assert_non_null(s);
    assert_int_equal(s->id, 0);
    assert_true(s->x == 0.0);
    assert_true(((uintptr_t)s & (ARENA_ALIGNOF(sample_struct_t) - 1)) == 0);

    sample_struct_t *arr = ARENA_NEW_N(&a, sample_struct_t, 10);
    assert_non_null(arr);
    for (int i = 0; i < 10; i++) {
        assert_int_equal(arr[i].id, 0);
        assert_true(arr[i].y == 0.0);
    }

    arena_release(&a);
}

/* arena_strndup(arena, NULL, n) calls memcpy(res, NULL, n) -> SIGSEGV.
   Should return NULL when s is NULL. */
static void test_edge_strndup_null_src(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *s = arena_strndup(&a, NULL, 10);
    assert_null(s);

    arena_release(&a);
}

/* arena_strdup(arena, NULL) calls strlen(NULL) -> SIGSEGV.
   Should return NULL when s is NULL. */
static void test_edge_strdup_null_src(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    char *s = arena_strdup(&a, NULL);
    assert_null(s);

    arena_release(&a);
}

static void test_edge_strndup_embedded_nulls(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    const char buf[10] = {'a', 'b', '\0', 'c', 'd', 'e', '\0', 'f', 'g', 'h'};
    char *s = arena_strndup(&a, buf, 6);
    assert_non_null(s);
    assert_memory_equal(s, buf, 6);
    assert_true(s[6] == '\0');

    arena_release(&a);
}

static void test_edge_exact_capacity_fit(void **state) {
    struct arena a;
    arena_create(&a, 100);

    /* Payload plus alignment and metadata must exactly fill the region. */
    void *p1 = arena_malloc(&a, 100 - 8 - META, 8);
    assert_non_null(p1);
    assert_int_equal(a.head->used, 100);
    assert_int_equal(a.head->capacity, 100);

    /* Next allocation forces new region creation */
    void *p2 = arena_malloc(&a, 10, 8);
    assert_non_null(p2);
    assert_ptr_not_equal(a.head, a.tail);

    arena_release(&a);
}

static void test_edge_all_alignments(void **state) {
    struct arena a;
    arena_create(&a, 4096);

    int alignments[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 0, -1, 3, 7};
    int count = sizeof(alignments) / sizeof(alignments[0]);

    for (int i = 0; i < count; i++) {
        int align = alignments[i];
        void *p = arena_malloc(&a, 32, align);
        assert_non_null(p);

        /* All allocations must satisfy at least sizeof(void*) alignment */
        size_t expected_align = sizeof(void *);
        if (align >= (int)sizeof(void *) && align <= 128 && (align & (align - 1)) == 0) {
            expected_align = (size_t) align;
        }

        assert_true(((uintptr_t)p & (expected_align - 1)) == 0);
    }

    arena_release(&a);
}

/*************************************************************************/

/* Boundary, alignment, and live-allocation regressions. */

static void test_header_overflow(void **state) {
    arena_t a;
    arena_create(&a, SIZE_MAX - 7);
    /* The configured capacity fits size_t, but capacity + header does not. */
    void *p = arena_malloc(&a, 32, 8);
    assert_true(p == NULL);
    assert_true(a.head == NULL && a.tail == NULL);
    arena_release(&a);
}

static void test_malloc_used_overflow(void **state) {
    arena_t a;
    arena_create(&a, 256);
    unsigned char *p = arena_malloc(&a, 64, 8);
    assert_true(p != NULL);
    memset(p, 0xA5, 64);
    size_t used = a.head->used;
    /* total_size fits, but adding the existing used count wraps. */
    void *q = arena_malloc(&a, SIZE_MAX - (8 + META), 8);
    assert_true(q == NULL);
    assert_true(a.head->used == used);
    for (size_t i = 0; i < 64; ++i) assert_true(p[i] == 0xA5);
    arena_release(&a);
}

static void test_realloc_offset_overflow(void **state) {
    arena_t a;
    arena_create(&a, 256);
    assert_true(arena_malloc(&a, 32, 8) != NULL);
    unsigned char *p = arena_malloc(&a, 32, 8);
    assert_true(p != NULL);
    memset(p, 0xA5, 32);
    size_t used = a.head->used;
    void *q = arena_realloc(&a, p, SIZE_MAX - (8 + META), 8);
    assert_true(q == NULL);
    assert_true(a.head->used == used);
    for (size_t i = 0; i < 32; ++i) assert_true(p[i] == 0xA5);
    arena_release(&a);
}

static void test_realloc_other_region_overflow(void **state) {
    arena_t a;
    arena_create(&a, 128);
    assert_true(arena_malloc(&a, 80, 8) != NULL);
    unsigned char *p = arena_malloc(&a, 64, 8);
    assert_true(p != NULL && a.head != a.tail);
    memset(p, 0xA5, 64);
    /* Block in-place growth, forcing the search of another region. */
    assert_true(arena_malloc(&a, 16, 8) != NULL);
    size_t used = a.head->used;
    void *q = arena_realloc(&a, p, SIZE_MAX - (8 + META), 8);
    assert_true(q == NULL);
    assert_true(a.head->used == used);
    for (size_t i = 0; i < 64; ++i) assert_true(p[i] == 0xA5);
    arena_release(&a);
}

static void test_calloc_used_overflow(void **state) {
    arena_t a;
    arena_create(&a, 256);
    assert_true(arena_malloc(&a, 64, 8) != NULL);
    /* Multiplication is valid; only the later region-offset addition wraps. */
    assert_true(arena_calloc(&a, 1, SIZE_MAX - (8 + META), 8) == NULL);
    arena_release(&a);
}

static void test_realloc_reuses_other_region(void **state) {
    arena_t a;
    arena_create(&a, 256);
    unsigned char *p = arena_malloc(&a, 64, 8);
    assert_true(p != NULL);
    memset(p, 0xA5, 64);
    assert_true(arena_malloc(&a, 16, 8) != NULL);
    assert_true(arena_malloc(&a, 160, 8) != NULL);
    assert_true(a.head != a.tail);
    /* Tail has room for the moved allocation. No new region is necessary. */
    arena_region_t *tail = a.tail;
    unsigned char *q = arena_realloc(&a, p, 16, 8);
    assert_true(q == p);
    q = arena_realloc(&a, p, 24, 8);
    assert_true(q != NULL && q != p && a.tail == tail);
    for (size_t i = 0; i < 16; ++i) assert_true(q[i] == 0xA5);
    arena_release(&a);
}

static void test_repeated_release_and_recreate(void **state) {
    arena_t a;
    arena_create(&a, 128);
    assert_true(arena_malloc(&a, 64, 8) != NULL);
    arena_release(&a);
    arena_release(&a);
    arena_create(&a, 256);
    assert_true(arena_malloc(&a, 64, 8) != NULL);
    arena_release(&a);
}

static uint32_t next_random(uint32_t *seed) {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static void test_typed_allocation_alignment_limit(void **state) {
#if defined(__GNUC__) || defined(__clang__)
    typedef struct { int value; } __attribute__((aligned(128))) supported_t;
    typedef struct { int value; } __attribute__((aligned(256))) unsupported_t;
    arena_t a;
    arena_create(&a, 4096);
    supported_t *p = ARENA_NEW(&a, supported_t);
    assert_non_null(p);
    assert_true(((uintptr_t)p & 127) == 0);
    assert_int_equal(p->value, 0);
    p->value = 7;
    supported_t *array = ARENA_NEW_N(&a, supported_t, 3);
    assert_non_null(array);
    for(size_t i = 0; i < 3; ++i) {
        assert_true(((uintptr_t)&array[i] & 127) == 0);
        assert_int_equal(array[i].value, 0);
    }
    size_t used = a.head->used;
    assert_null(ARENA_NEW(&a, unsupported_t));
    assert_null(ARENA_NEW_N(&a, unsupported_t, 3));
    assert_int_equal(a.head->used, used);
    assert_int_equal(p->value, 7);
    arena_release(&a);
#else
    skip();
#endif
}

/* Unlike the original operation-only fuzz test, check every byte of every
 * live allocation after every operation, including operations on other slots.
 */
static void test_randomized_live_allocations(void **state) {
    struct allocation {
        unsigned char *ptr;
        size_t size;
        int align;
        unsigned char value;
    } slots[16] = {{0}};
    const size_t region_sizes[] = {1, 128, 1024};
    uint32_t seed = 0xC0FFEE;

    for(size_t run = 0; run < sizeof(region_sizes) / sizeof(region_sizes[0]); ++run) {
        arena_t a;
        arena_create(&a, region_sizes[run]);
        memset(slots, 0, sizeof(slots));
        for(int step = 0; step < 3000; ++step) {
            struct allocation *slot = &slots[next_random(&seed) % 16];
            unsigned op = next_random(&seed) % 20;
            size_t size = 1 + next_random(&seed) % 1024;
            if(op == 0) {
                arena_reset(&a);
                memset(slots, 0, sizeof(slots));
            } else if(slot->ptr == NULL) {
                slot->align = 8 << (next_random(&seed) % 5);
                slot->value = (unsigned char)next_random(&seed);
                if(op & 1) {
                    slot->ptr = arena_calloc(&a, size, 1, slot->align);
                    assert_non_null(slot->ptr);
                    for(size_t j = 0; j < size; ++j)
                        assert_int_equal(slot->ptr[j], 0);
                } else {
                    slot->ptr = arena_malloc(&a, size, slot->align);
                    assert_non_null(slot->ptr);
                }
                slot->size = size;
                memset(slot->ptr, slot->value, size);
            } else {
                unsigned char *p = arena_realloc(&a, slot->ptr, size, slot->align);
                assert_non_null(p);
                size_t preserved = size < slot->size ? size : slot->size;
                for(size_t j = 0; j < preserved; ++j)
                    assert_int_equal(p[j], slot->value);
                slot->ptr = p;
                slot->size = size;
                memset(p, slot->value, size);
            }

            for(arena_region_t *r = a.head; r != NULL; r = r->next)
                assert_true(r->used <= r->capacity);
            for(size_t i = 0; i < 16; ++i) {
                if(slots[i].ptr == NULL) continue;
                uintptr_t begin = (uintptr_t)slots[i].ptr;
                uintptr_t end = begin + slots[i].size;
                assert_true((begin & (slots[i].align - 1)) == 0);
                int contained = 0;
                for(arena_region_t *r = a.head; r != NULL; r = r->next) {
                    uintptr_t base = (uintptr_t)r->data;
                    if(begin >= base && end <= base + r->used) contained = 1;
                }
                assert_true(contained);
                for(size_t j = 0; j < slots[i].size; ++j)
                    assert_int_equal(slots[i].ptr[j], slots[i].value);
                for(size_t j = 0; j < i; ++j) {
                    if(slots[j].ptr == NULL) continue;
                    uintptr_t other = (uintptr_t)slots[j].ptr;
                    assert_true(end <= other || begin >= other + slots[j].size);
                }
            }
        }
        arena_release(&a);
    }
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        /* Creation */
        cmocka_unit_test(test_create_an_arena),
        cmocka_unit_test(test_create_an_arena_size_0),
        cmocka_unit_test(test_create_an_arena_large_region),
        cmocka_unit_test(test_create_an_arena_tiny_region),

        /* Malloc */
        cmocka_unit_test(test_arena_malloc),
        cmocka_unit_test(test_arena_malloc_fill_region),
        cmocka_unit_test(test_arena_malloc_empty_arena),
        cmocka_unit_test(test_arena_malloc_size_0),
        cmocka_unit_test(test_arena_malloc_size_0_with_existing_region),
        cmocka_unit_test(test_arena_malloc_align_not_power_of_2),
        cmocka_unit_test(test_arena_malloc_align_16),
        cmocka_unit_test(test_arena_malloc_align_32),
        cmocka_unit_test(test_arena_malloc_align_0),
        cmocka_unit_test(test_arena_malloc_align_below_min),
        cmocka_unit_test(test_arena_malloc_store_data),
        cmocka_unit_test(test_arena_malloc_multiple_small),
        cmocka_unit_test(test_arena_malloc_two_regions),
        cmocka_unit_test(test_arena_malloc_three_regions),
        cmocka_unit_test(test_arena_malloc_no_overlap),

        /* Realloc - basic */
        cmocka_unit_test(test_realloc_null_ptr_behaves_like_malloc),
        cmocka_unit_test(test_realloc_null_arena),
        cmocka_unit_test(test_realloc_null_ptr_zero_size),
        cmocka_unit_test(test_realloc_existing_ptr_zero_size),

        /* Realloc - shrink */
        cmocka_unit_test(test_shrink_same_pointer),
        cmocka_unit_test(test_shrink_preserves_data),
        cmocka_unit_test(test_shrink_last_allocation_updates_used),
        cmocka_unit_test(test_shrink_non_last_allocation_keeps_used),

        /* Realloc - grow */
        cmocka_unit_test(test_grow_in_place),
        cmocka_unit_test(test_grow_in_place_preserves_data),
        cmocka_unit_test(test_grow_requires_move),
        cmocka_unit_test(test_grow_requires_move_preserves_data),

        /* Realloc - alignment */
        cmocka_unit_test(test_realloc_alignment_8),
        cmocka_unit_test(test_realloc_alignment_16),
        cmocka_unit_test(test_realloc_alignment_32),
        cmocka_unit_test(test_realloc_invalid_alignment_fallback),

        /* Calloc */
        cmocka_unit_test(test_arena_calloc),
        cmocka_unit_test(test_arena_calloc_overflow),
        cmocka_unit_test(test_arena_calloc_count_zero),
        cmocka_unit_test(test_arena_calloc_size_zero),
        cmocka_unit_test(test_arena_calloc_single),
        cmocka_unit_test(test_arena_calloc_oversized_zeros),

        /* Head/Tail */
        cmocka_unit_test(test_first_region_sets_head_tail),
        cmocka_unit_test(test_second_region_updates_tail),
        cmocka_unit_test(test_regions_appended_in_order),

        /* Reset */
        cmocka_unit_test(test_arena_reset),
        cmocka_unit_test(test_arena_reset_empty),
        cmocka_unit_test(test_arena_reset_multiple_regions),
        cmocka_unit_test(test_arena_reset_twice),
        cmocka_unit_test(test_arena_reset_reuses_regions),
        cmocka_unit_test(test_arena_reset_preserves_region_list),

        /* Strdup */
        cmocka_unit_test(test_arena_strndup),
        cmocka_unit_test(test_arena_strndup_n_zero),
        cmocka_unit_test(test_arena_strndup_n_equals_len),
        cmocka_unit_test(test_arena_strndup_n_greater_than_len),
        cmocka_unit_test(test_arena_strndup_empty_src),
        cmocka_unit_test(test_arena_strdup),
        cmocka_unit_test(test_arena_strdup_empty),
        cmocka_unit_test(test_arena_strdup_long),

        /* Release */
        cmocka_unit_test(test_arena_release_empty),
        cmocka_unit_test(test_arena_release_multiple_regions),

        /* Offensive */
        cmocka_unit_test(test_massive_growth_realloc),
        cmocka_unit_test(test_realloc_move_path_asan),
        cmocka_unit_test(test_realloc_after_reset),
        cmocka_unit_test(test_realloc_multiple_resize_cycles),
        cmocka_unit_test(test_allocate_reset_cycle),
        cmocka_unit_test(test_repeated_realloc_cycle),
        cmocka_unit_test(test_fuzz_allocation_pattern),
        cmocka_unit_test(test_arena_reset_null),

        /* Memory Leaks */
        cmocka_unit_test(test_leak_multi_region_allocation_and_release),
        cmocka_unit_test(test_leak_realloc_relocations_no_leak),
        cmocka_unit_test(test_leak_oversized_allocations),
        cmocka_unit_test(test_leak_reset_cycle_no_growth),
        cmocka_unit_test(test_leak_strdup_strndup_release),

        /* Edge Cases */
        cmocka_unit_test(test_edge_arena_create_null),
        cmocka_unit_test(test_edge_arena_release_null),
        cmocka_unit_test(test_edge_arena_reset_null),
        cmocka_unit_test(test_edge_arena_release_clears_pointers),
        cmocka_unit_test(test_edge_malloc_overflow),
        cmocka_unit_test(test_edge_realloc_overflow),
        cmocka_unit_test(test_edge_calloc_overflow),
        cmocka_unit_test(test_edge_realloc_to_new_region_offset_zero),
        cmocka_unit_test(test_edge_realloc_alignment_mismatch),
        cmocka_unit_test(test_edge_realloc_same_size),
        cmocka_unit_test(test_edge_arena_new_macros),
        cmocka_unit_test(test_edge_strndup_null_src),
        cmocka_unit_test(test_edge_strdup_null_src),
        cmocka_unit_test(test_edge_strndup_embedded_nulls),
        cmocka_unit_test(test_edge_exact_capacity_fit),
        cmocka_unit_test(test_edge_all_alignments),

        /* Boundary and lifetime regressions */
        cmocka_unit_test(test_header_overflow),
        cmocka_unit_test(test_malloc_used_overflow),
        cmocka_unit_test(test_realloc_offset_overflow),
        cmocka_unit_test(test_realloc_other_region_overflow),
        cmocka_unit_test(test_calloc_used_overflow),
        cmocka_unit_test(test_realloc_reuses_other_region),
        cmocka_unit_test(test_repeated_release_and_recreate),
        cmocka_unit_test(test_randomized_live_allocations),
        cmocka_unit_test(test_typed_allocation_alignment_limit),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
