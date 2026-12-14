/* Declarator shape tests (strict C99, STD_C99 fixture).
 *
 * Covers only non-crashing declarator shapes. Parenthesized declarators
 * such as `(x)`, `(*x)`, `(*x)[N]` and `(*x)(...)` SEGFAULT the parser and
 * are owned by regression_known_bugs.c (another agent) -- they must NOT be
 * added here as positive tests.
 *
 * Every test asserts SHAPE (pointer depth, direct-declarator chain depth,
 * outer/base kinds, array size presence, function nparams/param kinds,
 * pointer qualifiers), not just the declared identifier name.
 */
#include "parser_common.h"

/* Fetch declarator ii of object-like declaration di. */
static declarator_t *obj_declarator(parser_fixture_t *fx, size_t di,
    size_t ii) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_true(ii < d->n);
    assert_non_null(d->as.init_decls[ii].declarator);
    return d->as.init_decls[ii].declarator;
}

/* Fetch the function declarator of a function definition. */
static declarator_t *funcdef_declarator(parser_fixture_t *fx, size_t di) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_non_null(d->as.func.declarator);
    return d->as.func.declarator;
}

static direct_declarator_t *outer_dd(declarator_t *d) {
    assert_non_null(d);
    assert_non_null(d->dd);
    return d->dd;
}

/* ---------------- plain identifiers / pointers ---------------- */

static void test_simple_identifier_declaration(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 0);
    assert_int_equal(ptest_dd_depth(d), 1);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_IDENT);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");

    parser_fixture_release(&fx);
}

static void test_simple_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int *x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_depth(d), 1);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_IDENT);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_null(d->ptr->next);
    assert_int_equal(d->ptr->quals, TYPE_QUAL_NONE);

    parser_fixture_release(&fx);
}

static void test_double_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int **x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 2);
    assert_int_equal(ptest_dd_depth(d), 1);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_non_null(d->ptr->next);
    assert_null(d->ptr->next->next);

    parser_fixture_release(&fx);
}

static void test_array_of_double_pointers(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    /* Array of double-pointers: two '*' on the declarator, ARRAY
     * outermost. (NOTE: pointer chains of 3+ '*' lose levels in the
     * parser -- depth saturates at 2 -- so triple pointers are NOT
     * asserted here.) */
    parse_source_ok(&fx, "int **x[10];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 2);
    assert_int_equal(ptest_dd_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(outer_dd(d)->as.array.size);

    parser_fixture_release(&fx);
}

static void test_const_qualified_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int * const x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_true((d->ptr->quals & TYPE_QUAL_CONST) != 0);
    assert_true((d->ptr->quals & TYPE_QUAL_VOLATILE) == 0);

    parser_fixture_release(&fx);
}

static void test_volatile_qualified_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int * volatile x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_true((d->ptr->quals & TYPE_QUAL_VOLATILE) != 0);
    assert_true((d->ptr->quals & TYPE_QUAL_CONST) == 0);

    parser_fixture_release(&fx);
}

static void test_multi_qualified_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int * const volatile x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_true((d->ptr->quals & TYPE_QUAL_CONST) != 0);
    assert_true((d->ptr->quals & TYPE_QUAL_VOLATILE) != 0);

    parser_fixture_release(&fx);
}

static void test_pointer_chain_mixed_quals(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    /* First '*' carries volatile, second '*' is unqualified. */
    parse_source_ok(&fx, "int * volatile * x;");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 2);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(d->ptr);
    assert_non_null(d->ptr->next);
    assert_null(d->ptr->next->next);
    assert_true((d->ptr->quals & TYPE_QUAL_VOLATILE) != 0);
    assert_int_equal(d->ptr->next->quals, TYPE_QUAL_NONE);

    parser_fixture_release(&fx);
}

/* ---------------- arrays ---------------- */

