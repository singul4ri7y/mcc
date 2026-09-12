/* Struct/union parser tests (strict C99, single TU per test).
 *
 * Focuses on tag declarations (not member-access expressions):
 * named/anonymous definitions, definitions with declarators, nesting,
 * named bitfields, member ordering, member spec combos, array/pointer
 * members, typedef-struct forms.
 *
 * Avoids known-unrelated parser limitations on purpose: no parenthesized
 * declarators, no else, no (void) parameter lists, no unnamed-bitfield-alone,
 * no reused struct/union tags within one TU, no lone forward declarations,
 * no `struct S y;` after `struct S {...};` in the same TU. Each TU uses
 * fresh tag names.
 */
#include "parser_common.h"

/* Named struct definition without declarator. */
static void test_struct_named_definition(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S01 { int a; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_true(d->declspec.tag_spec.has_name);
    assert_int_equal(d->declspec.tag_spec.nitems, 1);
    assert_string_equal(d->declspec.tag_spec.name, "S01");
    assert_non_null(d->declspec.tag_spec.items);

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_non_null(fields[0].declarator);
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_null(fields[0].bit_width);
    parser_fixture_release(&fx);
}

/* Struct definition with declarator. */
static void test_struct_with_declarator(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S02 { int a; } x01;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x01");
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_true(d->declspec.tag_spec.has_name);
    assert_int_equal(d->declspec.tag_spec.nitems, 1);
    assert_string_equal(d->declspec.tag_spec.name, "S02");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_non_null(fields[0].declarator);
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_null(fields[0].bit_width);
    parser_fixture_release(&fx);
}

/* Named union definition without declarator. */
static void test_union_named_definition(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "union U01 { int a; float b; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->n, 0);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_UNION);
    assert_true(d->declspec.tag_spec.complete);
    assert_true(d->declspec.tag_spec.has_name);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "U01");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_int_equal(fields[1].spec.types, TYPE_FLOAT);
    parser_fixture_release(&fx);
}

/* Union definition with declarator. */
static void test_union_with_declarator(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "union U02 { int a; float b; } v01;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "v01");
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_UNION);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "U02");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_int_equal(fields[1].spec.types, TYPE_FLOAT);
    parser_fixture_release(&fx);
}

/* Nested struct definition. */
static void test_nested_struct(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *outer;
    struct_union_field_t *inner;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S03 { struct S04 { int a; } b; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 1);
    assert_string_equal(d->declspec.tag_spec.name, "S03");

    outer = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(outer[0].declarator), "b");
    assert_int_equal(outer[0].spec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(outer[0].spec.tag_spec.complete);
    assert_int_equal(outer[0].spec.tag_spec.nitems, 1);
    assert_string_equal(outer[0].spec.tag_spec.name, "S04");

    inner = (struct_union_field_t *)outer[0].spec.tag_spec.items;
    assert_non_null((void *)inner);
    assert_string_equal(ptest_declarator_name(inner[0].declarator), "a");
    assert_int_equal(inner[0].spec.types, TYPE_INT);
    parser_fixture_release(&fx);
}

/* Struct with named bitfields. */
static void test_struct_bitfield(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S05 { int a:3; int b:5; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S05");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_non_null(fields[0].bit_width);
    assert_int_equal(fields[0].bit_width->kind, EXPR_KIND_LITERAL);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_non_null(fields[1].bit_width);
    assert_int_equal(fields[1].bit_width->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

/* Multiple members preserve source ordering. */
static void test_struct_multiple_members_ordering(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S06 { int a; char b; float c; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 3);
    assert_string_equal(d->declspec.tag_spec.name, "S06");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_int_equal(fields[1].spec.types, TYPE_CHAR);
    assert_string_equal(ptest_declarator_name(fields[2].declarator), "c");
    assert_int_equal(fields[2].spec.types, TYPE_FLOAT);
    parser_fixture_release(&fx);
}

/* Anonymous struct with declarator. */
static void test_struct_anonymous_with_declarator(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct { int a; } x02;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x02");
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.has_name, 0);
    assert_int_equal(d->declspec.tag_spec.nitems, 1);

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    parser_fixture_release(&fx);
}

/* Typedef of anonymous struct plus use via typedef name. */
static void test_typedef_anon_struct_and_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef struct { int a; } T01; T01 x03;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_OBJ);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(first->declspec.tag_spec.complete);
    assert_int_equal(first->declspec.tag_spec.nitems, 1);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T01");

    fields = (struct_union_field_t *)first->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T01");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x03");
    parser_fixture_release(&fx);
}

/* Typedef of named struct. */
static void test_typedef_named_struct(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef struct S07 { int a; int b; } T02;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S07");
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "T02");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    parser_fixture_release(&fx);
}

/* Member declaration-specifier combinations. */
static void test_struct_member_spec_combos(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "struct S08 { const int a; unsigned int b; long double c; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 3);
    assert_string_equal(d->declspec.tag_spec.name, "S08");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.type_quals, TYPE_QUAL_CONST);
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_int_equal(fields[1].spec.types, TYPE_UNSIGNED | TYPE_INT);
    assert_string_equal(ptest_declarator_name(fields[2].declarator), "c");
    assert_int_equal(fields[2].spec.types, TYPE_LONG | TYPE_DOUBLE);
    parser_fixture_release(&fx);
}

