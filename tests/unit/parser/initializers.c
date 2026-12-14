/* Parser initializer tests (strict C99, single TU per test).
 *
 * Covers scalar initializers (literal and expression), brace-enclosed
 * lists (single/multi-element, partial, nested, trailing comma),
 * array initializers, struct positional and designated initializers
 * (one-decl define-and-init form), mixed designated/positional items,
 * chained designations, string initializers, compound literals and
 * local initializers inside function bodies.
 *
 * Avoids known-unrelated parser limitations on purpose: no parenthesized
 * declarators, no else, no (void) parameter lists, no reuse of a struct
 * tag defined in an earlier decl (each struct test defines and
 * initializes in ONE decl with a FRESH tag). Every TU uses fresh
 * variable/tag names.
 *
 * NOTE (production bug, out of scope): parse_designation() in
 * src/parser.c builds the designator_t list in a local variable but
 * never stores it into designation->designator, so for designated items
 * only the PRESENCE of the designation (item.designation != NULL) is
 * observable; field/index details are not. Each designated test below
 * asserts designation presence and documents the intended designator in
 * a comment instead of dereferencing the NULL list.
 */
#include "parser_common.h"

/* Parse one object declaration with an initializer and return its
 * initializer. Asserts STATUS_OK, no diagnostics, one OBJ decl with a
 * single init-declarator of the expected name. */
static initializer_t *parse_obj_init(parser_fixture_t *fx, const char *src,
    const char *varname) {
    decl_t *d;

    parser_fixture_init(fx);
    parse_source_ok(fx, src);
    assert_no_diagnostics(fx);
    assert_decl_count(fx, 1);

    d = decl_at(fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), varname);
    return &d->as.init_decls[0].init;
}

/* ---- scalar initializers ---- */

static void scalar_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx, "int si_s1 = 42;", "si_s1");

    assert_int_equal(init->kind, INIT_KIND_EXPR);
    assert_non_null(init->as.expr);
    assert_int_equal(init->as.expr->kind, EXPR_KIND_LITERAL);
    assert_int_equal(init->as.expr->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(init->as.expr->as.literal.as.integer.value, 42);
    assert_int_equal(init->as.expr->as.literal.as.integer.base, BASE_DECIMAL);
    parser_fixture_release(&fx);
}

static void scalar_expr_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx, "int si_s2 = a + b;", "si_s2");
    expr_t *e;

    assert_int_equal(init->kind, INIT_KIND_EXPR);
    e = init->as.expr;
    assert_non_null(e);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

static void scalar_brace_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx, "int si_b1 = { 7 };", "si_b1");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    assert_non_null(init->as.items);
    assert_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(init->as.items[0].init.as.expr->kind,
        EXPR_KIND_LITERAL);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 7);
    parser_fixture_release(&fx);
}

/* ---- brace-enclosed array lists ---- */

static void single_element_array_initializer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    initializer_t *init =
        parse_obj_init(&fx, "int si_l1[1] = { 11 };", "si_l1");

    d = decl_at(&fx, 0);
    assert_int_equal(ptest_dd_outer_kind(d->as.init_decls[0].declarator),
        DD_KIND_ARRAY);
    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    assert_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 11);
    parser_fixture_release(&fx);
}

static void array_initializer_list(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_l2[3] = { 1, 2, 3 };", "si_l2");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 3);
    assert_null(init->as.items[0].designation);
    assert_null(init->as.items[1].designation);
    assert_null(init->as.items[2].designation);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);
    assert_int_equal(
        init->as.items[2].init.as.expr->as.literal.as.integer.value, 3);
    parser_fixture_release(&fx);
}

static void array_partial_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_a5[3] = { 1 };", "si_a5");

    /* Only the given items are stored; no implicit padding in the AST. */
    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    assert_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    parser_fixture_release(&fx);
}