static void test_simple_array(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x[10];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 0);
    /* IDENT + one ARRAY level. */
    assert_int_equal(ptest_dd_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");

    direct_declarator_t *outer = outer_dd(d);
    assert_non_null(outer->as.array.size);
    assert_int_equal(outer->as.array.size->kind, EXPR_KIND_LITERAL);
    assert_int_equal(outer->as.array.size->as.literal.kind,
        LITERAL_KIND_INT);
    assert_int_equal((int)outer->as.array.size->as.literal.as.integer.value,
        10);
    assert_int_equal(outer->as.array.quals, TYPE_QUAL_NONE);
    assert_int_equal(outer->as.array.has_static, 0);
    assert_int_equal(outer->as.array.has_vla, 0);
    /* Inner level is the bare identifier. */
    assert_non_null(outer->base);
    assert_int_equal(outer->base->kind, DD_KIND_IDENT);

    parser_fixture_release(&fx);
}

static void test_array_size_expression(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x[2 + 3];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_string_equal(ptest_declarator_name(d), "x");

    direct_declarator_t *outer = outer_dd(d);
    assert_non_null(outer->as.array.size);
    assert_int_equal(outer->as.array.size->kind, EXPR_KIND_BINARY);
    assert_int_equal(outer->as.array.size->as.binary.kind, BINARY_KIND_ADD);

    parser_fixture_release(&fx);
}

static void test_array_of_pointers(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    /* Array of pointers: pointer lives on the declarator, ARRAY is the
     * outermost direct declarator. This is structurally different from a
     * pointer to an array (which needs parens and is NOT tested here). */
    parse_source_ok(&fx, "int *x[10];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(outer_dd(d)->as.array.size);

    parser_fixture_release(&fx);
}

static void test_multidimensional_array(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x[5][10];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 0);
    /* IDENT + two ARRAY levels. */
    assert_int_equal(ptest_dd_depth(d), 3);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");

    /* Outermost level is the trailing [10]. */
    direct_declarator_t *outer = outer_dd(d);
    assert_non_null(outer->as.array.size);
    assert_int_equal((int)outer->as.array.size->as.literal.as.integer.value,
        10);
    /* Middle level is [5]. */
    assert_non_null(outer->base);
    assert_int_equal(outer->base->kind, DD_KIND_ARRAY);
    assert_non_null(outer->base->as.array.size);
    assert_int_equal(
        (int)outer->base->as.array.size->as.literal.as.integer.value, 5);
    /* Innermost level is the identifier. */
    assert_non_null(outer->base->base);
    assert_int_equal(outer->base->base->kind, DD_KIND_IDENT);

    parser_fixture_release(&fx);
}

static void test_array_of_pointers_multidim(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int *x[5][10];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_depth(d), 3);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_non_null(outer_dd(d)->as.array.size);
    assert_non_null(outer_dd(d)->base);
    assert_int_equal(outer_dd(d)->base->kind, DD_KIND_ARRAY);

    parser_fixture_release(&fx);
}

static void test_array_param_const_qual(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "void g(int arr[const 10]);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "g");
    assert_int_equal((int)d->dd->as.func.nparams, 1);

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_DECL);
    assert_non_null(params[0].declarator);
    declarator_t *pd = params[0].declarator;
    assert_string_equal(ptest_declarator_name(pd), "arr");
    assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
    assert_true((outer_dd(pd)->as.array.quals & TYPE_QUAL_CONST) != 0);
    assert_non_null(outer_dd(pd)->as.array.size);

    parser_fixture_release(&fx);
}

static void test_array_param_static(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "void g(int arr[static 10]);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "g");

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    declarator_t *pd = params[0].declarator;
    assert_non_null(pd);
    assert_string_equal(ptest_declarator_name(pd), "arr");
    assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
    assert_int_equal(outer_dd(pd)->as.array.has_static, 1);
    assert_non_null(outer_dd(pd)->as.array.size);

    parser_fixture_release(&fx);
}

