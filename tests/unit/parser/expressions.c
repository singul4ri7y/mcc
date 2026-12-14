/* Parser expression tests (C99).
 *
 * Covers the EXPRESSION section of grammar.txt through the public entry
 * point parse_mc_translation_unit(). Every expression is wrapped as a
 * global initializer ("int x = <expr>;") so no statement-level constructs
 * are needed. Assertions target observable AST shape: declaration count
 * and kind, expression kind, operator kind, and operand structure.
 */

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <cmocka.h>

#include "parser_common.h"

/* Parse "int x = <expr>;" and return the initializer expression.
 * Asserts one object declaration with no diagnostics. */
static expr_t *parse_global_init(parser_fixture_t *fx, const char *src) {
    parser_fixture_init(fx);
    parse_source_ok(fx, src);
    assert_no_diagnostics(fx);
    assert_decl_count(fx, 1);
    assert_int_equal(decl_at(fx, 0)->kind, DECL_KIND_OBJ);
    return ptest_init_expr(fx, 0, 0);
}

/* ---- primary expressions ---- */

static void identifier_parses_to_ident_expr(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = y;");
    assert_int_equal(e->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.ident, "y");
    parser_fixture_release(&fx);
}

static void integer_literal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = 42;");
    assert_int_equal(e->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(e->as.literal.as.integer.value, 42);
    assert_int_equal(e->as.literal.as.integer.base, BASE_DECIMAL);
    parser_fixture_release(&fx);
}

static void float_literal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = 1.5;");
    assert_int_equal(e->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.literal.kind, LITERAL_KIND_FLOAT);
    parser_fixture_release(&fx);
}

static void character_literal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = 'a';");
    assert_int_equal(e->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.literal.kind, LITERAL_KIND_CHAR);
    parser_fixture_release(&fx);
}

static void string_literal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = \"hello\";");
    assert_int_equal(e->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.literal.kind, LITERAL_KIND_STRING);
    assert_int_equal(e->as.literal.as.str.len, 5);
    parser_fixture_release(&fx);
}

static void parenthesized_identifier_grouping_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (a);");
    assert_int_equal(e->kind, EXPR_KIND_GROUP);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.ident, "a");
    parser_fixture_release(&fx);
}

static void parenthesized_binary_grouping_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (a+b);");
    assert_int_equal(e->kind, EXPR_KIND_GROUP);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.inner->as.binary.kind, BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

/* ---- prefix (unary) expressions ---- */

static void unary_plus_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = +a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_POS);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void unary_minus_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = -a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_NEG);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void logical_not_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = !a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_LOGNOT);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void bitwise_not_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = ~a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_BITNOT);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void unary_address_of_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = &a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_ADDR);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.unary.expr->as.ident, "a");
    parser_fixture_release(&fx);
}

static void unary_dereference_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = *a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_DEREF);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.unary.expr->as.ident, "a");
    parser_fixture_release(&fx);
}

static void pre_increment_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = ++a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_PRE_INC);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void pre_decrement_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = --a;");
    assert_int_equal(e->kind, EXPR_KIND_UNARY);
    assert_int_equal(e->as.unary.kind, UNARY_KIND_PRE_DEC);
    assert_int_equal(e->as.unary.expr->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void sizeof_expression_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = sizeof a;");
    assert_int_equal(e->kind, EXPR_KIND_SIZEOF_EXPR);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.ident, "a");
    parser_fixture_release(&fx);
}

static void sizeof_type_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = sizeof(int);");
    assert_int_equal(e->kind, EXPR_KIND_SIZEOF_TYPE);
    assert_true((e->as.sizeof_type.type.spec.types & TYPE_INT) != 0);
    parser_fixture_release(&fx);
}

static void simple_cast_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (int)y;");
    assert_int_equal(e->kind, EXPR_KIND_CAST);
    assert_true((e->as.cast.type.spec.types & TYPE_INT) != 0);
    assert_non_null(e->as.cast.expr);
    assert_int_equal(e->as.cast.expr->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.cast.expr->as.ident, "y");
    parser_fixture_release(&fx);
}

static void cast_of_parenthesized_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (double)(a+b);");
    assert_int_equal(e->kind, EXPR_KIND_CAST);
    assert_true((e->as.cast.type.spec.types & TYPE_DOUBLE) != 0);
    assert_non_null(e->as.cast.expr);
    assert_int_equal(e->as.cast.expr->kind, EXPR_KIND_GROUP);
    assert_int_equal(e->as.cast.expr->as.inner->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.cast.expr->as.inner->as.binary.kind,
        BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

/* ---- postfix expressions ---- */

static void call_without_arguments_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = f();");
    assert_int_equal(e->kind, EXPR_KIND_CALL);
    assert_int_equal(e->as.call.callee->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.call.callee->as.ident, "f");
    assert_int_equal(e->n, 0);
    parser_fixture_release(&fx);
}