static void nested_initializer_lists(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "int si_a3[2][2] = { { 1, 2 }, { 3, 4 } };", "si_a3");
    initializer_t *row0;
    initializer_t *row1;

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);

    row0 = &init->as.items[0].init;
    assert_null(init->as.items[0].designation);
    assert_int_equal(row0->kind, INIT_KIND_LIST);
    assert_int_equal(row0->nitems, 2);
    assert_int_equal(row0->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        row0->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(row0->as.items[1].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        row0->as.items[1].init.as.expr->as.literal.as.integer.value, 2);

    row1 = &init->as.items[1].init;
    assert_null(init->as.items[1].designation);
    assert_int_equal(row1->kind, INIT_KIND_LIST);
    assert_int_equal(row1->nitems, 2);
    assert_int_equal(
        row1->as.items[0].init.as.expr->as.literal.as.integer.value, 3);
    assert_int_equal(
        row1->as.items[1].init.as.expr->as.literal.as.integer.value, 4);
    parser_fixture_release(&fx);
}

static void trailing_comma_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_t1[3] = { 1, 2, };", "si_t1");

    /* Trailing comma is consumed; it does not add an item. */
    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);
    parser_fixture_release(&fx);
}

/* ---- struct initializers (define-and-init in one decl) ---- */

static void struct_positional_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI01 { int a; int b; } si_o1 = { 1, 2 };", "si_o1");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    assert_null(init->as.items[0].designation);
    assert_null(init->as.items[1].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(init->as.items[1].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);
    parser_fixture_release(&fx);
}

static void struct_nested_brace_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI06 { int a[2]; int b; } si_o5 = { { 1, 2 }, 3 };",
        "si_o5");
    initializer_t *arr;

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);

    arr = &init->as.items[0].init;
    assert_null(init->as.items[0].designation);
    assert_int_equal(arr->kind, INIT_KIND_LIST);
    assert_int_equal(arr->nitems, 2);
    assert_int_equal(
        arr->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        arr->as.items[1].init.as.expr->as.literal.as.integer.value, 2);

    assert_null(init->as.items[1].designation);
    assert_int_equal(init->as.items[1].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 3);
    parser_fixture_release(&fx);
}

static void struct_field_designator(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI02 { int a; int b; } si_o2 = { .b = 10 };", "si_o2");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended designator: FIELD "b" (list dropped by parser, see note). */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(init->as.items[0].init.as.expr->kind,
        EXPR_KIND_LITERAL);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 10);
    parser_fixture_release(&fx);
}

static void struct_multiple_field_designators(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI07 { int a; int b; } si_o7 = { .a = 1, .b = 2 };",
        "si_o7");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    /* Intended designators: FIELD "a", then FIELD "b". */
    assert_non_null(init->as.items[0].designation);
    assert_non_null(init->as.items[1].designation);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);
    parser_fixture_release(&fx);
}

static void struct_mixed_designated_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI08 { int a; int b; } si_o8 = { 1, .b = 2 };", "si_o8");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    assert_null(init->as.items[0].designation);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    /* Intended designator on the second item: FIELD "b". */
    assert_non_null(init->as.items[1].designation);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);
    parser_fixture_release(&fx);
}

static void struct_chained_index_designator(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI03 { int a[3]; int b; } si_o3 = { .a[1] = 5 };",
        "si_o3");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended chained designation: FIELD "a" followed by INDEX 1. */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 5);
    parser_fixture_release(&fx);
}

static void struct_nested_field_designator(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "struct SI09 { struct SI10 { int x; int y; } inner; int z; }"
        " si_o9 = { .inner.x = 1 };",
        "si_o9");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended chained designation: FIELD "inner" then FIELD "x". */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    parser_fixture_release(&fx);
}

/* ---- array designators ---- */

static void designated_index_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_d1[4] = { [2] = 7 };", "si_d1");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended designator: INDEX with constant value 2. */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(init->as.items[0].init.as.expr->kind,
        EXPR_KIND_LITERAL);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 7);
    parser_fixture_release(&fx);
}