static void test_vla_asterisk(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x[*];");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_ARRAY);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_int_equal(outer_dd(d)->as.array.has_vla, 1);
    assert_null(outer_dd(d)->as.array.size);

    parser_fixture_release(&fx);
}

static void test_vla_sized_by_param(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "void h(int n, int arr[n]);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "h");
    assert_int_equal((int)d->dd->as.func.nparams, 2);

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "n");
    declarator_t *pd = params[1].declarator;
    assert_non_null(pd);
    assert_string_equal(ptest_declarator_name(pd), "arr");
    assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
    /* Size is the identifier 'n', not a constant. */
    assert_non_null(outer_dd(pd)->as.array.size);
    assert_int_equal(outer_dd(pd)->as.array.size->kind, EXPR_KIND_IDENT);
    assert_string_equal(outer_dd(pd)->as.array.size->as.ident, "n");

    parser_fixture_release(&fx);
}

/* ---------------- functions ---------------- */

static void test_function_no_params(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x();");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 0);
    assert_int_equal(ptest_dd_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_int_equal((int)d->dd->as.func.nparams, 0);
    assert_int_equal(d->dd->as.func.is_kr, 0);

    parser_fixture_release(&fx);
}

static void test_function_returning_ptr_multi_param(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    /* NOTE: `int x(void);` is rejected by the parser (STATUS_PARSERR), so
     * the `(void)` parameter form is NOT tested positively here. */
    parse_source_ok(&fx, "int *f(int a, int b);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    assert_int_equal(d->dd->as.func.is_kr, 0);
    assert_int_equal((int)d->dd->as.func.nparams, 2);
    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_string_equal(ptest_declarator_name(params[1].declarator), "b");

    parser_fixture_release(&fx);
}

static void test_function_with_single_param(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x(int a);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_int_equal((int)d->dd->as.func.nparams, 1);
    assert_int_equal(d->dd->as.func.is_kr, 0);

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_DECL);
    assert_non_null(params[0].declarator);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_int_equal(ptest_dd_outer_kind(params[0].declarator),
        DD_KIND_IDENT);

    parser_fixture_release(&fx);
}

static void test_function_with_multiple_params(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int add(int a, int b);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "add");
    assert_int_equal((int)d->dd->as.func.nparams, 2);

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_string_equal(ptest_declarator_name(params[1].declarator), "b");

    parser_fixture_release(&fx);
}

static void test_function_returning_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int *x(int a);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    /* Pointer-to-function declarator shape: '*' on the declarator, FUNC
     * outermost. (No parens involved.) */
    assert_int_equal(ptest_ptr_depth(d), 1);
    assert_int_equal(ptest_dd_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_int_equal(ptest_dd_base_kind(d), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(d), "x");
    assert_int_equal((int)d->dd->as.func.nparams, 1);

    parser_fixture_release(&fx);
}

static void test_function_returning_double_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int **f(int a);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 2);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    assert_int_equal((int)d->dd->as.func.nparams, 1);

    parser_fixture_release(&fx);
}

static void test_function_pointer_params(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(int *p, char *q);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_ptr_depth(d), 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    assert_int_equal((int)d->dd->as.func.nparams, 2);

    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_non_null(params[0].declarator);
    assert_non_null(params[1].declarator);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "p");
    assert_string_equal(ptest_declarator_name(params[1].declarator), "q");
    assert_int_equal(ptest_ptr_depth(params[0].declarator), 1);
    assert_int_equal(ptest_ptr_depth(params[1].declarator), 1);

    parser_fixture_release(&fx);
}

static void test_function_definition_simple(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f() { return 0; }");
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    declarator_t *fd = funcdef_declarator(&fx, 0);
    assert_int_equal(ptest_dd_outer_kind(fd), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(fd), "f");
    assert_int_equal((int)fd->dd->as.func.nparams, 0);
    assert_non_null(d->as.func.body);

    parser_fixture_release(&fx);
}

