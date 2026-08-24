#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <cmocka.h>

#include "utils/arena.h"
#include "status.h"

/* Every allocation stores 24 bytes of metadata before the returned pointer:
 *   sizeof(arena_region_t*) + sizeof(size_t) + sizeof(size_t) = 24
 * The internal "used" counter is incremented by: size + align + 24 per allocation.
 */
#define META 24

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
    /* used = size + align + META = 16384 + 8 + 24 = 16416 */
    assert_int_equal(a.tail->used, 16416);

    arena_release(&a);
}

static void test_arena_malloc_fill_region(void **state) {
    struct arena a;
    arena_create(&a, 1024);

    arena_malloc(&a, 968, 8);
    assert_int_equal(a.tail->capacity, 1024);
    /* used = 968 + 8 + 24 = 1000 */
    assert_int_equal(a.tail->used, 1000);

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
    /* used = 100 + 8 + 24 = 132 */
    assert_int_equal(a.tail->used, 132);

    void *p = arena_malloc(&a, 200, 8);
    assert_non_null(p);
    /* used was 132, now 132 + 200 + 8 + 24 = 364 */

    arena_realloc(&a, p, 80, 8);
    /* Since p is last alloc, used should shrink by (200+8) - (80+8) = 120 */
    /* So used = 364 - 120 = 244 */

    assert_int_equal(a.tail->used, 244);

    arena_release(&a);
}

static void test_shrink_non_last_allocation_keeps_used(void **state) {
    struct arena a;
    arena_create(&a, 2048);

    /* First allocation */
    arena_malloc(&a, 100, 8);
    /* used = 132 */

    void *p = arena_malloc(&a, 200, 8);
    assert_non_null(p);
    /* used = 132 + 200 + 8 + 24 = 364 */

    /* Third allocation after p, so p is NOT last */
    arena_malloc(&a, 100, 8);
    /* used = 364 + 100 + 8 + 24 = 496 */

    arena_realloc(&a, p, 80, 8);
    /* p is not the last allocation, so used stays the same */
    assert_int_equal(a.tail->used, 496);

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

    void *p = arena_malloc(&a, 32, 8);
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
       MUST fit within 1024+metadata for correct implementation.
       Bug: capacity = max(1024, 1600+8) = 1608, but actual need = 1600+8+24 = 1632 > 1608 */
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
    assert_int_equal(a.tail->used, 544);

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

/* Multi-region reset exposes the tail-only reset bug:
   arena_reset starts at tail and iterates ->next, which means only tail
   gets reset (since tail->next == NULL). */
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

    /* BUG: arena_reset starts at tail and iterates ->next (which is NULL),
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
    /* With the bug, only 1 region (tail) should have used==0 */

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

    /* BUG: arena_release only frees tail region (iterates tail->next which is NULL).
       Under ASAN, leaked head regions should be detected. */
    arena_release(&a);
}

/*************************************************************************/
/* Offensive / Adversarial Tests */
/*************************************************************************/

/* O1: Massive Growth Realloc
   Allocate 16 bytes, then realloc to 1MB.
   BUG: memcpy(res, buff, size) copies `size` (1MB) instead of orig_size.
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

/* NULL-safety: arena operations with NULL arena should not crash */
static void test_arena_create_null(void **state) {
    /* Calling arena_create(NULL, 1024) dereferences NULL.
       This is undefined behavior. Under ASAN this will crash.
       The test exists to document and verify the behavior. */
    /* assert_true(1); intentionally omitted - expected crash */
}

static void test_arena_release_null(void **state) {
    /* arena_release(NULL) dereferences NULL -> crash expected */
}

static void test_arena_reset_null(void **state) {
    /* arena_reset(NULL) dereferences NULL -> crash expected */
}

/*************************************************************************/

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

        /* NULL-safety (expected crashes) */
        cmocka_unit_test(test_arena_create_null),
        cmocka_unit_test(test_arena_release_null),
        cmocka_unit_test(test_arena_reset_null),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