static void call_with_multiple_arguments_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = f(a, b);");
    assert_int_equal(e->kind, EXPR_KIND_CALL);
    assert_int_equal(e->as.call.callee->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.call.callee->as.ident, "f");
    assert_int_equal(e->n, 2);
    assert_non_null(e->as.call.args);
    assert_int_equal(e->as.call.args[0].kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.call.args[0].as.ident, "a");
    assert_int_equal(e->as.call.args[1].kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.call.args[1].as.ident, "b");
    parser_fixture_release(&fx);
}

static void array_subscript_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a[0];");
    assert_int_equal(e->kind, EXPR_KIND_INDEX);
    assert_int_equal(e->as.index.buffer->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.index.buffer->as.ident, "a");
    assert_non_null(e->as.index.idx);
    assert_int_equal(e->as.index.idx->kind, EXPR_KIND_LITERAL);
    assert_int_equal(e->as.index.idx->as.literal.kind, LITERAL_KIND_INT);
    parser_fixture_release(&fx);
}

static void member_access_dot_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = s.field;");
    assert_int_equal(e->kind, EXPR_KIND_MEMBER);
    assert_int_equal(e->as.member.arrow, 0);
    assert_string_equal(e->as.member.field, "field");
    assert_int_equal(e->as.member.obj->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.member.obj->as.ident, "s");
    parser_fixture_release(&fx);
}

static void member_access_arrow_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = p->field;");
    assert_int_equal(e->kind, EXPR_KIND_MEMBER);
    assert_int_equal(e->as.member.arrow, 1);
    assert_string_equal(e->as.member.field, "field");
    assert_int_equal(e->as.member.obj->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.member.obj->as.ident, "p");
    parser_fixture_release(&fx);
}

static void postfix_increment_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a++;");
    assert_int_equal(e->kind, EXPR_KIND_POST_INC);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.ident, "a");
    parser_fixture_release(&fx);
}

static void postfix_decrement_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a--;");
    assert_int_equal(e->kind, EXPR_KIND_POST_DEC);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.ident, "a");
    parser_fixture_release(&fx);
}

static void compound_literal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (int){42};");
    assert_int_equal(e->kind, EXPR_KIND_COMPOUND_LITERAL);
    assert_true((e->as.compound.type.spec.types & TYPE_INT) != 0);
    assert_int_equal(e->as.compound.init.kind, INIT_KIND_LIST);
    assert_int_equal(e->as.compound.init.nitems, 1);
    parser_fixture_release(&fx);
}

/* ---- binary operators ---- */

static void binary_multiplication_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a * b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_MUL);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_division_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a / b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_DIV);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_remainder_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a % b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_MOD);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_addition_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a + b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_string_equal(e->as.binary.lhs->as.ident, "a");
    assert_string_equal(e->as.binary.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

static void binary_subtraction_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a - b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SUB);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_shift_left_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a << b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SHL);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_shift_right_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a >> b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SHR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_less_than_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a < b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LT);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_less_equal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a <= b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LE);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_greater_than_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a > b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_GT);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_greater_equal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a >= b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_GE);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_equal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a == b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_EQ);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_not_equal_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a != b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_NE);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_bitwise_and_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a & b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITAND);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_bitwise_xor_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a ^ b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITXOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_bitwise_or_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a | b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_logical_and_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a && b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LOGAND);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void binary_logical_or_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a || b;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LOGOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

/* ---- assignment ---- */

static void simple_assignment_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a = 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ASGN);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.assign.lhs->as.ident, "a");
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_add_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a += 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ADD);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_sub_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a -= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_SUB);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_mul_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a *= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_MUL);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_div_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a /= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_DIV);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_mod_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a %= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_MOD);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_shl_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a <<= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_SHL);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_shr_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a >>= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_SHR);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_bitand_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a &= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_AND);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_bitxor_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a ^= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_XOR);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void compound_assignment_bitor_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a |= 1;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_OR);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

/* ---- conditional and comma ---- */

static void conditional_expression_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a ? b : c;");
    assert_int_equal(e->kind, EXPR_KIND_COND);
    assert_int_equal(e->as.conditional.cond->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.cond->as.ident, "a");
    assert_int_equal(e->as.conditional.then->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.then->as.ident, "b");
    assert_int_equal(e->as.conditional.otherwise->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.conditional.otherwise->as.ident, "c");
    parser_fixture_release(&fx);
}

static void comma_expression_in_grouping_parses(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = (a, b);");
    assert_int_equal(e->kind, EXPR_KIND_GROUP);
    assert_non_null(e->as.inner);
    assert_int_equal(e->as.inner->kind, EXPR_KIND_COMMA);
    assert_int_equal(e->as.inner->as.comma.lhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.comma.lhs->as.ident, "a");
    assert_int_equal(e->as.inner->as.comma.rhs->kind, EXPR_KIND_IDENT);
    assert_string_equal(e->as.inner->as.comma.rhs->as.ident, "b");
    parser_fixture_release(&fx);
}

/* ---- precedence and associativity ---- */

static void precedence_multiplication_over_addition(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a + b * c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_ADD);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_MUL);
    parser_fixture_release(&fx);
}

static void precedence_addition_over_equality(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a + b == c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_EQ);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_ADD);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void precedence_addition_over_shift(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a << b + c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SHL);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

