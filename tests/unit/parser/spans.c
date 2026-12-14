#include "parser_common.h"

static int loc_le_spn(src_loc_t a, src_loc_t b) {
    int res = 0;
    if (a.row < b.row) {
        res = 1;
    }
    if (a.row == b.row) {
        if (a.col <= b.col) {
            res = 1;
        }
    }
    return res;
}

static int span_contains_spn(span_t *outer, span_t *inner) {
    int res = 0;
    if (loc_le_spn(outer->start, inner->start)) {
        if (loc_le_spn(inner->end, outer->end)) {
            res = 1;
        }
    }
    return res;
}

static void declaration_span_covers_source(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    span_t *s;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    s = span_at(&fx, (int)d->span);
    assert_int_equal((int)s->start.row, 1);
    assert_int_equal((int)s->start.col, 1);
    assert_int_equal((int)s->end.row, 1);
    assert_int_equal((int)s->end.col, 6);
    parser_fixture_release(&fx);
}

static void function_span_covers_body(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    span_t *ds;
    span_t *bs;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    body = ptest_func_body(&fx, 0);
    ds = span_at(&fx, (int)d->span);
    bs = span_at(&fx, (int)body->span);
    assert_int_equal((int)ds->start.row, 1);
    assert_int_equal((int)ds->start.col, 1);
    assert_int_equal((int)bs->start.row, 1);
    assert_int_equal((int)bs->start.col, 13);
    assert_int_equal((int)bs->end.row, 1);
    assert_int_equal((int)bs->end.col, 25);
    parser_fixture_release(&fx);
}

static void declarator_span_inside_decl_span(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    span_t *ds;
    span_t *qs;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    ds = span_at(&fx, (int)d->span);
    qs = span_at(&fx, d->as.init_decls[0].declarator->span);
    assert_true(span_contains_spn(ds, qs));
    assert_int_equal((int)ds->start.row, (int)qs->start.row);
    assert_int_equal((int)ds->end.row, (int)qs->end.row);
    parser_fixture_release(&fx);
}

static void expression_span_inside_decl_span(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    expr_t *e;
    span_t *ds;
    span_t *es;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a + b;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    ds = span_at(&fx, (int)d->span);
    es = span_at(&fx, (int)e->span);
    assert_true(span_contains_spn(ds, es));
    assert_true((int)ds->start.col < (int)es->start.col);
    assert_true((int)es->end.col < (int)ds->end.col);
    parser_fixture_release(&fx);
}

static void nested_expression_span_containment(void **state) {
    parser_fixture_t fx;
    expr_t *outer;
    expr_t *grp;
    expr_t *inner;
    span_t *os;
    span_t *gs;
    span_t *is;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = (a+b)*c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    outer = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(outer->kind, EXPR_KIND_BINARY);
    grp = outer->as.binary.lhs;
    assert_int_equal(grp->kind, EXPR_KIND_GROUP);
    inner = grp->as.grouping.inner;
    assert_int_equal(inner->kind, EXPR_KIND_BINARY);
    os = span_at(&fx, (int)outer->span);
    gs = span_at(&fx, (int)grp->span);
    is = span_at(&fx, (int)inner->span);
    assert_true(span_contains_spn(os, gs));
    assert_true(span_contains_spn(gs, is));
    parser_fixture_release(&fx);
}

static void multiline_second_decl_starts_row_two(void **state) {
    parser_fixture_t fx;
    decl_t *d1;
    span_t *s1;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x;\nint y;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    d1 = decl_at(&fx, 1);
    s1 = span_at(&fx, (int)d1->span);
    assert_int_equal((int)s1->start.row, 2);
    assert_int_equal((int)s1->start.col, 1);
    assert_int_equal((int)s1->end.row, 2);
    assert_int_equal((int)s1->end.col, 6);
    parser_fixture_release(&fx);
}

static void block_span_contains_statements(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t n = 0;
    span_t *bs;
    span_t *s0;
    span_t *s1;
    span_t *s2;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ int x; x = 1; return x; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &n);
    assert_int_equal((int)n, 3);
    bs = span_at(&fx, (int)body->span);
    s0 = span_at(&fx, (int)items[0].as.decl.span);
    s1 = span_at(&fx, (int)items[1].as.stmt.span);
    s2 = span_at(&fx, (int)items[2].as.stmt.span);
    assert_true(span_contains_spn(bs, s0));
    assert_true(span_contains_spn(bs, s1));
    assert_true(span_contains_spn(bs, s2));
    parser_fixture_release(&fx);
}

static void initializer_list_span_inside_decl(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    span_t *ds;
    span_t *ls;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int a[3] = {1,2,3};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_LIST);
    assert_int_equal((int)d->as.init_decls[0].init.nitems, 3);
    ds = span_at(&fx, (int)d->span);
    ls = span_at(&fx, (int)d->as.init_decls[0].init.span);
    assert_true(span_contains_spn(ds, ls));
    assert_int_equal((int)ls->start.row, 1);
    assert_int_equal((int)ls->end.row, 1);
    parser_fixture_release(&fx);
}

static void designator_span_inside_init(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    initializer_t *init;
    init_item_t *item;
    span_t *ls;
    span_t *gs;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int a[5] = {[2] = 10};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    d = decl_at(&fx, 0);
    init = &d->as.init_decls[0].init;
    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal((int)init->nitems, 1);
    item = &init->as.items[0];
    assert_non_null(item->designation);
    ls = span_at(&fx, (int)init->span);
    gs = span_at(&fx, item->designation->span);
    assert_true(span_contains_spn(ls, gs));
    assert_int_equal((int)gs->start.col, 13);
    assert_int_equal((int)gs->end.col, 17);
    parser_fixture_release(&fx);
}

static void return_stmt_span_inside_body(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t n = 0;
    span_t *bs;
    span_t *rs;
    span_t *es;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &n);
    assert_int_equal((int)n, 1);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
    bs = span_at(&fx, (int)body->span);
    rs = span_at(&fx, (int)items[0].as.stmt.span);
    es = span_at(&fx, (int)items[0].as.stmt.as.return_stmt.expr->span);
    assert_true(span_contains_spn(bs, rs));
    assert_true(span_contains_spn(rs, es));
    parser_fixture_release(&fx);
}

static void multiline_function_body_span_rows(void **state) {
    parser_fixture_t fx;
    stmt_t *body;
    block_item_t *items;
    size_t n = 0;
    span_t *bs;
    span_t *rs;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){\n return a;\n}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &n);
    assert_int_equal((int)n, 1);
    bs = span_at(&fx, (int)body->span);
    rs = span_at(&fx, (int)items[0].as.stmt.span);
    assert_int_equal((int)bs->start.row, 1);
    assert_int_equal((int)bs->end.row, 3);
    assert_int_equal((int)rs->start.row, 2);
    assert_true(span_contains_spn(bs, rs));
    parser_fixture_release(&fx);
}

int main(int argc, char **argv) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(declaration_span_covers_source),
        cmocka_unit_test(function_span_covers_body),
        cmocka_unit_test(declarator_span_inside_decl_span),
        cmocka_unit_test(expression_span_inside_decl_span),
        cmocka_unit_test(nested_expression_span_containment),
        cmocka_unit_test(multiline_second_decl_starts_row_two),
        cmocka_unit_test(block_span_contains_statements),
        cmocka_unit_test(initializer_list_span_inside_decl),
        cmocka_unit_test(designator_span_inside_init),
        cmocka_unit_test(return_stmt_span_inside_body),
        cmocka_unit_test(multiline_function_body_span_rows),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