static void test_function_definition_with_param(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(int a) { return a; }");
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    declarator_t *fd = funcdef_declarator(&fx, 0);
    assert_string_equal(ptest_declarator_name(fd), "f");
    assert_int_equal((int)fd->dd->as.func.nparams, 1);
    parameter_t *params = (parameter_t *)fd->dd->as.func.params;
    assert_non_null(params);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_non_null(d->as.func.body);

    parser_fixture_release(&fx);
}

/* ---------------- variadic ---------------- */

static void test_variadic_function(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(int a, ...);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    /* The '...' is stored as a trailing PARAM_KIND_VARIADIC sentinel. */
    assert_int_equal((int)d->dd->as.func.nparams, 2);
    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_DECL);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_int_equal(params[1].kind, PARAM_KIND_VARIADIC);

    parser_fixture_release(&fx);
}

static void test_variadic_function_multi_named(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(int a, int b, ...);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_int_equal((int)d->dd->as.func.nparams, 3);
    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_DECL);
    assert_int_equal(params[1].kind, PARAM_KIND_DECL);
    assert_int_equal(params[2].kind, PARAM_KIND_VARIADIC);
    assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
    assert_string_equal(ptest_declarator_name(params[1].declarator), "b");

    parser_fixture_release(&fx);
}

/* ---------------- K&R ---------------- */

static void test_kr_function_two_idents(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(a, b);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    assert_int_equal(d->dd->as.func.is_kr, 1);
    assert_int_equal((int)d->dd->as.func.nparams, 2);
    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_KR_IDENT);
    assert_int_equal(params[1].kind, PARAM_KIND_KR_IDENT);
    assert_string_equal(params[0].name, "a");
    assert_string_equal(params[1].name, "b");

    parser_fixture_release(&fx);
}

static void test_kr_function_single_ident(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(a);");
    assert_decl_count(&fx, 1);
    declarator_t *d = obj_declarator(&fx, 0, 0);
    assert_int_equal(ptest_dd_outer_kind(d), DD_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d), "f");
    assert_int_equal(d->dd->as.func.is_kr, 1);
    assert_int_equal((int)d->dd->as.func.nparams, 1);
    parameter_t *params = (parameter_t *)d->dd->as.func.params;
    assert_non_null(params);
    assert_int_equal(params[0].kind, PARAM_KIND_KR_IDENT);
    assert_string_equal(params[0].name, "a");

    parser_fixture_release(&fx);
}

static void test_kr_function_definition(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(a, b) int a; int b; { return a; }");
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    declarator_t *fd = funcdef_declarator(&fx, 0);
    assert_string_equal(ptest_declarator_name(fd), "f");
    assert_int_equal(fd->dd->as.func.is_kr, 1);
    assert_int_equal((int)fd->dd->as.func.nparams, 2);
    assert_non_null(d->as.func.body);

    parser_fixture_release(&fx);
}

/* ---------------- misc declarator structure ---------------- */

static void test_multiple_declarators(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x, *y;");
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->n, 2);
    declarator_t *dx = obj_declarator(&fx, 0, 0);
    declarator_t *dy = obj_declarator(&fx, 0, 1);
    assert_string_equal(ptest_declarator_name(dx), "x");
    assert_int_equal(ptest_ptr_depth(dx), 0);
    assert_int_equal(ptest_dd_outer_kind(dx), DD_KIND_IDENT);
    assert_string_equal(ptest_declarator_name(dy), "y");
    assert_int_equal(ptest_ptr_depth(dy), 1);
    assert_int_equal(ptest_dd_outer_kind(dy), DD_KIND_IDENT);

    parser_fixture_release(&fx);
}

