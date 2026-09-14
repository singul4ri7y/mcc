/* Parser type-construct edge tests (strict C99, single TU per test).
 *
 * Covers type-level shapes the main files miss: typedefs of function
 * types (and their use), sizeof over array type-names, stacked casts,
 * non-decimal literals and escapes, wide strings, unsized arrays, mixed
 * declarator lists, and static/extern block-scope storage. All probed
 * STATUS_OK with zero diagnostics.
 *
 * Inputs avoid known-unrelated parser limits: no parenthesized
 * declarators, no (void) parameter lists, no reused struct tags.
 */
#include "parser_common.h"

/* typedef of a function type: `typedef int F(int a);` */
static void typedef_function_type(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int FTD1(int a);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_TYPE);
        assert_int_equal((int)d->declspec.storage,
            STORAGE_CLASS_TYPEDEF);
        assert_true(d->n == 1);
        {
            declarator_t *dec = d->as.init_decls[0].declarator;
            assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
            assert_string_equal(ptest_declarator_name(dec), "FTD1");
            assert_int_equal((int)dec->dd->as.func.nparams, 1);
        }
    }
    parser_fixture_release(&fx);
}

/* a function-type typedef can declare a function: `FTD2 g;` */
static void typedef_function_type_use(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int FTD2(int a); FTD2 g;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    {
        decl_t *d = decl_at(&fx, 1);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_string_equal(d->declspec.tdef_name, "FTD2");
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[0].declarator), "g");
    }
    parser_fixture_release(&fx);
}

/* sizeof over an array type-name keeps the abstract ARRAY declarator. */
static void sizeof_array_type_operand(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = sizeof(int[10]);");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_SIZEOF_TYPE);
        assert_non_null(e->as.sizeof_type.type.abstract_declarator);
        {
            direct_declarator_t *add =
                e->as.sizeof_type.type.abstract_declarator->dd;
            assert_int_equal((int)add->kind, DD_KIND_ARRAY);
            assert_non_null(add->as.array.size);
            assert_int_equal(
                add->as.array.size->as.literal.as.integer.value, 10);
        }
    }
    parser_fixture_release(&fx);
}

/* stacked casts nest CAST inside CAST. */
static void stacked_casts(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = (int)(char)y;");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_CAST);
        assert_non_null(e->as.cast.expr);
        assert_int_equal(e->as.cast.expr->kind, EXPR_KIND_CAST);
        assert_int_equal(
            e->as.cast.expr->as.cast.expr->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* hex and octal integer literals keep base and value. */
static void hex_octal_literals(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = 0x1F; int y = 07;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    {
        expr_t *hx = ptest_init_expr(&fx, 0, 0);
        expr_t *oc = ptest_init_expr(&fx, 1, 0);
        assert_int_equal(hx->kind, EXPR_KIND_LITERAL);
        assert_int_equal((int)hx->as.literal.kind, LITERAL_KIND_INT);
        assert_int_equal((int)hx->as.literal.as.integer.base, BASE_HEX);
        assert_int_equal(hx->as.literal.as.integer.value, 0x1F);
        assert_int_equal(oc->kind, EXPR_KIND_LITERAL);
        assert_int_equal((int)oc->as.literal.kind, LITERAL_KIND_INT);
        assert_int_equal((int)oc->as.literal.as.integer.base,
            BASE_OCTAL);
        assert_int_equal(oc->as.literal.as.integer.value, 07);
    }
    parser_fixture_release(&fx);
}

/* escape sequences collapse: "a\nb\tc" is 5 bytes. */
static void string_escapes(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "const char *s = \"a\\nb\\tc\";");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_LITERAL);
        assert_int_equal((int)e->as.literal.kind, LITERAL_KIND_STRING);
        assert_int_equal(e->as.literal.as.str.len, 5);
    }
    parser_fixture_release(&fx);
}

/* wide string literal keeps the WIDE prefix. */
static void wide_string_literal(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = L\"a\";");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_LITERAL);
        assert_int_equal((int)e->as.literal.kind, LITERAL_KIND_STRING);
        assert_int_equal((int)e->as.literal.as.str.prefix,
            STRING_CH_PREFIX_WIDE);
    }
    parser_fixture_release(&fx);
}

/* unsized array with brace initializer: ARRAY dd with NULL size. */
static void unsized_array_init(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x[] = {1,2,3};");
    assert_no_diagnostics(&fx);
    {
        decl_t *d = decl_at(&fx, 0);
        direct_declarator_t *dd =
            d->as.init_decls[0].declarator->dd;
        assert_int_equal((int)dd->kind, DD_KIND_ARRAY);
        assert_null(dd->as.array.size);
        assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_LIST);
        assert_int_equal(d->as.init_decls[0].init.nitems, 3);
    }
    parser_fixture_release(&fx);
}

/* unsized char array from a string literal. */
static void unsized_char_array_from_string(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "char s[] = \"str\";");
    assert_no_diagnostics(&fx);
    {
        decl_t *d = decl_at(&fx, 0);
        direct_declarator_t *dd =
            d->as.init_decls[0].declarator->dd;
        assert_int_equal((int)dd->kind, DD_KIND_ARRAY);
        assert_null(dd->as.array.size);
        assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_EXPR);
        {
            expr_t *e = d->as.init_decls[0].init.as.expr;
            assert_int_equal(e->kind, EXPR_KIND_LITERAL);
            assert_int_equal((int)e->as.literal.kind,
                LITERAL_KIND_STRING);
            assert_int_equal(e->as.literal.as.str.len, 3);
        }
    }
    parser_fixture_release(&fx);
}

/* static and extern block-scope declarations keep their storage. */
static void static_extern_locals(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ static int x = 1; extern int y; return x; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 3);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
        assert_int_equal((int)items[0].as.decl.declspec.storage,
            STORAGE_CLASS_STATIC);
        assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_DECL);
        assert_int_equal((int)items[1].as.decl.declspec.storage,
            STORAGE_CLASS_EXTERN);
    }
    parser_fixture_release(&fx);
}

/* mixed declarator list: `int x, *y, z[3];` keeps all three shapes. */
static void mixed_declarator_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x, *y, z[3];");
    assert_no_diagnostics(&fx);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_true(d->n == 3);
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[0].declarator), "x");
        assert_int_equal(
            ptest_ptr_depth(d->as.init_decls[0].declarator), 0);
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[1].declarator), "y");
        assert_int_equal(
            ptest_ptr_depth(d->as.init_decls[1].declarator), 1);
        assert_int_equal(
            ptest_dd_outer_kind(d->as.init_decls[2].declarator),
            DD_KIND_ARRAY);
        assert_int_equal(
            d->as.init_decls[2].declarator->dd->as.array.size->as.literal
                .as.integer.value,
            3);
    }
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(typedef_function_type),
        cmocka_unit_test(typedef_function_type_use),
        cmocka_unit_test(sizeof_array_type_operand),
        cmocka_unit_test(stacked_casts),
        cmocka_unit_test(hex_octal_literals),
        cmocka_unit_test(string_escapes),
        cmocka_unit_test(wide_string_literal),
        cmocka_unit_test(unsized_array_init),
        cmocka_unit_test(unsized_char_array_from_string),
        cmocka_unit_test(static_extern_locals),
        cmocka_unit_test(mixed_declarator_list),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