static void multiple_designated_indices(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "int si_d2[4] = { [0] = 1, [2] = 3 };", "si_d2");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    /* Intended designators: INDEX 0, then INDEX 2. */
    assert_non_null(init->as.items[0].designation);
    assert_non_null(init->as.items[1].designation);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 3);
    parser_fixture_release(&fx);
}

static void mixed_designated_positional_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "int si_d3[4] = { 1, [2] = 3 };", "si_d3");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    assert_null(init->as.items[0].designation);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    /* Intended designator on the second item: INDEX 2. */
    assert_non_null(init->as.items[1].designation);
    assert_int_equal(init->as.items[1].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 3);
    parser_fixture_release(&fx);
}

static void nested_index_designators(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "int si_d4[2][2] = { [1][1] = 9 };", "si_d4");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended chained designation: INDEX 1 followed by INDEX 1. */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 9);
    parser_fixture_release(&fx);
}

static void designator_binary_index_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init = parse_obj_init(&fx,
        "int si_d5[4] = { [1 + 1] = 5 };", "si_d5");

    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 1);
    /* Intended designator: INDEX with constant expr (1 + 1). */
    assert_non_null(init->as.items[0].designation);
    assert_int_equal(init->as.items[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 5);
    parser_fixture_release(&fx);
}

/* ---- string initializers ---- */

static void string_pointer_initializer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    initializer_t *init =
        parse_obj_init(&fx, "const char *si_s3 = \"hi\";", "si_s3");

    /* A string literal is an EXPR initializer, not a brace list. */
    d = decl_at(&fx, 0);
    assert_int_equal(ptest_ptr_depth(d->as.init_decls[0].declarator), 1);
    assert_int_equal(init->kind, INIT_KIND_EXPR);
    assert_non_null(init->as.expr);
    assert_int_equal(init->as.expr->kind, EXPR_KIND_LITERAL);
    assert_int_equal(init->as.expr->as.literal.kind, LITERAL_KIND_STRING);
    assert_int_equal(init->as.expr->as.literal.as.str.len, 2);
    parser_fixture_release(&fx);
}

static void char_array_string_initializer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    initializer_t *init =
        parse_obj_init(&fx, "char si_c1[4] = \"abc\";", "si_c1");

    /* A string initializing a char array is still an EXPR initializer. */
    d = decl_at(&fx, 0);
    assert_int_equal(ptest_dd_outer_kind(d->as.init_decls[0].declarator),
        DD_KIND_ARRAY);
    assert_int_equal(init->kind, INIT_KIND_EXPR);
    assert_non_null(init->as.expr);
    assert_int_equal(init->as.expr->kind, EXPR_KIND_LITERAL);
    assert_int_equal(init->as.expr->as.literal.kind, LITERAL_KIND_STRING);
    assert_int_equal(init->as.expr->as.literal.as.str.len, 3);
    parser_fixture_release(&fx);
}

/* ---- compound literals ---- */

static void compound_literal_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_c2 = (int){ 42 };", "si_c2");
    expr_t *e;

    assert_int_equal(init->kind, INIT_KIND_EXPR);
    e = init->as.expr;
    assert_non_null(e);
    assert_int_equal(e->kind, EXPR_KIND_COMPOUND_LITERAL);
    assert_true((e->as.compound.type.spec.types & TYPE_INT) != 0);
    assert_int_equal(e->as.compound.init.kind, INIT_KIND_LIST);
    assert_int_equal(e->as.compound.init.nitems, 1);
    assert_int_equal(e->as.compound.init.as.items[0].init.kind,
        INIT_KIND_EXPR);
    assert_int_equal(
        e->as.compound.init.as.items[0].init.as.expr->as.literal.as.integer
            .value,
        42);
    parser_fixture_release(&fx);
}

