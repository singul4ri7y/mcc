#include "parser_common.h"

static void test_empty_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ ; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_EMPTY);
    }
    parser_fixture_release(&fx);
}

static void test_expr_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ x = 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_EXPR);
        assert_non_null(items[0].as.stmt.as.expr);
        assert_int_equal(items[0].as.stmt.as.expr->kind, EXPR_KIND_ASSIGN);
    }
    parser_fixture_release(&fx);
}

static void test_block_empty(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ {} }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_BLOCK);
        assert_int_equal((int)items[0].as.stmt.as.block_stmt.nblocks, 0);
    }
    parser_fixture_release(&fx);
}

static void test_block_ordering(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ { x = 1; return 0; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_BLOCK);
        {
            stmt_t *inner = &items[0].as.stmt;
            size_t m = 0;
            block_item_t *in = ptest_block_items(inner, &m);
            assert_int_equal((int)m, 2);
            assert_int_equal(in[0].kind, BLOCK_ITEM_KIND_STMT);
            assert_int_equal(in[0].as.stmt.kind, STMT_KIND_EXPR);
            assert_non_null(in[0].as.stmt.as.expr);
            assert_int_equal(in[1].kind, BLOCK_ITEM_KIND_STMT);
            assert_int_equal(in[1].as.stmt.kind, STMT_KIND_RETURN);
            assert_non_null(in[1].as.stmt.as.return_stmt.expr);
        }
    }
    parser_fixture_release(&fx);
}

static void test_block_item_mixed_decl_stmt(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ int x; x = 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 2);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
        assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[1].as.stmt.kind, STMT_KIND_EXPR);
        assert_non_null(items[1].as.stmt.as.expr);
    }
    parser_fixture_release(&fx);
}

static void test_block_item_multiple_stmts(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ x = 1; y = 2; return x; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 3);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_EXPR);
        assert_int_equal(items[1].as.stmt.kind, STMT_KIND_EXPR);
        assert_int_equal(items[2].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.expr);
        assert_non_null(items[1].as.stmt.as.expr);
        assert_non_null(items[2].as.stmt.as.return_stmt.expr);
    }
    parser_fixture_release(&fx);
}

static void test_if_without_else(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ if (x) return 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.if_stmt.cond);
            assert_non_null(s->as.if_stmt.then);
            assert_null(s->as.if_stmt.else_then);
            assert_int_equal(s->as.if_stmt.then->kind, STMT_KIND_RETURN);
        }
    }
    parser_fixture_release(&fx);
}

static void test_if_with_block_then(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ if (x) { return 1; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.if_stmt.cond);
            assert_non_null(s->as.if_stmt.then);
            assert_null(s->as.if_stmt.else_then);
            assert_int_equal(s->as.if_stmt.then->kind, STMT_KIND_BLOCK);
            assert_int_equal((int)s->as.if_stmt.then->as.block_stmt.nblocks, 1);
            assert_int_equal(
                s->as.if_stmt.then->as.block_stmt.blocks[0].as.stmt.kind,
                STMT_KIND_RETURN);
        }
    }
    parser_fixture_release(&fx);
}

static void test_while_loop(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ while (x) return 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.while_stmt.cond);
            assert_non_null(s->as.while_stmt.loop);
            assert_int_equal(s->as.while_stmt.loop->kind, STMT_KIND_RETURN);
        }
    }
    parser_fixture_release(&fx);
}

static void test_while_with_block(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ while (x) { x = 1; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.while_stmt.cond);
            assert_non_null(s->as.while_stmt.loop);
            assert_int_equal(s->as.while_stmt.loop->kind, STMT_KIND_BLOCK);
            assert_int_equal(
                (int)s->as.while_stmt.loop->as.block_stmt.nblocks, 1);
            assert_int_equal(
                s->as.while_stmt.loop->as.block_stmt.blocks[0].as.stmt.kind,
                STMT_KIND_EXPR);
        }
    }
    parser_fixture_release(&fx);
}

static void test_do_while(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ do x = 1; while (x); }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_DO_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.do_while.loop);
            assert_non_null(s->as.do_while.cond);
            assert_int_equal(s->as.do_while.loop->kind, STMT_KIND_EXPR);
        }
    }
    parser_fixture_release(&fx);
}

static void test_do_while_with_block(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ do { x = 1; } while (x); }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_DO_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.do_while.loop);
            assert_non_null(s->as.do_while.cond);
            assert_int_equal(s->as.do_while.loop->kind, STMT_KIND_BLOCK);
        }
    }
    parser_fixture_release(&fx);
}

