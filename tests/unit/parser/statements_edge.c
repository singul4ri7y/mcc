/* Parser statement edge tests (strict C99, single TU per test).
 *
 * Covers statement shapes the main statements.c file misses: constant and
 * character case labels, chained/default-only case structure, nested if
 * without else, non-block switch bodies, empty loop/label bodies, comma
 * clauses in for headers, and comma return values. All inputs were probed
 * to parse STATUS_OK with zero diagnostics.
 *
 * Inputs avoid known-unrelated parser limits: no parenthesized declarators,
 * no else, no (void) parameter lists, no reused struct tags.
 */
#include "parser_common.h"

/* case with a constant-expression label: `case 1+2:` keeps BINARY ADD. */
static void case_constant_expression_label(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ switch(a){ case 1+2: break; } return 0; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 2);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
        {
            stmt_t *sw = &items[0].as.stmt;
            assert_int_equal(sw->as.switch_stmt.on->kind, STMT_KIND_BLOCK);
            assert_int_equal(
                (int)sw->as.switch_stmt.on->as.block_stmt.nblocks, 1);
            {
                block_item_t *cit =
                    sw->as.switch_stmt.on->as.block_stmt.blocks;
                assert_int_equal(cit[0].as.stmt.kind, STMT_KIND_CASE);
                assert_non_null(cit[0].as.stmt.as.case_stmt.expr);
                assert_int_equal(
                    cit[0].as.stmt.as.case_stmt.expr->kind,
                    EXPR_KIND_BINARY);
                assert_int_equal(
                    (int)cit[0].as.stmt.as.case_stmt.expr->as.binary.kind,
                    BINARY_KIND_ADD);
                assert_int_equal(
                    cit[0].as.stmt.as.case_stmt.stmt->kind,
                    STMT_KIND_BREAK);
            }
        }
    }
    parser_fixture_release(&fx);
}

/* case with a character literal label: `case 'a':` keeps CHAR 97. */
static void case_char_label(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ switch(a){ case 'a': break; } return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        ptest_block_items(body, &n);
        assert_int_equal((int)n, 2);
        {
            stmt_t *sw = &ptest_block_items(body, NULL)[0].as.stmt;
            block_item_t *cit =
                sw->as.switch_stmt.on->as.block_stmt.blocks;
            expr_t *label = cit[0].as.stmt.as.case_stmt.expr;
            assert_int_equal(label->kind, EXPR_KIND_LITERAL);
            assert_int_equal((int)label->as.literal.kind,
                LITERAL_KIND_CHAR);
            assert_int_equal(label->as.literal.as.ch.value, 97);
        }
    }
    parser_fixture_release(&fx);
}

/* chained case labels: `case 1: case 2: break;` nests CASE in CASE. */
static void chained_case_labels(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ switch(a){ case 1: case 2: break; } return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        stmt_t *sw = &items[0].as.stmt;
        assert_int_equal(
            (int)sw->as.switch_stmt.on->as.block_stmt.nblocks, 1);
        {
            block_item_t *cit =
                sw->as.switch_stmt.on->as.block_stmt.blocks;
            assert_int_equal(cit[0].as.stmt.kind, STMT_KIND_CASE);
            assert_int_equal(
                cit[0].as.stmt.as.case_stmt.stmt->kind, STMT_KIND_CASE);
            assert_int_equal(
                cit[0].as.stmt.as.case_stmt.stmt->as.case_stmt.stmt->kind,
                STMT_KIND_BREAK);
        }
    }
    parser_fixture_release(&fx);
}

/* switch with only a default clause. */
static void default_only_switch(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ switch(a){ default: a=1; } return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        stmt_t *sw = &items[0].as.stmt;
        assert_int_equal(
            (int)sw->as.switch_stmt.on->as.block_stmt.nblocks, 1);
        {
            block_item_t *cit =
                sw->as.switch_stmt.on->as.block_stmt.blocks;
            assert_int_equal(cit[0].as.stmt.kind, STMT_KIND_DEFAULT);
            assert_int_equal(
                cit[0].as.stmt.as.default_stmt->kind, STMT_KIND_EXPR);
        }
    }
    parser_fixture_release(&fx);
}

/* default clause before a case clause: both block items survive. */
static void default_before_case(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ switch(a){ default: a=1; case 1: a=2; } "
        "return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        stmt_t *sw = &items[0].as.stmt;
        assert_int_equal(
            (int)sw->as.switch_stmt.on->as.block_stmt.nblocks, 2);
        {
            block_item_t *cit =
                sw->as.switch_stmt.on->as.block_stmt.blocks;
            assert_int_equal(cit[0].as.stmt.kind, STMT_KIND_DEFAULT);
            assert_int_equal(cit[1].as.stmt.kind, STMT_KIND_CASE);
        }
    }
    parser_fixture_release(&fx);
}

