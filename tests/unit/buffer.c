#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <cmocka.h>

#include "utils/buffer.h"
#include "status.h"


/******************************************************************************/
/* Helpers */
/******************************************************************************/

typedef struct {
    int id;
    double value;
    char name[16];
} test_struct_t;


/******************************************************************************/
/* buffer_create */
/******************************************************************************/

static void test_create_int(void **state) {
    buffer_t buff;
    int ret = buffer_create(&buff, sizeof(int));
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 0);
    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);
    assert_int_equal(buff.n, (int)sizeof(int));
    assert_non_null(buff.data);
    buffer_release(&buff);
}

static void test_create_char(void **state) {
    buffer_t buff;
    int ret = buffer_create(&buff, sizeof(char));
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 0);
    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);
    assert_int_equal(buff.n, (int)sizeof(char));
    assert_non_null(buff.data);
    buffer_release(&buff);
}

static void test_create_struct(void **state) {
    buffer_t buff;
    int ret = buffer_create(&buff, sizeof(test_struct_t));
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 0);
    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);
    assert_int_equal(buff.n, (int)sizeof(test_struct_t));
    assert_non_null(buff.data);
    buffer_release(&buff);
}

/* BUFFER_CREATE macro */
static void test_create_macro(void **state) {
    buffer_t buff;
    int ret = BUFFER_CREATE(&buff, int);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.n, (int)sizeof(int));
    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_add */
/******************************************************************************/

static void test_add_single_int(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int val = 42;
    int ret = buffer_add(&buff, &val);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 1);
    assert_int_equal(*(int *)buff.data, 42);

    buffer_release(&buff);
}

static void test_add_multiple_ints(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) {
        int ret = buffer_add(&buff, &i);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, 10);

    for (int i = 0; i < 10; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    buffer_release(&buff);
}

static void test_add_triggers_growth(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    /* Initial capacity is 64, so fill with 65 elements to force growth. */
    for (int i = 0; i < 65; i++) {
        char c = (char)('A' + (i % 26));
        int ret = buffer_add(&buff, &c);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, 65);
    /* After first growth: 64 * 2 = 128 */
    assert_int_equal(buff.capacity, 128);

    for (int i = 0; i < 65; i++) {
        char expected = (char)('A' + (i % 26));
        assert_int_equal(((char *)buff.data)[i], expected);
    }

    buffer_release(&buff);
}

static void test_add_many_elements(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int count = 10000;
    for (int i = 0; i < count; i++) {
        int ret = buffer_add(&buff, &i);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, (size_t)count);

    for (int i = 0; i < count; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    buffer_release(&buff);
}

static void test_add_characters(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    const char *msg = "Hello, World!";
    size_t len = strlen(msg);

    for (size_t i = 0; i < len; i++) {
        int ret = buffer_add(&buff, (void *)&msg[i]);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, len);

    for (size_t i = 0; i < len; i++) {
        assert_int_equal(((char *)buff.data)[i], msg[i]);
    }

    buffer_release(&buff);
}

static void test_add_struct_elements(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(test_struct_t));

    test_struct_t elems[] = {
        {1, 3.14, "alpha"},
        {2, 2.71, "beta"},
        {3, 1.41, "gamma"},
    };
    size_t n = sizeof(elems) / sizeof(elems[0]);

    for (size_t i = 0; i < n; i++) {
        int ret = buffer_add(&buff, &elems[i]);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, n);

    test_struct_t *ptr = (test_struct_t *)buff.data;
    for (size_t i = 0; i < n; i++) {
        assert_int_equal(ptr[i].id, elems[i].id);
        assert_true(ptr[i].value == elems[i].value);
        assert_string_equal(ptr[i].name, elems[i].name);
    }

    buffer_release(&buff);
}

static void test_add_preserves_data_across_multiple_growths(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(long long));

    /* Initial cap 64, growth: 64->128->256->512 */
    /* Fill past several growth boundaries. */
    int count = 300;
    for (int i = 0; i < count; i++) {
        long long val = (long long)i * i;
        int ret = buffer_add(&buff, &val);
        assert_int_equal(ret, MCC_OK);
    }
    assert_int_equal(buff.count, (size_t)count);

    for (int i = 0; i < count; i++) {
        assert_int_equal(((long long *)buff.data)[i], (long long)i * i);
    }

    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_concat */
/******************************************************************************/

static void test_concat_string(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    int ret = buffer_concat(&buff, "Hello");
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 5);

    ret = buffer_concat(&buff, " World");
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 11);

    assert_memory_equal(buff.data, "Hello World", 11);

    buffer_release(&buff);
}

static void test_concat_empty_string(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    int ret = buffer_concat(&buff, "");
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 0);

    buffer_release(&buff);
}