static void test_for_with_expression_init(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ for (i = 0; i < 10; i = i + 1) return 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_int_equal((int)s->as.block_stmt.nblocks, 2);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_int_equal(outer[0].kind, BLOCK_ITEM_KIND_STMT);
                assert_int_equal(outer[0].as.stmt.kind, STMT_KIND_EXPR);
                assert_non_null(outer[0].as.stmt.as.expr);
                assert_int_equal(outer[1].kind, BLOCK_ITEM_KIND_STMT);
                assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[1].as.stmt;
                    assert_non_null(w->as.while_stmt.cond);
                    assert_non_null(w->as.while_stmt.loop);
                    assert_int_equal(
                        w->as.while_stmt.loop->kind, STMT_KIND_BLOCK);
                    assert_int_equal(
                        (int)w->as.while_stmt.loop->as.block_stmt.nblocks, 2);
                    {
                        block_item_t *inner =
                            w->as.while_stmt.loop->as.block_stmt.blocks;
                        assert_int_equal(inner[0].as.stmt.kind,
                            STMT_KIND_RETURN);
                        assert_int_equal(inner[1].as.stmt.kind,
                            STMT_KIND_EXPR);
                        assert_non_null(inner[1].as.stmt.as.expr);
                    }
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_for_with_declaration(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(){ for (int i = 0; i < 10; i = i + 1) return 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_int_equal((int)s->as.block_stmt.nblocks, 2);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_int_equal(outer[0].kind, BLOCK_ITEM_KIND_DECL);
                assert_int_equal(outer[0].as.decl.kind, DECL_KIND_OBJ);
                assert_true(outer[0].as.decl.n == 1);
                assert_string_equal(
                    ptest_declarator_name(
                        outer[0].as.decl.as.init_decls[0].declarator), "i");
                assert_int_equal(outer[1].kind, BLOCK_ITEM_KIND_STMT);
                assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[1].as.stmt;
                    assert_non_null(w->as.while_stmt.cond);
                    assert_non_null(w->as.while_stmt.loop);
                    assert_int_equal(
                        (int)w->as.while_stmt.loop->as.block_stmt.nblocks, 2);
                    {
                        block_item_t *inner =
                            w->as.while_stmt.loop->as.block_stmt.blocks;
                        assert_int_equal(inner[0].as.stmt.kind,
                            STMT_KIND_RETURN);
                        assert_int_equal(inner[1].as.stmt.kind,
                            STMT_KIND_EXPR);
                    }
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_for_empty_clauses(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ for (;;) break; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_int_equal((int)s->as.block_stmt.nblocks, 1);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_int_equal(outer[0].kind, BLOCK_ITEM_KIND_STMT);
                assert_int_equal(outer[0].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[0].as.stmt;
                    assert_non_null(w->as.while_stmt.cond);
                    assert_non_null(w->as.while_stmt.loop);
                    assert_int_equal(
                        (int)w->as.while_stmt.loop->as.block_stmt.nblocks, 2);
                    {
                        block_item_t *inner =
                            w->as.while_stmt.loop->as.block_stmt.blocks;
                        assert_int_equal(inner[0].as.stmt.kind,
                            STMT_KIND_BREAK);
                        assert_int_equal(inner[1].as.stmt.kind,
                            STMT_KIND_INVALID);
                    }
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_for_missing_step(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ for (int i = 0; i < 10;) break; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_int_equal((int)s->as.block_stmt.nblocks, 2);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_int_equal(outer[0].kind, BLOCK_ITEM_KIND_DECL);
                assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[1].as.stmt;
                    assert_non_null(w->as.while_stmt.cond);
                    assert_non_null(w->as.while_stmt.loop);
                    {
                        block_item_t *inner =
                            w->as.while_stmt.loop->as.block_stmt.blocks;
                        assert_int_equal(inner[0].as.stmt.kind,
                            STMT_KIND_BREAK);
                        assert_int_equal(inner[1].as.stmt.kind,
                            STMT_KIND_INVALID);
                    }
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_goto_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ goto L; L: return 0; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 2);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_GOTO);
        assert_non_null(items[0].as.stmt.as.goto_stmt.label);
        assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[1].as.stmt.kind, STMT_KIND_LABEL);
        {
            stmt_t *lab = &items[1].as.stmt;
            assert_non_null(lab->as.label.name);
            assert_string_equal(lab->as.label.name, "L");
            assert_non_null(lab->as.label.stmt);
            assert_int_equal(lab->as.label.stmt->kind, STMT_KIND_RETURN);
        }
    }
    parser_fixture_release(&fx);
}

static void test_labeled_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ L: return 0; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_LABEL);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.label.name);
            assert_string_equal(s->as.label.name, "L");
            assert_non_null(s->as.label.stmt);
            assert_int_equal(s->as.label.stmt->kind, STMT_KIND_RETURN);
            assert_non_null(s->as.label.stmt->as.return_stmt.expr);
        }
    }
    parser_fixture_release(&fx);
}