/* nested if without else: outer then is the inner if, else stays NULL. */
static void nested_if_without_else(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ if (a) if (a) a=1; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
        assert_int_equal(
            items[0].as.stmt.as.if_stmt.then->kind, STMT_KIND_IF);
        assert_null(items[0].as.stmt.as.if_stmt.else_then);
        assert_int_equal(
            items[0].as.stmt.as.if_stmt.then->as.if_stmt.then->kind,
            STMT_KIND_EXPR);
    }
    parser_fixture_release(&fx);
}

/* switch with a non-block body: the governed statement is EXPR. */
static void switch_with_nonblock_body(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ switch(a) a = 1; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
        assert_int_equal(
            items[0].as.stmt.as.switch_stmt.on->kind, STMT_KIND_EXPR);
    }
    parser_fixture_release(&fx);
}

/* while with an empty-statement body. */
static void while_with_empty_body(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ while (a) ; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        assert_int_equal(
            items[0].as.stmt.as.while_stmt.loop->kind, STMT_KIND_EMPTY);
    }
    parser_fixture_release(&fx);
}

/* for with an empty-statement body keeps the desugar shape
 * (outer [init, WHILE], inner [body, step]). */
static void for_with_empty_body(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ int i; for (i=0;i<3;i++) ; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        stmt_t *s = &items[1].as.stmt;
        assert_int_equal(s->kind, STMT_KIND_FOR);
        assert_int_equal((int)s->as.block_stmt.nblocks, 2);
        {
            block_item_t *outer = s->as.block_stmt.blocks;
            assert_int_equal(outer[0].as.stmt.kind, STMT_KIND_EXPR);
            assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
            {
                stmt_t *w = &outer[1].as.stmt;
                assert_int_equal(
                    (int)w->as.while_stmt.loop->as.block_stmt.nblocks, 2);
                {
                    block_item_t *inner =
                        w->as.while_stmt.loop->as.block_stmt.blocks;
                    assert_int_equal(inner[0].as.stmt.kind,
                        STMT_KIND_EMPTY);
                    assert_int_equal(inner[1].as.stmt.kind,
                        STMT_KIND_EXPR);
                    assert_non_null(inner[1].as.stmt.as.expr);
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

/* do-while with an empty-statement body. */
static void do_while_with_empty_body(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ do ; while (a); return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_DO_WHILE);
        assert_int_equal(
            items[0].as.stmt.as.do_while.loop->kind, STMT_KIND_EMPTY);
        assert_non_null(items[0].as.stmt.as.do_while.cond);
    }
    parser_fixture_release(&fx);
}

/* label on an empty statement. */
static void labeled_empty_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ LE1: ; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_LABEL);
        assert_string_equal(items[0].as.stmt.as.label.name, "LE1");
        assert_int_equal(
            items[0].as.stmt.as.label.stmt->kind, STMT_KIND_EMPTY);
    }
    parser_fixture_release(&fx);
}

/* comma expressions in for init and step clauses. */
static void for_header_comma_clauses(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ int i; int j; "
        "for (i=0, j=1; i<3; i++, j++) a=i; return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 4);
        {
            stmt_t *s = &items[2].as.stmt;
            assert_int_equal(s->kind, STMT_KIND_FOR);
            assert_int_equal((int)s->as.block_stmt.nblocks, 2);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_non_null(outer[0].as.stmt.as.expr);
                assert_int_equal(
                    outer[0].as.stmt.as.expr->kind, EXPR_KIND_COMMA);
                assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[1].as.stmt;
                    block_item_t *inner =
                        w->as.while_stmt.loop->as.block_stmt.blocks;
                    assert_non_null(inner[1].as.stmt.as.expr);
                    assert_int_equal(
                        inner[1].as.stmt.as.expr->kind, EXPR_KIND_COMMA);
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

/* return with a comma expression keeps COMMA (not just the last term). */
static void return_comma_expression(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ return a, a; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
        assert_int_equal(
            items[0].as.stmt.as.return_stmt.expr->kind, EXPR_KIND_COMMA);
    }
    parser_fixture_release(&fx);
}

/* do-while keeps its condition expression. */
static void do_while_condition_kept(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ do a=1; while (a); return 0; }");
    assert_no_diagnostics(&fx);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_DO_WHILE);
        assert_int_equal(
            items[0].as.stmt.as.do_while.loop->kind, STMT_KIND_EXPR);
        assert_non_null(items[0].as.stmt.as.do_while.cond);
        assert_int_equal(
            items[0].as.stmt.as.do_while.cond->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(case_constant_expression_label),
        cmocka_unit_test(case_char_label),
        cmocka_unit_test(chained_case_labels),
        cmocka_unit_test(default_only_switch),
        cmocka_unit_test(default_before_case),
        cmocka_unit_test(nested_if_without_else),
        cmocka_unit_test(switch_with_nonblock_body),
        cmocka_unit_test(while_with_empty_body),
        cmocka_unit_test(for_with_empty_body),
        cmocka_unit_test(do_while_with_empty_body),
        cmocka_unit_test(labeled_empty_statement),
        cmocka_unit_test(for_header_comma_clauses),
        cmocka_unit_test(return_comma_expression),
        cmocka_unit_test(do_while_condition_kept),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
