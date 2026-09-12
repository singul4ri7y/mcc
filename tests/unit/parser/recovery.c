/* Parser error recovery tests (strict C99, single TU per test).
 *
 * Exercises the panic-mode synchronizers (synchronize_external_declaration
 * and friends) through the public entry point parse_mc_translation_unit().
 * Each test feeds one malformed construct plus trailing valid constructs,
 * then asserts STATUS_PARSERR with diagnostics while later declarations or
 * statements remain visible. All inputs were probed to be non-crashing.
 *
 * Inputs avoid known-unrelated parser limits: no parenthesized declarators,
 * no (void) parameter lists, no reused struct tags.
 */
#include "parser_common.h"

/* Bad initializer, two trailing object declarations survive with names. */
static void parser_recovers_after_bad_declaration(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int x = ; int y; int z;"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 3);
    assert_int_equal(decl_at(&fx, 0)->kind, DECL_KIND_OBJ);
    assert_int_equal(decl_at(&fx, 1)->kind, DECL_KIND_OBJ);
    assert_int_equal(decl_at(&fx, 2)->kind, DECL_KIND_OBJ);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.init_decls[0].declarator),
        "x");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 1)->as.init_decls[0].declarator),
        "y");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 2)->as.init_decls[0].declarator),
        "z");
    parser_fixture_release(&fx);
}

/* Minimal pair: bad initializer plus one trailing declaration. */
static void parser_recovers_after_bad_declaration_pair(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int x = ; int y;"), STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.init_decls[0].declarator),
        "x");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 1)->as.init_decls[0].declarator),
        "y");
    parser_fixture_release(&fx);
}

/* Bad declaration dropped, trailing function definition still parsed. */
static void parser_recovers_good_function_after_bad_declaration(
    void **state) {
    parser_fixture_t fx;
    decl_t *d;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int = ; int f(int a){return a;}"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d->as.func.declarator), "f");
    assert_non_null(d->as.func.body);
    parser_fixture_release(&fx);
}

/* Bad statement inside a function body, trailing return still present. */
static void parser_recovers_after_bad_statement_in_function(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int f(int a){ x = ; return a; }"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.func.declarator), "f");
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    assert_non_null(items[1].as.stmt.as.return_stmt.expr);
    parser_fixture_release(&fx);
}

/* Unclosed paren in the if header, if plus trailing return survive. */
static void parser_recovers_after_unclosed_if_header(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(
        parse_source(&fx, "int f(int a){ if (a { return 1; } return 0; }"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

/* Garbage init clause in the for header, loop plus return survive. */
static void parser_recovers_after_bad_for_header(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx,
        "int f(int a){ for (int i = ; i < 10; i = i + 1) return 1; "
        "return 0; }"), STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

/* Empty case expression, switch plus trailing return survive. */
static void parser_recovers_after_bad_switch_case(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx,
        "int f(int a){ switch (a) { case : return 1; } return 0; }"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

/* Truncated condition in the while header, loop plus return survive. */
static void parser_recovers_after_bad_while_header(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(
        parse_source(&fx, "int f(int a){ while (a + ) break; return 0; }"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

/* Missing semicolon between two declarations, both names visible. */
static void parser_recovers_after_missing_semicolon(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int x int y;"), STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.init_decls[0].declarator),
        "x");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 1)->as.init_decls[0].declarator),
        "y");
    parser_fixture_release(&fx);
}

/* Truncated array size, both declarator names visible. */
static void parser_recovers_after_bad_array_size(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int x[; int y;"), STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.init_decls[0].declarator),
        "x");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 1)->as.init_decls[0].declarator),
        "y");
    parser_fixture_release(&fx);
}

/* Truncated parameter list, prototype name plus later decl visible. */
static void parser_recovers_after_bad_parameter_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int f(; int y;"), STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 0)->as.init_decls[0].declarator),
        "f");
    assert_string_equal(
        ptest_declarator_name(decl_at(&fx, 1)->as.init_decls[0].declarator),
        "y");
    parser_fixture_release(&fx);
}

/* Bad local initializer, local decl plus trailing return survive. */
static void parser_recovers_after_bad_local_declaration(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    parser_fixture_init(&fx);
    assert_int_equal(parse_source(&fx, "int f(int a){ int y = ; return a; }"),
        STATUS_PARSERR);
    assert_has_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_string_equal(
        ptest_declarator_name(items[0].as.decl.as.init_decls[0].declarator),
        "y");
    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

int main() {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(parser_recovers_after_bad_declaration),
        cmocka_unit_test(parser_recovers_after_bad_declaration_pair),
        cmocka_unit_test(parser_recovers_good_function_after_bad_declaration),
        cmocka_unit_test(parser_recovers_after_bad_statement_in_function),
        cmocka_unit_test(parser_recovers_after_unclosed_if_header),
        cmocka_unit_test(parser_recovers_after_bad_for_header),
        cmocka_unit_test(parser_recovers_after_bad_switch_case),
        cmocka_unit_test(parser_recovers_after_bad_while_header),
        cmocka_unit_test(parser_recovers_after_missing_semicolon),
        cmocka_unit_test(parser_recovers_after_bad_array_size),
        cmocka_unit_test(parser_recovers_after_bad_parameter_list),
        cmocka_unit_test(parser_recovers_after_bad_local_declaration),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
