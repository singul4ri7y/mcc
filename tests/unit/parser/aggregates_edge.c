/* Parser aggregate/initializer edge tests (strict C99, single TU).
 *
 * Covers aggregate details the main structs/enums/initializers files
 * miss: expression bit-field widths, enumerators referencing prior
 * enumerators, trailing commas in brace lists and compound literals,
 * deeply nested initializer lists, and nested parenthesized groupings.
 * All inputs were probed STATUS_OK with zero diagnostics.
 *
 * Fresh tags per test (tag reuse across declarations is a known bug).
 */
#include "parser_common.h"

/* bit-field width may be any constant expression: `int a : 1+2;`. */
static void bitfield_expression_width(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct SBW { int a : 1+2; };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal((int)d->declspec.tag_spec.kind, TAG_KIND_STRUCT);
        assert_int_equal(d->declspec.tag_spec.nitems, 1);
        {
            struct_union_field_t *fields =
                (struct_union_field_t *)d->declspec.tag_spec.items;
            assert_non_null(fields[0].bit_width);
            assert_int_equal(fields[0].bit_width->kind, EXPR_KIND_BINARY);
            assert_int_equal(
                (int)fields[0].bit_width->as.binary.kind,
                BINARY_KIND_ADD);
        }
    }
    parser_fixture_release(&fx);
}

/* an enumerator may reference a prior one: `B = A + 1`. */
static void enum_referencing_prior_enumerator(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "enum SEE { A, B = A + 1 };");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal((int)d->declspec.tag_spec.kind, TAG_KIND_ENUM);
        assert_int_equal(d->declspec.tag_spec.nitems, 2);
        {
            enum_item_t *items =
                (enum_item_t *)d->declspec.tag_spec.items;
            assert_string_equal(items[0].name, "A");
            assert_null(items[0].value);
            assert_string_equal(items[1].name, "B");
            assert_non_null(items[1].value);
            assert_int_equal(items[1].value->kind, EXPR_KIND_BINARY);
            assert_int_equal(
                (int)items[1].value->as.binary.kind, BINARY_KIND_ADD);
        }
    }
    parser_fixture_release(&fx);
}

/* C99 allows a trailing comma in brace-enclosed initializer lists. */
static void trailing_comma_init_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = {1, 2, };");
    assert_no_diagnostics(&fx);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_LIST);
        assert_int_equal(d->as.init_decls[0].init.nitems, 2);
    }
    parser_fixture_release(&fx);
}

/* ... and in compound literals: `(int){42, }`. */
static void compound_literal_trailing_comma(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = (int){42, };");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        assert_int_equal(e->kind, EXPR_KIND_COMPOUND_LITERAL);
        assert_int_equal(e->as.compound.init.kind, INIT_KIND_LIST);
        assert_int_equal(e->as.compound.init.nitems, 1);
    }
    parser_fixture_release(&fx);
}

/* five levels of nested brace lists reach the LITERAL leaf. */
static void deep_initializer_nesting(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int a[2][2][2][2][2] = {{{{{1}}}}};");
    assert_no_diagnostics(&fx);
    {
        decl_t *d = decl_at(&fx, 0);
        initializer_t *ini = &d->as.init_decls[0].init;
        int depth = 0;
        while (ini->kind == INIT_KIND_LIST) {
            assert_int_equal(ini->nitems, 1);
            ini = &ini->as.items[0].init;
            depth++;
        }
        assert_int_equal(depth, 5);
        assert_int_equal(ini->as.expr->kind, EXPR_KIND_LITERAL);
        assert_int_equal(
            ini->as.expr->as.literal.as.integer.value, 1);
    }
    parser_fixture_release(&fx);
}

/* triple-nested grouping reaches the IDENT leaf. */
static void nested_grouping(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = (((a)));");
    assert_no_diagnostics(&fx);
    {
        expr_t *e = ptest_init_expr(&fx, 0, 0);
        int depth = 0;
        while (e->kind == EXPR_KIND_GROUP) {
            e = e->as.grouping.inner;
            depth++;
        }
        assert_int_equal(depth, 3);
        assert_int_equal(e->kind, EXPR_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(bitfield_expression_width),
        cmocka_unit_test(compound_literal_trailing_comma),
        cmocka_unit_test(deep_initializer_nesting),
        cmocka_unit_test(enum_referencing_prior_enumerator),
        cmocka_unit_test(nested_grouping),
        cmocka_unit_test(trailing_comma_init_list),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