static void test_concat_triggers_growth(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    /* Fill to capacity with one big concat. */
    char big[100];
    memset(big, 'X', 100);
    big[99] = '\0';

    int ret = buffer_concat(&buff, big);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 99);
    /* Capacity should have grown from 64 to 128. */
    assert_int_equal(buff.capacity, 128);

    buffer_release(&buff);
}

static void test_concat_multiple_times(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    buffer_concat(&buff, "abc");
    buffer_concat(&buff, "def");
    buffer_concat(&buff, "ghi");

    assert_int_equal(buff.count, 9);
    assert_memory_equal(buff.data, "abcdefghi", 9);

    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_append */
/******************************************************************************/

static void test_append_ints(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int data[] = {10, 20, 30, 40, 50};
    int ret = buffer_append(&buff, data, 5);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 5);

    for (int i = 0; i < 5; i++) {
        assert_int_equal(((int *)buff.data)[i], data[i]);
    }

    buffer_release(&buff);
}

static void test_append_zero_count(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int val = 99;
    int ret = buffer_append(&buff, &val, 0);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 0);

    buffer_release(&buff);
}

static void test_append_exact_capacity(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    /* Initial capacity is 64 ints. Fill exactly. */
    int data[64];
    for (int i = 0; i < 64; i++) {
        data[i] = i;
    }

    int ret = buffer_append(&buff, data, 64);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 64);
    /* Should not have grown yet. */
    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);

    for (int i = 0; i < 64; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    buffer_release(&buff);
}

static void test_append_exceeds_capacity(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int data[100];
    for (int i = 0; i < 100; i++) {
        data[i] = i * 2;
    }

    int ret = buffer_append(&buff, data, 100);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, 100);
    /* Must have grown: 64 -> 128 */
    assert_true(buff.capacity == 128);

    for (int i = 0; i < 100; i++) {
        assert_int_equal(((int *)buff.data)[i], i * 2);
    }

    buffer_release(&buff);
}

static void test_append_multiple_times(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    buffer_append(&buff, "abc", 3);
    buffer_append(&buff, "def", 3);
    assert_int_equal(buff.count, 6);
    assert_memory_equal(buff.data, "abcdef", 6);

    buffer_release(&buff);
}

static void test_append_large_batch(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int count = 5000;
    int *data = calloc((size_t)count, sizeof(int));
    assert_non_null(data);

    for (int i = 0; i < count; i++) {
        data[i] = i;
    }

    int ret = buffer_append(&buff, data, (size_t)count);
    assert_int_equal(ret, MCC_OK);
    assert_int_equal(buff.count, (size_t)count);

    for (int i = 0; i < count; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    free(data);
    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_get */
/******************************************************************************/

static void test_get_positive_index(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) {
        buffer_add(&buff, &i);
    }

    for (int i = 0; i < 10; i++) {
        int *val = (int *)buffer_get(&buff, i);
        assert_non_null(val);
        assert_int_equal(*val, i);
    }

    buffer_release(&buff);
}

static void test_get_negative_index(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) buffer_add(&buff, &i);

    /* -1 -> last element (9), -2 -> second last (8), etc. */
    for (int i = 1; i <= 10; i++) {
        int *val = (int *)buffer_get(&buff, -i);
        assert_non_null(val);
        assert_int_equal(*val, 10 - i);
    }

    buffer_release(&buff);
}

static void test_get_negative_wrap_exact(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int five = 5;
    buffer_add(&buff, &five);

    /* -1 on buffer of count 1 -> index 0 -> first element. */
    int *val = (int *)buffer_get(&buff, -1);
    assert_non_null(val);
    assert_int_equal(*val, 5);

    buffer_release(&buff);
}

static void test_get_out_of_bounds_positive(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int v = 1;
    buffer_add(&buff, &v);

    void *val = buffer_get(&buff, 5);
    assert_null(val);

    val = buffer_get(&buff, 1);
    assert_null(val);

    buffer_release(&buff);
}

static void test_get_out_of_bounds_negative(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int v = 1;
    buffer_add(&buff, &v);

    /* -2 on buffer of count 1 -> index -1 -> still out of bounds. */
    void *val = buffer_get(&buff, -2);
    assert_null(val);

    val = buffer_get(&buff, -100);
    assert_null(val);

    buffer_release(&buff);
}

static void test_get_from_empty_buffer(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    assert_null(buffer_get(&buff, 0));
    assert_null(buffer_get(&buff, -1));

    buffer_release(&buff);
}

static void test_get_first_and_last(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) {
        buffer_add(&buff, &i);
    }

    int *first = (int *)buffer_get(&buff, 0);
    assert_non_null(first);
    assert_int_equal(*first, 0);

    int *last = (int *)buffer_get(&buff, -1);
    assert_non_null(last);
    assert_int_equal(*last, 9);

    int *also_last = (int *)buffer_get(&buff, 9);
    assert_non_null(also_last);
    assert_int_equal(*also_last, 9);

    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_retrieve */
