#include "parser_common.h"

/* Pratt precedence / associativity boundary tests.
 *
 * Each probe is wrapped as int x = <expr>; plus one declarator-list case.
 * Each test asserts root kind plus nested shape so a shifted level fails.
 */

static void binary_precedence_multiplication_over_addition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a + b * c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_non_null(e->as.binary.lhs);
    assert_non_null(e->as.binary.rhs);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_MUL);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_multiplication_before_addition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a * b + c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_MUL);
    assert_string_equal(e->as.binary.lhs->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.lhs->as.binary.rhs->as.ident, "b");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_addition_over_equality(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a + b == c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_EQ);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_ADD);
    assert_string_equal(e->as.binary.lhs->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.lhs->as.binary.rhs->as.ident, "b");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_relational_over_equality(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a == b < c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_EQ);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_LT);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_addition_over_shift(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a << b + c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SHL);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_ADD);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_equality_over_bitand(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a & b == c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITAND);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_EQ);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_bitand_over_bitxor(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a ^ b & c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITXOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_BITAND);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_bitxor_over_bitor(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a | b ^ c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_BITXOR);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_logand_over_logor_lhs(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a && b || c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LOGOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_LOGAND);
    assert_string_equal(e->as.binary.lhs->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.lhs->as.binary.rhs->as.ident, "b");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void binary_precedence_logand_over_logor_rhs(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a || b && c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LOGOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_LOGAND);
    assert_string_equal(e->as.binary.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.binary.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void conditional_basic(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a ? b : c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_COND);
    assert_int_equal(e->as.conditional.cond->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.cond->as.ident, "a");
    assert_int_equal(e->as.conditional.then->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.then->as.ident, "b");
    assert_int_equal(e->as.conditional.otherwise->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.otherwise->as.ident, "c");
    parser_fixture_release(&fx);
}

static void conditional_right_associative(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a ? b : c ? d : e;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_COND);
    assert_string_equal(e->as.conditional.cond->as.ident, "a");
    assert_string_equal(e->as.conditional.then->as.ident, "b");
    assert_int_equal(e->as.conditional.otherwise->kind, EXPR_KIND_COND);
    expr_t *inner = e->as.conditional.otherwise;
    assert_int_equal(inner->as.conditional.cond->kind, EXPR_KIND_IDENT);
    assert_string_equal(inner->as.conditional.cond->as.ident, "c");
    assert_string_equal(inner->as.conditional.then->as.ident, "d");
    assert_string_equal(inner->as.conditional.otherwise->as.ident, "e");
    parser_fixture_release(&fx);
}

static void conditional_binds_looser_than_logor(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a || b ? c : d;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_COND);
    assert_int_equal(e->as.conditional.cond->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.conditional.cond->as.binary.kind, BINARY_KIND_LOGOR);
    assert_string_equal(e->as.conditional.cond->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.conditional.cond->as.binary.rhs->as.ident, "b");
    assert_string_equal(e->as.conditional.then->as.ident, "c");
    assert_string_equal(e->as.conditional.otherwise->as.ident, "d");
    parser_fixture_release(&fx);
}

static void right_associative_assignment(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a = b = c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ASGN);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.assign.lhs->as.ident, "a");
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.rhs->as.assign.kind, ASSIGN_KIND_ASGN);
    assert_string_equal(e->as.assign.rhs->as.assign.lhs->as.ident, "b");
    assert_string_equal(e->as.assign.rhs->as.assign.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void compound_assignment_rhs_binds_tighter(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a += b * c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ADD);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.assign.lhs->as.ident, "a");
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.assign.rhs->as.binary.kind, BINARY_KIND_MUL);
    assert_string_equal(e->as.assign.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.assign.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void assignment_binds_looser_than_addition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a = b + c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ASGN);
    assert_string_equal(e->as.assign.lhs->as.ident, "a");
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.assign.rhs->as.binary.kind, BINARY_KIND_ADD);
    assert_string_equal(e->as.assign.rhs->as.binary.lhs->as.ident, "b");
    assert_string_equal(e->as.assign.rhs->as.binary.rhs->as.ident, "c");
    parser_fixture_release(&fx);
}