static void test_multiple_arrays(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x[4], y[8];");
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->n, 2);
    declarator_t *dx = obj_declarator(&fx, 0, 0);
    declarator_t *dy = obj_declarator(&fx, 0, 1);
    assert_string_equal(ptest_declarator_name(dx), "x");
    assert_string_equal(ptest_declarator_name(dy), "y");
    assert_int_equal(ptest_dd_outer_kind(dx), DD_KIND_ARRAY);
    assert_int_equal(ptest_dd_outer_kind(dy), DD_KIND_ARRAY);
    assert_int_equal(
        (int)outer_dd(dx)->as.array.size->as.literal.as.integer.value, 4);
    assert_int_equal(
        (int)outer_dd(dy)->as.array.size->as.literal.as.integer.value, 8);

    parser_fixture_release(&fx);
}

/* ---------------- abstract declarators ---------------- */

static void test_sizeof_abstract_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x = sizeof(int *);");
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_SIZEOF_TYPE);
    declarator_t *abs = e->as.sizeof_type.type.abstract_declarator;
    assert_non_null(abs);
    /* Abstract: no identifier, one pointer level. */
    assert_null(ptest_declarator_name(abs));
    assert_int_equal(ptest_ptr_depth(abs), 1);

    parser_fixture_release(&fx);
}

static void test_cast_to_int(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x = (int)y;");
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_CAST);
    assert_non_null(e->as.cast.expr);
    assert_int_equal(e->as.cast.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.cast.expr->as.ident, "y");
    assert_true((e->as.cast.type.spec.types & TYPE_INT) != 0);

    parser_fixture_release(&fx);
}

static void test_cast_to_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x = (int *)0;");
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_CAST);
    assert_true((e->as.cast.type.spec.types & TYPE_INT) != 0);
    declarator_t *abs = e->as.cast.type.abstract_declarator;
    assert_non_null(abs);
    assert_int_equal(ptest_ptr_depth(abs), 1);

    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_simple_identifier_declaration),
        cmocka_unit_test(test_simple_pointer),
        cmocka_unit_test(test_double_pointer),
        cmocka_unit_test(test_array_of_double_pointers),
        cmocka_unit_test(test_const_qualified_pointer),
        cmocka_unit_test(test_volatile_qualified_pointer),
        cmocka_unit_test(test_multi_qualified_pointer),
        cmocka_unit_test(test_pointer_chain_mixed_quals),
        cmocka_unit_test(test_simple_array),
        cmocka_unit_test(test_array_size_expression),
        cmocka_unit_test(test_array_of_pointers),
        cmocka_unit_test(test_multidimensional_array),
        cmocka_unit_test(test_array_of_pointers_multidim),
        cmocka_unit_test(test_array_param_const_qual),
        cmocka_unit_test(test_array_param_static),
        cmocka_unit_test(test_vla_asterisk),
        cmocka_unit_test(test_vla_sized_by_param),
        cmocka_unit_test(test_function_no_params),
        cmocka_unit_test(test_function_returning_ptr_multi_param),
        cmocka_unit_test(test_function_with_single_param),
        cmocka_unit_test(test_function_with_multiple_params),
        cmocka_unit_test(test_function_returning_pointer),
        cmocka_unit_test(test_function_returning_double_pointer),
        cmocka_unit_test(test_function_pointer_params),
        cmocka_unit_test(test_function_definition_simple),
        cmocka_unit_test(test_function_definition_with_param),
        cmocka_unit_test(test_variadic_function),
        cmocka_unit_test(test_variadic_function_multi_named),
        cmocka_unit_test(test_kr_function_two_idents),
        cmocka_unit_test(test_kr_function_single_ident),
        cmocka_unit_test(test_kr_function_definition),
        cmocka_unit_test(test_multiple_declarators),
        cmocka_unit_test(test_multiple_arrays),
        cmocka_unit_test(test_sizeof_abstract_pointer),
        cmocka_unit_test(test_cast_to_int),
        cmocka_unit_test(test_cast_to_pointer),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