/******************************************************************************/

static void test_retrieve_with_count(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 5; i++) {
        buffer_add(&buff, &i);
    }

    size_t count;
    void *data = buffer_retrieve(&buff, &count);
    assert_non_null(data);
    assert_ptr_equal(data, buff.data);
    assert_int_equal(count, 5);

    buffer_release(&buff);
}

static void test_retrieve_null_count(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int v = 42;
    buffer_add(&buff, &v);

    void *data = buffer_retrieve(&buff, NULL);
    assert_non_null(data);
    assert_ptr_equal(data, buff.data);

    buffer_release(&buff);
}

static void test_retrieve_empty(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    size_t count = 999;
    void *data = buffer_retrieve(&buff, &count);
    assert_non_null(data);
    assert_int_equal(count, 0);

    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_shrink_to_fit */
/******************************************************************************/

static void test_shrink_to_fit(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) {
        buffer_add(&buff, &i);
    }

    /* capacity should be 64 before shrink. */
    assert_int_equal(buff.capacity, 64);
    assert_int_equal(buff.count, 10);

    buffer_shrink_to_fit(&buff);
    assert_int_equal(buff.capacity, 10);
    assert_int_equal(buff.count, 10);

    for (int i = 0; i < 10; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    buffer_release(&buff);
}

static void test_shrink_to_fit_empty(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);
    assert_int_equal(buff.count, 0);

    buffer_shrink_to_fit(&buff);
    /* After shrink: capacity = count = 0, data = realloc to 0 (may be NULL). */
    assert_int_equal(buff.capacity, 0);

    buffer_release(&buff);
}

static void test_shrink_to_fit_full(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    /* Fill exactly to capacity. */
    for (size_t i = 0; i < BUFFER_INIT_CAPACITY; i++) {
        char c = 'a';
        buffer_add(&buff, &c);
    }

    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);
    buffer_shrink_to_fit(&buff);
    assert_int_equal(buff.capacity, BUFFER_INIT_CAPACITY);

    buffer_release(&buff);
}

static void test_shrink_to_fit_after_growth(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    /* Grow capacity multiple times. */
    for (int i = 0; i < 200; i++) {
        buffer_add(&buff, &i);
    }

    assert_true(buff.capacity >= 200);
    assert_int_equal(buff.count, 200);

    buffer_shrink_to_fit(&buff);
    assert_int_equal(buff.capacity, 200);

    for (int i = 0; i < 200; i++) {
        assert_int_equal(((int *)buff.data)[i], i);
    }

    buffer_release(&buff);
}


/******************************************************************************/
/* buffer_release */
/******************************************************************************/

static void test_release_after_create(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    buffer_release(&buff);
    /* After release, further operations on buff are undefined.
     * Just ensure the first release didn't crash. */
}

static void test_release_never_created(void **state) {
    buffer_t buff;
    memset(&buff, 0, sizeof(buff));

    /* Should not crash even though data is NULL. */
    buffer_release(&buff);
}


/******************************************************************************/
/* BUFFER_FOREACH */
/******************************************************************************/

static void test_foreach_int(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) {
        buffer_add(&buff, &i);
    }

    int sum = 0;
    BUFFER_FOREACH(&buff, int, v) {
        sum += *v;
    }
    assert_int_equal(sum, 45);

    buffer_release(&buff);
}

static void test_foreach_empty(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    int count = 0;
    BUFFER_FOREACH(&buff, int, v) {
        (void)v;
        count++;
    }
    assert_int_equal(count, 0);

    buffer_release(&buff);
}

static void test_foreach_with_index(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 10; i++) buffer_add(&buff, &i);

    int sum = 0;
    BUFFER_FOREACH(&buff, int, v, 5) {
        sum += *v;
    }
    assert_int_equal(sum, 5 + 6 + 7 + 8 + 9);

    buffer_release(&buff);
}


/******************************************************************************/
/* BUFFER_GET macro */
/******************************************************************************/

static void test_buffer_get_macro(void **state) {
    buffer_t buff;
    BUFFER_CREATE(&buff, int);

    int v = 99;
    buffer_add(&buff, &v);

    int *p = BUFFER_GET(&buff, int, 0);
    assert_non_null(p);
    assert_int_equal(*p, 99);

    buffer_release(&buff);
}


/******************************************************************************/
/* Mixed / integration */
/******************************************************************************/

