/* Parser stress tests (strict C99, single TU per test).
 *
 * Feeds unusually large-but-valid inputs and asserts exact shapes:
 * nesting depths, declaration counts, qualifier chains. These pin the
 * parser's recursive-descent/Pratt limits so a future regression that
 * truncates depth or drops items fails loudly. All inputs were probed
 * STATUS_OK with zero diagnostics; each completes in milliseconds.
 *
 * Large inputs are built programmatically to avoid literal miscounts.
 */
#include "parser_common.h"

#include <stdio.h>
#include <string.h>

#define STRESS_BUF 8192

/* Build `prefix + (rep x count) + suffix` into buf. */
static void stress_build(char *buf, size_t cap, const char *prefix,
    const char *rep, int count, const char *suffix) {
    size_t off = 0;
    off += (size_t)snprintf(buf + off, cap - off, "%s", prefix);
    for (int i = 0; i < count && off + 64 < cap; i++)
        off += (size_t)snprintf(buf + off, cap - off, "%s", rep);
    snprintf(buf + off, cap - off, "%s", suffix);
}

/* 60 nested parentheses: GROUP depth 60, leaf IDENT. */
static void deep_parenthesized_grouping(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    stress_build(src, sizeof(src), "int x = ", "(", 60, "a");
    {
        size_t len = strlen(src);
        for (int i = 0; i < 60; i++) src[len++] = ')';
        src[len++] = ';';
        src[len] = '\0';
    }
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        int depth = 0;
        while (e->kind == EXPR_KIND_GROUP) {
            e = e->as.grouping.inner;
            depth++;
        }
        assert_int_equal(depth, 60);
        assert_int_equal(e->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* 10 chained logical-nots: 10 UNARY LOGNOT levels, leaf IDENT. */
static void long_unary_chain(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    stress_build(src, sizeof(src), "int x = ", "!", 10, "x;");
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        int depth = 0;
        while (e->kind == EXPR_KIND_UNARY) {
            assert_int_equal((int)e->as.unary.kind, UNARY_KIND_LOGNOT);
            e = e->as.unary.expr;
            depth++;
        }
        assert_int_equal(depth, 10);
        assert_int_equal(e->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* 4-D array: dd chain depth 5, all ARRAY outers, IDENT base. */
static void four_dimensional_array(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int a[10][10][10][10];");
    assert_no_diagnostics(&fx);
    assert_int_equal(ptest_dd_depth(
        decl_at(&fx, 0)->as.init_decls[0].declarator), 5);
    assert_int_equal(
        ptest_dd_outer_kind(decl_at(&fx, 0)->as.init_decls[0].declarator),
        DD_KIND_ARRAY);
    assert_int_equal(
        ptest_dd_base_kind(decl_at(&fx, 0)->as.init_decls[0].declarator),
        DD_KIND_IDENT);
    parser_fixture_release(&fx);
}

/* 20 nested blocks reach the assignment statement. */
static void deeply_nested_blocks(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    stress_build(src, sizeof(src), "int f(int a){", "{", 20, "a=1;");
    {
        size_t len = strlen(src);
        for (int i = 0; i < 20; i++) src[len++] = '}';
        strcpy(src + len, " return 0; }");
    }
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 2);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        {
            stmt_t *cur = &items[0].as.stmt;
            int depth = 0;
            for (;;) {
                assert_int_equal(cur->kind, STMT_KIND_BLOCK);
                assert_int_equal(
                    (int)cur->as.block_stmt.nblocks, 1);
                assert_int_equal(
                    cur->as.block_stmt.blocks[0].kind,
                    BLOCK_ITEM_KIND_STMT);
                depth++;
                if (cur->as.block_stmt.blocks[0].as.stmt.kind !=
                    STMT_KIND_BLOCK) {
                    assert_int_equal(
                        cur->as.block_stmt.blocks[0].as.stmt.kind,
                        STMT_KIND_EXPR);
                    break;
                }
                cur = &cur->as.block_stmt.blocks[0].as.stmt;
            }
            assert_int_equal(depth, 20);
        }
    }
    parser_fixture_release(&fx);
}

/* 100 sibling declarations: none dropped, none duplicated. */
static void hundred_declarations(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    strcpy(src, "");
    for (int i = 0; i < 100; i++) {
        char piece[32];
        snprintf(piece, sizeof(piece), "int v%03d; ", i);
        strcat(src, piece);
    }
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 100);
    assert_string_equal(
        ptest_declarator_name(
            decl_at(&fx, 99)->as.init_decls[0].declarator),
        "v099");
    parser_fixture_release(&fx);
}

/* 50-term additive chain parses with ADD at the root. */
static void long_additive_chain(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    stress_build(src, sizeof(src), "int x = a", "+a", 50, ";");
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        int depth = 0;
        while (e->kind == EXPR_KIND_BINARY &&
            e->as.binary.kind == BINARY_KIND_ADD) {
            e = e->as.binary.lhs;
            depth++;
        }
        assert_int_equal(depth, 50);
        assert_int_equal(e->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

/* switch with 20 case clauses: all 20 CASE items survive. */
static void switch_many_cases(void **state) {
    static char src[STRESS_BUF];
    size_t off;
    parser_fixture_t fx;
    strcpy(src, "int f(int a){ switch(a){");
    off = strlen(src);
    for (int i = 0; i < 20; i++)
        off += (size_t)snprintf(src + off, sizeof(src) - off,
            "case %d: a+=%d; ", i, i);
    strcat(src, "} return 0; }");
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        stmt_t *sw = &items[0].as.stmt;
        assert_int_equal(sw->kind, STMT_KIND_SWITCH);
        assert_int_equal(
            (int)sw->as.switch_stmt.on->as.block_stmt.nblocks, 20);
        {
            block_item_t *cit =
                sw->as.switch_stmt.on->as.block_stmt.blocks;
            for (int i = 0; i < 20; i++)
                assert_int_equal(cit[i].as.stmt.kind, STMT_KIND_CASE);
        }
    }
    parser_fixture_release(&fx);
}

/* 200-character string literal keeps its full length. */
static void long_string_literal(void **state) {
    static char src[STRESS_BUF];
    parser_fixture_t fx;
    stress_build(src, sizeof(src), "const char *s = \"", "x", 200,
        "\";");
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_LITERAL);
        assert_int_equal(e->as.literal.as.str.len, 200);
    }
    parser_fixture_release(&fx);
}

/* mixed large TU: struct, 3-D array init, function with loop+switch. */
static void mixed_large_translation_unit(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "struct SP { int x; int y; }; "
        "int g[2][3] = {{1,2,3},{4,5,6}}; "
        "int f(int n){ int i; int t; t = 0; "
        "for (i=0;i<n;i=i+1){ switch(i){ case 0: t=t+1; default: t=t+2; } } "
        "return t; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 3);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(deep_parenthesized_grouping),
        cmocka_unit_test(long_unary_chain),
        cmocka_unit_test(four_dimensional_array),
        cmocka_unit_test(deeply_nested_blocks),
        cmocka_unit_test(hundred_declarations),
        cmocka_unit_test(long_additive_chain),
        cmocka_unit_test(switch_many_cases),
        cmocka_unit_test(long_string_literal),
        cmocka_unit_test(mixed_large_translation_unit),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