static void comma_grouped_expression(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = (a, b, c);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_GROUP);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_COMMA);
    expr_t *outer = e->as.inner;
    assert_int_equal(outer->as.comma.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(outer->as.comma.rhs->as.ident, "c");
    assert_int_equal(outer->as.comma.lhs->kind, EXPR_KIND_COMMA);
    expr_t *inner = outer->as.comma.lhs;
    assert_string_equal(inner->as.comma.lhs->as.ident, "a");
    assert_string_equal(inner->as.comma.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

static void comma_as_declarator_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a, b, c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 3);
    assert_string_equal(ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    assert_string_equal(ptest_declarator_name(d->as.init_decls[1].declarator), "b");
    assert_string_equal(ptest_declarator_name(d->as.init_decls[2].declarator), "c");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_EXPR);
    assert_non_null(d->as.init_decls[0].init.as.expr);
    assert_int_equal(d->as.init_decls[0].init.as.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(d->as.init_decls[0].init.as.expr->as.ident, "a");
    assert_int_equal(d->as.init_decls[1].init.kind, INIT_KIND_NONE);
    assert_int_equal(d->as.init_decls[2].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void left_associative_subtraction(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a - b - c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SUB);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "c");
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_SUB);
    assert_string_equal(e->as.binary.lhs->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.lhs->as.binary.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

static void left_associative_multiplication_chain(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a * b / c;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_DIV);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "c");
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_MUL);
    assert_string_equal(e->as.binary.lhs->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.lhs->as.binary.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

static void postfix_tighter_than_addition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = f(a)[0] + 1;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_INDEX);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.binary.rhs->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(e->as.binary.rhs->as.literal.as.integer.value, 1);
    expr_t *idx = e->as.binary.lhs;
    assert_int_equal(idx->as.index.buffer->kind, EXPR_KIND_CALL);
    assert_int_equal(idx->as.index.idx->kind, EXPR_KIND_LITERAL);
    assert_int_equal(idx->as.index.idx->as.literal.as.integer.value, 0);
    expr_t *call = idx->as.index.buffer;
    assert_int_equal(call->as.call.callee->kind, EXPR_KIND_IDENT);
    assert_string_equal(call->as.call.callee->as.ident, "f");
    assert_int_equal(call->n, 1);
    assert_int_equal(call->as.call.args[0].kind, EXPR_KIND_IDENT);
    assert_string_equal(call->as.call.args[0].as.ident, "a");
    parser_fixture_release(&fx);
}

static void unary_tighter_than_multiplicative(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = -a * b;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    expr_t *e = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_MUL);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.binary.lhs->as.unary.kind, UNARY_KIND_NEG);
    assert_int_equal(e->as.binary.lhs->as.unary.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.lhs->as.unary.expr->as.ident, "a");
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.binary.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

int main(int argc, char **argv) {
    assert_true(argc >= 1);
    assert_non_null(argv);
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(binary_precedence_multiplication_over_addition),
        cmocka_unit_test(binary_precedence_multiplication_before_addition),
        cmocka_unit_test(binary_precedence_addition_over_equality),
        cmocka_unit_test(binary_precedence_relational_over_equality),
        cmocka_unit_test(binary_precedence_addition_over_shift),
        cmocka_unit_test(binary_precedence_equality_over_bitand),
        cmocka_unit_test(binary_precedence_bitand_over_bitxor),
        cmocka_unit_test(binary_precedence_bitxor_over_bitor),
        cmocka_unit_test(binary_precedence_logand_over_logor_lhs),
        cmocka_unit_test(binary_precedence_logand_over_logor_rhs),
        cmocka_unit_test(conditional_basic),
        cmocka_unit_test(conditional_right_associative),
        cmocka_unit_test(conditional_binds_looser_than_logor),
        cmocka_unit_test(right_associative_assignment),
        cmocka_unit_test(compound_assignment_rhs_binds_tighter),
        cmocka_unit_test(assignment_binds_looser_than_addition),
        cmocka_unit_test(comma_grouped_expression),
        cmocka_unit_test(comma_as_declarator_list),
        cmocka_unit_test(left_associative_subtraction),
        cmocka_unit_test(left_associative_multiplication_chain),
        cmocka_unit_test(postfix_tighter_than_addition),
        cmocka_unit_test(unary_tighter_than_multiplicative),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