static void test_mixed_add_append_concat_get(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(char));

    char h = 'H';
    buffer_add(&buff, &h);
    buffer_concat(&buff, "ello");
    buffer_append(&buff, " W", 2);
    char o = 'o';
    buffer_add(&buff, &o);
    buffer_concat(&buff, "rld");

    assert_int_equal(buff.count, 11);
    assert_memory_equal(buff.data, "Hello World", 11);

    assert_int_equal(*(char *)buffer_get(&buff, 0), 'H');
    assert_int_equal(*(char *)buffer_get(&buff, -1), 'd');
    assert_int_equal(*(char *)buffer_get(&buff, 6), 'W');

    buffer_release(&buff);
}

static void test_lifecycle_create_add_shrink_retrieve_release(void **state) {
    buffer_t buff;
    assert_int_equal(BUFFER_CREATE(&buff, double), MCC_OK);

    double vals[] = {1.0, 2.0, 3.0, 4.0, 5.0};
    for (size_t i = 0; i < 5; i++) buffer_add(&buff, &vals[i]);

    buffer_shrink_to_fit(&buff);
    assert_int_equal(buff.capacity, 5);
    assert_int_equal(buff.count, 5);

    size_t cnt;
    double *data = (double *)buffer_retrieve(&buff, &cnt);
    assert_int_equal(cnt, 5);

    for (size_t i = 0; i < cnt; i++) {
        assert_true(data[i] == vals[i]);
    }

    buffer_release(&buff);
}

static void test_negative_index_with_growth(void **state) {
    buffer_t buff;
    buffer_create(&buff, sizeof(int));

    for (int i = 0; i < 100; i++) buffer_add(&buff, &i);

    /* Negative indices still work after multiple reallocs. */
    assert_int_equal(*(int *)buffer_get(&buff, -1), 99);
    assert_int_equal(*(int *)buffer_get(&buff, -50), 50);
    assert_int_equal(*(int *)buffer_get(&buff, -100), 0);

    buffer_release(&buff);
}


/******************************************************************************/
/* Main */
/******************************************************************************/

int main(void) {
    const struct CMUnitTest tests[] = {
        /* buffer_create */
        cmocka_unit_test(test_create_int),
        cmocka_unit_test(test_create_char),
        cmocka_unit_test(test_create_struct),
        cmocka_unit_test(test_create_macro),

        /* buffer_add */
        cmocka_unit_test(test_add_single_int),
        cmocka_unit_test(test_add_multiple_ints),
        cmocka_unit_test(test_add_triggers_growth),
        cmocka_unit_test(test_add_many_elements),
        cmocka_unit_test(test_add_characters),
        cmocka_unit_test(test_add_struct_elements),
        cmocka_unit_test(test_add_preserves_data_across_multiple_growths),

        /* buffer_concat */
        cmocka_unit_test(test_concat_string),
        cmocka_unit_test(test_concat_empty_string),
        cmocka_unit_test(test_concat_triggers_growth),
        cmocka_unit_test(test_concat_multiple_times),

        /* buffer_append */
        cmocka_unit_test(test_append_ints),
        cmocka_unit_test(test_append_zero_count),
        cmocka_unit_test(test_append_exact_capacity),
        cmocka_unit_test(test_append_exceeds_capacity),
        cmocka_unit_test(test_append_multiple_times),
        cmocka_unit_test(test_append_large_batch),

        /* buffer_get */
        cmocka_unit_test(test_get_positive_index),
        cmocka_unit_test(test_get_negative_index),
        cmocka_unit_test(test_get_negative_wrap_exact),
        cmocka_unit_test(test_get_out_of_bounds_positive),
        cmocka_unit_test(test_get_out_of_bounds_negative),
        cmocka_unit_test(test_get_from_empty_buffer),
        cmocka_unit_test(test_get_first_and_last),

        /* buffer_retrieve */
        cmocka_unit_test(test_retrieve_with_count),
        cmocka_unit_test(test_retrieve_null_count),
        cmocka_unit_test(test_retrieve_empty),

        /* buffer_shrink_to_fit */
        cmocka_unit_test(test_shrink_to_fit),
        cmocka_unit_test(test_shrink_to_fit_empty),
        cmocka_unit_test(test_shrink_to_fit_full),
        cmocka_unit_test(test_shrink_to_fit_after_growth),

        /* buffer_release */
        cmocka_unit_test(test_release_after_create),
        cmocka_unit_test(test_release_never_created),

        /* BUFFER_FOREACH */
        cmocka_unit_test(test_foreach_int),
        cmocka_unit_test(test_foreach_empty),
        cmocka_unit_test(test_foreach_with_index),

        /* BUFFER_GET macro */
        cmocka_unit_test(test_buffer_get_macro),

        /* Mixed / integration */
        cmocka_unit_test(test_mixed_add_append_concat_get),
        cmocka_unit_test(test_lifecycle_create_add_shrink_retrieve_release),
        cmocka_unit_test(test_negative_index_with_growth),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