/* Struct with array members. */
static void test_struct_array_member(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S09 { int a[10]; char b[4]; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S09");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_int_equal(ptest_dd_outer_kind(fields[0].declarator),
        DD_KIND_ARRAY);
    assert_non_null(fields[0].declarator->dd->as.array.size);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b");
    assert_int_equal(fields[1].spec.types, TYPE_CHAR);
    assert_int_equal(ptest_dd_outer_kind(fields[1].declarator),
        DD_KIND_ARRAY);
    assert_non_null(fields[1].declarator->dd->as.array.size);
    parser_fixture_release(&fx);
}

/* Struct with pointer members. */
static void test_struct_pointer_member(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S10 { int *p01; char *q01; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S10");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "p01");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_int_equal(ptest_ptr_depth(fields[0].declarator), 1);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "q01");
    assert_int_equal(fields[1].spec.types, TYPE_CHAR);
    assert_int_equal(ptest_ptr_depth(fields[1].declarator), 1);
    parser_fixture_release(&fx);
}

/* One member spec with two declarators yields two fields. */
static void test_struct_multi_declarator_member(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct S11 { int a01, b01; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S11");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a01");
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_null(fields[0].bit_width);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b01");
    assert_int_equal(fields[1].spec.types, TYPE_INT);
    assert_null(fields[1].bit_width);
    parser_fixture_release(&fx);
}

/* Struct containing a nested union member. */
static void test_struct_with_union_member(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *outer;
    struct_union_field_t *inner;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "struct S12 { union U03 { int a; float b; } u01; int c01; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S12");

    outer = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(outer[0].declarator), "u01");
    assert_int_equal(outer[0].spec.tag_spec.kind, TAG_KIND_UNION);
    assert_true(outer[0].spec.tag_spec.complete);
    assert_int_equal(outer[0].spec.tag_spec.nitems, 2);
    assert_string_equal(outer[0].spec.tag_spec.name, "U03");
    assert_string_equal(ptest_declarator_name(outer[1].declarator), "c01");
    assert_int_equal(outer[1].spec.types, TYPE_INT);

    inner = (struct_union_field_t *)outer[0].spec.tag_spec.items;
    assert_non_null((void *)inner);
    assert_string_equal(ptest_declarator_name(inner[0].declarator), "a");
    assert_int_equal(inner[0].spec.types, TYPE_INT);
    assert_string_equal(ptest_declarator_name(inner[1].declarator), "b");
    assert_int_equal(inner[1].spec.types, TYPE_FLOAT);
    parser_fixture_release(&fx);
}

/* Union with named bitfields. */
static void test_union_bitfield(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "union U04 { int a02:3; int b02:4; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_UNION);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "U04");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a02");
    assert_non_null(fields[0].bit_width);
    assert_int_equal(fields[0].bit_width->kind, EXPR_KIND_LITERAL);
    assert_string_equal(ptest_declarator_name(fields[1].declarator), "b02");
    assert_non_null(fields[1].bit_width);
    assert_int_equal(fields[1].bit_width->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

/* Struct members with qualified pointer declarators. */
static void test_struct_qualified_pointer_members(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "struct S13 { const int *p02; int * const q02; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_EMPTY);
    assert_int_equal(d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(d->declspec.tag_spec.complete);
    assert_int_equal(d->declspec.tag_spec.nitems, 2);
    assert_string_equal(d->declspec.tag_spec.name, "S13");

    fields = (struct_union_field_t *)d->declspec.tag_spec.items;
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "p02");
    assert_int_equal(fields[0].spec.type_quals, TYPE_QUAL_CONST);
    assert_int_equal(fields[0].spec.types, TYPE_INT);
    assert_int_equal(ptest_ptr_depth(fields[0].declarator), 1);
    assert_non_null(fields[0].declarator->ptr);
    assert_int_equal(fields[0].declarator->ptr->quals, TYPE_QUAL_NONE);

    assert_string_equal(ptest_declarator_name(fields[1].declarator), "q02");
    assert_int_equal(fields[1].spec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(fields[1].spec.types, TYPE_INT);
    assert_int_equal(ptest_ptr_depth(fields[1].declarator), 1);
    assert_non_null(fields[1].declarator->ptr);
    assert_int_equal(fields[1].declarator->ptr->quals, TYPE_QUAL_CONST);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_struct_named_definition),
        cmocka_unit_test(test_struct_with_declarator),
        cmocka_unit_test(test_union_named_definition),
        cmocka_unit_test(test_union_with_declarator),
        cmocka_unit_test(test_nested_struct),
        cmocka_unit_test(test_struct_bitfield),
        cmocka_unit_test(test_struct_multiple_members_ordering),
        cmocka_unit_test(test_struct_anonymous_with_declarator),
        cmocka_unit_test(test_typedef_anon_struct_and_use),
        cmocka_unit_test(test_typedef_named_struct),
        cmocka_unit_test(test_struct_member_spec_combos),
        cmocka_unit_test(test_struct_array_member),
        cmocka_unit_test(test_struct_pointer_member),
        cmocka_unit_test(test_struct_multi_declarator_member),
        cmocka_unit_test(test_struct_with_union_member),
        cmocka_unit_test(test_union_bitfield),
        cmocka_unit_test(test_struct_qualified_pointer_members),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