static void test_continue_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ while (x) continue; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.while_stmt.cond);
            assert_non_null(s->as.while_stmt.loop);
            assert_int_equal(s->as.while_stmt.loop->kind, STMT_KIND_CONTINUE);
        }
    }
    parser_fixture_release(&fx);
}

static void test_break_statement(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ while (x) break; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.while_stmt.cond);
            assert_non_null(s->as.while_stmt.loop);
            assert_int_equal(s->as.while_stmt.loop->kind, STMT_KIND_BREAK);
        }
    }
    parser_fixture_release(&fx);
}

static void test_return_without_value(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ return; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_null(items[0].as.stmt.as.return_stmt.expr);
    }
    parser_fixture_release(&fx);
}

static void test_return_with_value(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ return 0; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
    }
    parser_fixture_release(&fx);
}

static void test_switch_single_case(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ switch (x) { case 1: return 1; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.switch_stmt.cond);
            assert_non_null(s->as.switch_stmt.on);
            assert_int_equal(s->as.switch_stmt.on->kind, STMT_KIND_BLOCK);
            assert_int_equal(
                (int)s->as.switch_stmt.on->as.block_stmt.nblocks, 1);
            {
                block_item_t *inner =
                    s->as.switch_stmt.on->as.block_stmt.blocks;
                assert_int_equal(inner[0].kind, BLOCK_ITEM_KIND_STMT);
                assert_int_equal(inner[0].as.stmt.kind, STMT_KIND_CASE);
                assert_non_null(inner[0].as.stmt.as.case_stmt.expr);
                assert_non_null(inner[0].as.stmt.as.case_stmt.stmt);
                assert_int_equal(inner[0].as.stmt.as.case_stmt.stmt->kind,
                    STMT_KIND_RETURN);
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_switch_with_case_default(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(){ switch (x) { case 1: return 1; default: return 0; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.switch_stmt.cond);
            assert_non_null(s->as.switch_stmt.on);
            assert_int_equal(s->as.switch_stmt.on->kind, STMT_KIND_BLOCK);
            assert_int_equal(
                (int)s->as.switch_stmt.on->as.block_stmt.nblocks, 2);
            {
                block_item_t *inner =
                    s->as.switch_stmt.on->as.block_stmt.blocks;
                assert_int_equal(inner[0].as.stmt.kind, STMT_KIND_CASE);
                assert_non_null(inner[0].as.stmt.as.case_stmt.expr);
                assert_non_null(inner[0].as.stmt.as.case_stmt.stmt);
                assert_int_equal(inner[0].as.stmt.as.case_stmt.stmt->kind,
                    STMT_KIND_RETURN);
                assert_int_equal(inner[1].as.stmt.kind, STMT_KIND_DEFAULT);
                assert_non_null(inner[1].as.stmt.as.default_stmt);
                assert_int_equal(inner[1].as.stmt.as.default_stmt->kind,
                    STMT_KIND_RETURN);
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_switch_with_two_cases(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(){ switch (x) { case 1: return 1; case 2: return 2; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_SWITCH);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_non_null(s->as.switch_stmt.on);
            assert_int_equal(
                (int)s->as.switch_stmt.on->as.block_stmt.nblocks, 2);
            {
                block_item_t *inner =
                    s->as.switch_stmt.on->as.block_stmt.blocks;
                assert_int_equal(inner[0].as.stmt.kind, STMT_KIND_CASE);
                assert_int_equal(inner[1].as.stmt.kind, STMT_KIND_CASE);
                assert_non_null(inner[0].as.stmt.as.case_stmt.expr);
                assert_non_null(inner[1].as.stmt.as.case_stmt.expr);
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_nested_if_in_while(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ while (x) if (y) return 1; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_WHILE);
        {
            stmt_t *w = &items[0].as.stmt;
            assert_non_null(w->as.while_stmt.cond);
            assert_non_null(w->as.while_stmt.loop);
            assert_int_equal(w->as.while_stmt.loop->kind, STMT_KIND_IF);
            assert_non_null(w->as.while_stmt.loop->as.if_stmt.cond);
            assert_non_null(w->as.while_stmt.loop->as.if_stmt.then);
            assert_null(w->as.while_stmt.loop->as.if_stmt.else_then);
        }
    }
    parser_fixture_release(&fx);
}

static void test_nested_while_in_block(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){ { while (x) return 1; } }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_BLOCK);
        {
            stmt_t *inner = &items[0].as.stmt;
            assert_int_equal((int)inner->as.block_stmt.nblocks, 1);
            assert_int_equal(inner->as.block_stmt.blocks[0].as.stmt.kind,
                STMT_KIND_WHILE);
            {
                stmt_t *w = &inner->as.block_stmt.blocks[0].as.stmt;
                assert_non_null(w->as.while_stmt.cond);
                assert_non_null(w->as.while_stmt.loop);
                assert_int_equal(w->as.while_stmt.loop->kind,
                    STMT_KIND_RETURN);
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_nested_while_in_for(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(){ for (int i = 0; i < 10; i = i + 1) while (x) break; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_FOR);
        {
            stmt_t *s = &items[0].as.stmt;
            assert_int_equal((int)s->as.block_stmt.nblocks, 2);
            {
                block_item_t *outer = s->as.block_stmt.blocks;
                assert_int_equal(outer[1].as.stmt.kind, STMT_KIND_WHILE);
                {
                    stmt_t *w = &outer[1].as.stmt;
                    assert_non_null(w->as.while_stmt.loop);
                    assert_int_equal(
                        (int)w->as.while_stmt.loop->as.block_stmt.nblocks, 2);
                    {
                        block_item_t *inner =
                            w->as.while_stmt.loop->as.block_stmt.blocks;
                        assert_int_equal(inner[0].as.stmt.kind,
                            STMT_KIND_WHILE);
                        assert_non_null(
                            inner[0].as.stmt.as.while_stmt.cond);
                        assert_int_equal(
                            inner[0].as.stmt.as.while_stmt.loop->kind,
                            STMT_KIND_BREAK);
                        assert_int_equal(inner[1].as.stmt.kind,
                            STMT_KIND_EXPR);
                    }
                }
            }
        }
    }
    parser_fixture_release(&fx);
}

static void test_block_ordering_complex(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(){ int a; if (x) return 1; while (y) break; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 3);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
        assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[1].as.stmt.kind, STMT_KIND_IF);
        assert_int_equal(items[2].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[2].as.stmt.kind, STMT_KIND_WHILE);
        assert_null(items[1].as.stmt.as.if_stmt.else_then);
        assert_non_null(items[2].as.stmt.as.while_stmt.cond);
    }
    parser_fixture_release(&fx);
}

static void test_func_with_param(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
        assert_int_equal(items[0].as.stmt.as.return_stmt.expr->kind,
            EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

int main() {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_empty_statement),
        cmocka_unit_test(test_expr_statement),
        cmocka_unit_test(test_block_empty),
        cmocka_unit_test(test_block_ordering),
        cmocka_unit_test(test_block_item_mixed_decl_stmt),
        cmocka_unit_test(test_block_item_multiple_stmts),
        cmocka_unit_test(test_if_without_else),
        cmocka_unit_test(test_if_with_block_then),
        cmocka_unit_test(test_while_loop),
        cmocka_unit_test(test_while_with_block),
        cmocka_unit_test(test_do_while),
        cmocka_unit_test(test_do_while_with_block),
        cmocka_unit_test(test_for_with_expression_init),
        cmocka_unit_test(test_for_with_declaration),
        cmocka_unit_test(test_for_empty_clauses),
        cmocka_unit_test(test_for_missing_step),
        cmocka_unit_test(test_goto_statement),
        cmocka_unit_test(test_labeled_statement),
        cmocka_unit_test(test_continue_statement),
        cmocka_unit_test(test_break_statement),
        cmocka_unit_test(test_return_without_value),
        cmocka_unit_test(test_return_with_value),
        cmocka_unit_test(test_switch_single_case),
        cmocka_unit_test(test_switch_with_case_default),
        cmocka_unit_test(test_switch_with_two_cases),
        cmocka_unit_test(test_nested_if_in_while),
        cmocka_unit_test(test_nested_while_in_block),
        cmocka_unit_test(test_nested_while_in_for),
        cmocka_unit_test(test_block_ordering_complex),
        cmocka_unit_test(test_func_with_param),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
