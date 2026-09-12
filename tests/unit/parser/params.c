/* Parser parameter-declaration edge tests (strict C99, single TU).
 *
 * Covers parameter shapes the main functions.c file misses: function
 * declarators as parameters, multi-dimensional array parameters,
 * restrict-qualified and static/const array parameters (both qualifier
 * orders), plus the correctly-rejected C99 extensions (default arguments,
 * storage-class specifiers in parameters). Prototypes are DECL_KIND_OBJ,
 * so parameters are read through init_decls[0]. All inputs were probed.
 *
 * Unnamed/abstract parameters are NOT here: the parser wrongly rejects
 * them (see regression_known_bugs.c 15-17).
 */
#include "parser_common.h"

/* Prototype parameter access: prototypes are DECL_KIND_OBJ. */
static parameter_t *proto_param(parser_fixture_t *fx, size_t di,
    size_t pi, uint64_t *nparams_out) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_true(d->n == 1);
    {
        declarator_t *fdec = d->as.init_decls[0].declarator;
        assert_non_null(fdec);
        assert_non_null(fdec->dd);
        assert_int_equal((int)fdec->dd->kind, DD_KIND_FUNC);
        if (nparams_out) *nparams_out = fdec->dd->as.func.nparams;
        {
            parameter_t *params =
                (parameter_t *)fdec->dd->as.func.params;
            assert_non_null(params);
            return &params[pi];
        }
    }
}

/* function declarator as a parameter: int f(int g(int a)); */
static void function_declarator_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int g(int a));");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        assert_int_equal(nparams, 1);
        assert_int_equal(p->kind, PARAM_KIND_DECL);
        assert_non_null(p->declarator);
        assert_int_equal(ptest_dd_outer_kind(p->declarator), DD_KIND_FUNC);
        assert_int_equal(
            (int)p->declarator->dd->as.func.nparams, 1);
        assert_string_equal(ptest_declarator_name(p->declarator), "g");
    }
    parser_fixture_release(&fx);
}

/* two-dimensional array parameter: outer size 4, inner size 3. */
static void array2d_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a[3][4]);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        assert_int_equal(nparams, 1);
        assert_string_equal(ptest_declarator_name(p->declarator), "a");
        assert_int_equal(ptest_dd_outer_kind(p->declarator),
            DD_KIND_ARRAY);
        assert_int_equal(ptest_dd_depth(p->declarator), 3);
        {
            direct_declarator_t *outer = p->declarator->dd;
            assert_non_null(outer->as.array.size);
            assert_int_equal(
                outer->as.array.size->as.literal.as.integer.value, 4);
            assert_int_equal((int)outer->base->kind, DD_KIND_ARRAY);
            assert_non_null(outer->base->as.array.size);
            assert_int_equal(
                outer->base->as.array.size->as.literal.as.integer.value,
                3);
            assert_int_equal((int)outer->base->base->kind, DD_KIND_IDENT);
        }
    }
    parser_fixture_release(&fx);
}

/* restrict-qualified pointer parameter keeps TYPE_QUAL_RESTRICT. */
static void restrict_pointer_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void f(int * restrict p);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        assert_int_equal(nparams, 1);
        assert_int_equal(ptest_ptr_depth(p->declarator), 1);
        assert_non_null(p->declarator->ptr);
        assert_int_equal((int)p->declarator->ptr->quals,
            TYPE_QUAL_RESTRICT);
        assert_string_equal(ptest_declarator_name(p->declarator), "p");
    }
    parser_fixture_release(&fx);
}

/* [static const 10]: static flag plus CONST qualifier. */
static void static_const_array_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void f(int arr[static const 10]);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        direct_declarator_t *dd = p->declarator->dd;
        assert_int_equal((int)dd->kind, DD_KIND_ARRAY);
        assert_int_equal(dd->as.array.has_static, 1);
        assert_int_equal((int)dd->as.array.quals, TYPE_QUAL_CONST);
        assert_int_equal((int)dd->base->kind, DD_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* [const static 10]: qualifier order must not matter. */
static void const_static_array_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void f(int arr[const static 10]);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        direct_declarator_t *dd = p->declarator->dd;
        assert_int_equal((int)dd->kind, DD_KIND_ARRAY);
        assert_int_equal(dd->as.array.has_static, 1);
        assert_int_equal((int)dd->as.array.quals, TYPE_QUAL_CONST);
        assert_int_equal((int)dd->base->kind, DD_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* volatile-qualified array parameter. */
static void volatile_array_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void f(int arr[volatile 10]);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        direct_declarator_t *dd = p->declarator->dd;
        assert_int_equal((int)dd->kind, DD_KIND_ARRAY);
        assert_int_equal((int)dd->as.array.quals, TYPE_QUAL_VOLATILE);
        assert_non_null(dd->as.array.size);
    }
    parser_fixture_release(&fx);
}

/* const-qualified pointer parameter (distinct from restrict path). */
static void const_pointer_parameter(void **state) {
    parser_fixture_t fx;
    uint64_t nparams = 0;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void f(int * const p);");
    assert_no_diagnostics(&fx);
    {
        parameter_t *p = proto_param(&fx, 0, 0, &nparams);
        assert_int_equal(ptest_ptr_depth(p->declarator), 1);
        assert_non_null(p->declarator->ptr);
        assert_int_equal((int)p->declarator->ptr->quals,
            TYPE_QUAL_CONST);
    }
    parser_fixture_release(&fx);
}

/* C99 forbids default arguments (MC27-only extension, correctly gated). */
static void parameter_default_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(int a = 1);");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* C99 forbids storage-class specifiers in parameter declarations. */
static void parameter_storage_class_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(static int a);");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(function_declarator_parameter),
        cmocka_unit_test(array2d_parameter),
        cmocka_unit_test(restrict_pointer_parameter),
        cmocka_unit_test(static_const_array_parameter),
        cmocka_unit_test(const_static_array_parameter),
        cmocka_unit_test(volatile_array_parameter),
        cmocka_unit_test(const_pointer_parameter),
        cmocka_unit_test(parameter_default_rejected),
        cmocka_unit_test(parameter_storage_class_rejected),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
