/* Enum parser tests (strict C99, single TU per test).
 *
 * Covers named/anonymous enum definitions, single/multiple enumerators,
 * explicit and constant-expression values, trailing commas, enums with
 * declarators, and typedef-enum definition plus use.
 *
 * Each test uses a fresh enum tag (E01, E02, ...) and never reuses a tag
 * within one TU. `enum E;` forward declarations are avoided on purpose
 * (rejected by the parser).
 */
#include "parser_common.h"

/* Basic three-enumerator definition. */
static void enum_basic(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E01 {A,B,C};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.types, TYPE_NONE);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E01");
    assert_int_equal(d->declspec.tag_spec.nitems, 3);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);
    assert_string_equal(items[2].name, "C");
    assert_null(items[2].value);
    parser_fixture_release(&fx);
}

/* Single enumerator (minimum non-empty enum). */
static void enum_single(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E02 {A};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E02");
    assert_int_equal(d->declspec.tag_spec.nitems, 1);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    parser_fixture_release(&fx);
}

/* Multiple enumerators without values. */
static void enum_multiple(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E03 {A,B,C,D};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E03");
    assert_int_equal(d->declspec.tag_spec.nitems, 4);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);
    assert_string_equal(items[2].name, "C");
    assert_null(items[2].value);
    assert_string_equal(items[3].name, "D");
    assert_null(items[3].value);
    parser_fixture_release(&fx);
}

/* Explicit integer values for every enumerator. */
static void enum_explicit_values(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E04 {A=1,B=2,C=3};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E04");
    assert_int_equal(d->declspec.tag_spec.nitems, 3);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_non_null(items[0].value);
    assert_int_equal(items[0].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[0].value->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(items[0].value->as.literal.as.integer.value, 1);
    assert_string_equal(items[1].name, "B");
    assert_non_null(items[1].value);
    assert_int_equal(items[1].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[1].value->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(items[1].value->as.literal.as.integer.value, 2);
    assert_string_equal(items[2].name, "C");
    assert_non_null(items[2].value);
    assert_int_equal(items[2].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[2].value->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(items[2].value->as.literal.as.integer.value, 3);
    parser_fixture_release(&fx);
}

/* Constant-expression value B = 2+3. */
static void enum_expr_values(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E05 {A=1,B=2+3};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E05");
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_non_null(items[0].value);
    assert_int_equal(items[0].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[0].value->as.literal.kind, LITERAL_KIND_INT);
    assert_int_equal(items[0].value->as.literal.as.integer.value, 1);
    assert_string_equal(items[1].name, "B");
    assert_non_null(items[1].value);
    assert_int_equal(items[1].value->kind, EXPR_KIND_BINARY);
    assert_int_equal(items[1].value->as.binary.kind, BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

/* Trailing comma after the last enumerator is valid. */
static void enum_trailing_comma(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E06 {A,B,};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E06");
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);
    parser_fixture_release(&fx);
}

/* Enum definition with a declarator declares an object. */
static void enum_with_declarator(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E07 {A,B} e;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E07");
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);

    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "e");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

/* Anonymous enum without a tag name. */
static void enum_anonymous(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum {A,B};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_int_equal(d->declspec.tag_spec.has_name, 0);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);
    parser_fixture_release(&fx);
}

/* Typedef-enum definition plus use of the typedef name. */
static void enum_typedef(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef enum E08 {A,B} MyEnum; MyEnum x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_OBJ);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(first->declspec.tag_spec.has_name);
    assert_string_equal(first->declspec.tag_spec.name, "E08");
    assert_int_equal(first->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)first->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "MyEnum");
    assert_int_equal(first->as.init_decls[0].init.kind, INIT_KIND_NONE);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "MyEnum");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    assert_int_equal(second->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

/* Mixed default and explicit values. */
static void enum_mixed_values(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E09 {A,B=10,C,D=20};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E09");
    assert_int_equal(d->declspec.tag_spec.nitems, 4);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_non_null(items[1].value);
    assert_int_equal(items[1].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[1].value->as.literal.as.integer.value, 10);
    assert_string_equal(items[2].name, "C");
    assert_null(items[2].value);
    assert_string_equal(items[3].name, "D");
    assert_non_null(items[3].value);
    assert_int_equal(items[3].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[3].value->as.literal.as.integer.value, 20);
    parser_fixture_release(&fx);
}

/* Negative value via unary minus. */
static void enum_negative_value(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum E10 {A=-1,B=5};");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(d->declspec.tag_spec.has_name);
    assert_string_equal(d->declspec.tag_spec.name, "E10");
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_non_null(items[0].value);
    assert_int_equal(items[0].value->kind, EXPR_KIND_UNARY);
    assert_int_equal(items[0].value->as.unary.kind, UNARY_KIND_NEG);
    assert_non_null(items[0].value->as.unary.expr);
    assert_int_equal(
        items[0].value->as.unary.expr->kind, EXPR_KIND_LITERAL);
    assert_string_equal(items[1].name, "B");
    assert_non_null(items[1].value);
    assert_int_equal(items[1].value->kind, EXPR_KIND_LITERAL);
    assert_int_equal(items[1].value->as.literal.as.integer.value, 5);
    parser_fixture_release(&fx);
}

/* Anonymous enum with a declarator. */
static void enum_anonymous_with_declarator(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum {A,B} e;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_int_equal(d->declspec.tag_spec.has_name, 0);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);

    items = (enum_item_t *)d->declspec.tag_spec.items;
    assert_non_null(items);
    assert_string_equal(items[0].name, "A");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "B");
    assert_null(items[1].value);

    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "e");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(enum_basic),
        cmocka_unit_test(enum_single),
        cmocka_unit_test(enum_multiple),
        cmocka_unit_test(enum_explicit_values),
        cmocka_unit_test(enum_expr_values),
        cmocka_unit_test(enum_trailing_comma),
        cmocka_unit_test(enum_with_declarator),
        cmocka_unit_test(enum_anonymous),
        cmocka_unit_test(enum_typedef),
        cmocka_unit_test(enum_mixed_values),
        cmocka_unit_test(enum_negative_value),
        cmocka_unit_test(enum_anonymous_with_declarator),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