static void precedence_equality_over_bitwise_and(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a & b == c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_BITAND);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.rhs->as.binary.kind, BINARY_KIND_EQ);
    parser_fixture_release(&fx);
}

static void precedence_logical_and_over_logical_or(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a && b || c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_LOGOR);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_LOGAND);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void assignment_is_right_associative(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a = b = c;");
    assert_int_equal(e->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.kind, ASSIGN_KIND_ASGN);
    assert_int_equal(e->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->kind, EXPR_KIND_ASSIGN);
    assert_int_equal(e->as.assign.rhs->as.assign.lhs->kind, EXPR_KIND_IDENT);
    assert_int_equal(e->as.assign.rhs->as.assign.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

static void subtraction_is_left_associative(void **state) {
    parser_fixture_t fx;
    expr_t *e = parse_global_init(&fx, "int x = a - b - c;");
    assert_int_equal(e->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.kind, BINARY_KIND_SUB);
    assert_int_equal(e->as.binary.lhs->kind, EXPR_KIND_BINARY);
    assert_int_equal(e->as.binary.lhs->as.binary.kind, BINARY_KIND_SUB);
    assert_int_equal(e->as.binary.rhs->kind, EXPR_KIND_IDENT);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(identifier_parses_to_ident_expr),
        cmocka_unit_test(integer_literal_parses),
        cmocka_unit_test(float_literal_parses),
        cmocka_unit_test(character_literal_parses),
        cmocka_unit_test(string_literal_parses),
        cmocka_unit_test(parenthesized_identifier_grouping_parses),
        cmocka_unit_test(parenthesized_binary_grouping_parses),
        cmocka_unit_test(unary_plus_parses),
        cmocka_unit_test(unary_minus_parses),
        cmocka_unit_test(logical_not_parses),
        cmocka_unit_test(bitwise_not_parses),
        cmocka_unit_test(unary_address_of_parses),
        cmocka_unit_test(unary_dereference_parses),
        cmocka_unit_test(pre_increment_parses),
        cmocka_unit_test(pre_decrement_parses),
        cmocka_unit_test(sizeof_expression_parses),
        cmocka_unit_test(sizeof_type_parses),
        cmocka_unit_test(simple_cast_parses),
        cmocka_unit_test(cast_of_parenthesized_parses),
        cmocka_unit_test(call_without_arguments_parses),
        cmocka_unit_test(call_with_multiple_arguments_parses),
        cmocka_unit_test(array_subscript_parses),
        cmocka_unit_test(member_access_dot_parses),
        cmocka_unit_test(member_access_arrow_parses),
        cmocka_unit_test(postfix_increment_parses),
        cmocka_unit_test(postfix_decrement_parses),
        cmocka_unit_test(compound_literal_parses),
        cmocka_unit_test(binary_multiplication_parses),
        cmocka_unit_test(binary_division_parses),
        cmocka_unit_test(binary_remainder_parses),
        cmocka_unit_test(binary_addition_parses),
        cmocka_unit_test(binary_subtraction_parses),
        cmocka_unit_test(binary_shift_left_parses),
        cmocka_unit_test(binary_shift_right_parses),
        cmocka_unit_test(binary_less_than_parses),
        cmocka_unit_test(binary_less_equal_parses),
        cmocka_unit_test(binary_greater_than_parses),
        cmocka_unit_test(binary_greater_equal_parses),
        cmocka_unit_test(binary_equal_parses),
        cmocka_unit_test(binary_not_equal_parses),
        cmocka_unit_test(binary_bitwise_and_parses),
        cmocka_unit_test(binary_bitwise_xor_parses),
        cmocka_unit_test(binary_bitwise_or_parses),
        cmocka_unit_test(binary_logical_and_parses),
        cmocka_unit_test(binary_logical_or_parses),
        cmocka_unit_test(simple_assignment_parses),
        cmocka_unit_test(compound_assignment_add_parses),
        cmocka_unit_test(compound_assignment_sub_parses),
        cmocka_unit_test(compound_assignment_mul_parses),
        cmocka_unit_test(compound_assignment_div_parses),
        cmocka_unit_test(compound_assignment_mod_parses),
        cmocka_unit_test(compound_assignment_shl_parses),
        cmocka_unit_test(compound_assignment_shr_parses),
        cmocka_unit_test(compound_assignment_bitand_parses),
        cmocka_unit_test(compound_assignment_bitxor_parses),
        cmocka_unit_test(compound_assignment_bitor_parses),
        cmocka_unit_test(conditional_expression_parses),
        cmocka_unit_test(comma_expression_in_grouping_parses),
        cmocka_unit_test(precedence_multiplication_over_addition),
        cmocka_unit_test(precedence_addition_over_equality),
        cmocka_unit_test(precedence_addition_over_shift),
        cmocka_unit_test(precedence_equality_over_bitwise_and),
        cmocka_unit_test(precedence_logical_and_over_logical_or),
        cmocka_unit_test(assignment_is_right_associative),
        cmocka_unit_test(subtraction_is_left_associative),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