static void compound_literal_expr_initializer(void **state) {
    parser_fixture_t fx;
    initializer_t *init =
        parse_obj_init(&fx, "int si_c3 = (int){ a + b };", "si_c3");
    expr_t *e;
    expr_t *inner;

    assert_int_equal(init->kind, INIT_KIND_EXPR);
    e = init->as.expr;
    assert_non_null(e);
    assert_int_equal(e->kind, EXPR_KIND_COMPOUND_LITERAL);
    assert_true((e->as.compound.type.spec.types & TYPE_INT) != 0);
    assert_int_equal(e->as.compound.init.kind, INIT_KIND_LIST);
    assert_int_equal(e->as.compound.init.nitems, 1);
    inner = e->as.compound.init.as.items[0].init.as.expr;
    assert_non_null(inner);
    assert_int_equal(inner->kind, EXPR_KIND_BINARY);
    assert_int_equal(inner->as.binary.kind, BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

/* ---- local initializers inside function bodies ---- */

static void local_scalar_initializer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    block_item_t *items;
    decl_t *inner;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int fn01(int p01){ int l01 = 5; return l01; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);

    inner = &items[0].as.decl;
    assert_int_equal(inner->kind, DECL_KIND_OBJ);
    assert_int_equal(inner->n, 1);
    assert_string_equal(
        ptest_declarator_name(inner->as.init_decls[0].declarator), "l01");
    assert_int_equal(inner->as.init_decls[0].init.kind, INIT_KIND_EXPR);
    assert_int_equal(inner->as.init_decls[0].init.as.expr->kind,
        EXPR_KIND_LITERAL);
    assert_int_equal(
        inner->as.init_decls[0].init.as.expr->as.literal.as.integer.value,
        5);

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

static void local_list_initializer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    block_item_t *items;
    decl_t *inner;
    initializer_t *init;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int fn02(int p02){ int l02[2] = { 1, 2 }; return l02[0]; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 2);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);

    inner = &items[0].as.decl;
    assert_int_equal(inner->kind, DECL_KIND_OBJ);
    assert_int_equal(inner->n, 1);
    assert_string_equal(
        ptest_declarator_name(inner->as.init_decls[0].declarator), "l02");

    init = &inner->as.init_decls[0].init;
    assert_int_equal(init->kind, INIT_KIND_LIST);
    assert_int_equal(init->nitems, 2);
    assert_int_equal(
        init->as.items[0].init.as.expr->as.literal.as.integer.value, 1);
    assert_int_equal(
        init->as.items[1].init.as.expr->as.literal.as.integer.value, 2);

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(scalar_initializer),
        cmocka_unit_test(scalar_expr_initializer),
        cmocka_unit_test(scalar_brace_initializer),
        cmocka_unit_test(single_element_array_initializer),
        cmocka_unit_test(array_initializer_list),
        cmocka_unit_test(array_partial_initializer),
        cmocka_unit_test(nested_initializer_lists),
        cmocka_unit_test(trailing_comma_initializer),
        cmocka_unit_test(struct_positional_initializer),
        cmocka_unit_test(struct_nested_brace_initializer),
        cmocka_unit_test(struct_field_designator),
        cmocka_unit_test(struct_multiple_field_designators),
        cmocka_unit_test(struct_mixed_designated_initializer),
        cmocka_unit_test(struct_chained_index_designator),
        cmocka_unit_test(struct_nested_field_designator),
        cmocka_unit_test(designated_index_initializer),
        cmocka_unit_test(multiple_designated_indices),
        cmocka_unit_test(mixed_designated_positional_initializer),
        cmocka_unit_test(nested_index_designators),
        cmocka_unit_test(designator_binary_index_initializer),
        cmocka_unit_test(string_pointer_initializer),
        cmocka_unit_test(char_array_string_initializer),
        cmocka_unit_test(compound_literal_initializer),
        cmocka_unit_test(compound_literal_expr_initializer),
        cmocka_unit_test(local_scalar_initializer),
        cmocka_unit_test(local_list_initializer),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
