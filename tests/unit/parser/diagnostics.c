/* Parser diagnostics tests (strict C99, single TU per test).
 *
 * Verifies that invalid syntax yields STATUS_PARSERR with at least one
 * diagnostic, and that valid edge cases yield STATUS_OK with zero
 * diagnostics. Assertions are intentionally stable: status + presence +
 * span-index validity, never exact diagnostic wording.
 *
 * All invalid inputs here were chosen to be non-crashing. Avoids
 * known-unrelated parser limits: no parenthesized declarators, no else,
 * no (void) parameter lists, no reused struct tags.
 */
#include "parser_common.h"

/* Every error diagnostic must point at a real span table entry. Followups
 * (diag->next chain) are allowed to carry -1 for "no span", but when they
 * do carry a span it must also be valid. */
static void assert_error_reported(parser_fixture_t *fx) {
    size_t i;
    assert_has_diagnostics(fx);
    assert_true(fx->spans.count > 0);
    for (i = 0; i < fx->report.count; i++) {
        diag_t *d = BUFFER_GET(&fx->report, diag_t, (int)i);
        assert_true(d->span >= 0);
        assert_true((size_t)d->span < fx->spans.count);
        {
            diag_t *f = d->next;
            for (; f != NULL; f = f->next) {
                if (f->span == -1) {
                    continue;
                }
                assert_true(f->span >= 0);
                assert_true((size_t)f->span < fx->spans.count);
            }
        }
    }
}

/* ---- valid edge cases: STATUS_OK + 0 diagnostics ---- */

static void empty_source_parses_ok(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 0);
    parser_fixture_release(&fx);
}

static void whitespace_only_parses_ok(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "   \n\t  \n");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 0);
    parser_fixture_release(&fx);
}

static void comment_only_parses_ok(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "   // comment\n");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 0);
    parser_fixture_release(&fx);
}

static void triple_semicolon_parses_ok(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, ";;;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 3);
    assert_int_equal(decl_at(&fx, 0)->kind, DECL_KIND_EMPTY);
    assert_int_equal(decl_at(&fx, 1)->kind, DECL_KIND_EMPTY);
    assert_int_equal(decl_at(&fx, 2)->kind, DECL_KIND_EMPTY);
    parser_fixture_release(&fx);
}

static void valid_declaration_produces_no_diagnostics(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* ---- invalid: missing semicolon / type / declarator ---- */

static void missing_semicolon_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_declaration_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void missing_declarator_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int = 3;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void missing_declarator_before_comma_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int ,;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void missing_type_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "x;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

/* ---- invalid: bad initializer / missing expression ---- */

static void missing_expr_after_assign_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = ;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_paren_expr_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = (a + ;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_paren_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = (;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

/* ---- invalid: unclosed bracket / brace ---- */

static void unclosed_bracket_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x[;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void unclosed_bracket_with_size_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x[10");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

/* "enum {" verified to yield PARSERR without hanging. NOTE: brace
 * initializers containing ';' without a closing '}' (e.g.
 * "int x = {1, 2;") hang the current parser in an infinite loop, so
 * they are deliberately not used here. */
static void unclosed_enum_brace_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "enum {");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_brace_initializer_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = {1, 2");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

/* ---- invalid: bad parameter list / unclosed paren ---- */

static void bad_param_list_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(;");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_param_list_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(int a");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void missing_paren_in_function_header_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(int a {");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void truncated_if_header_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "if (x");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

/* ---- invalid: stray / fuzz-like tokens ---- */

static void stray_comma_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, ",");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void stray_assign_reports_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "=");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void stray_lbraces_report_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "{{{");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

static void stray_rparens_report_error(void **state) {
    parser_fixture_t fx;
    (void)state;
    parser_fixture_init(&fx);
    parse_source_error(&fx, ")))");
    assert_error_reported(&fx);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(empty_source_parses_ok),
        cmocka_unit_test(whitespace_only_parses_ok),
        cmocka_unit_test(comment_only_parses_ok),
        cmocka_unit_test(triple_semicolon_parses_ok),
        cmocka_unit_test(valid_declaration_produces_no_diagnostics),
        cmocka_unit_test(missing_semicolon_reports_error),
        cmocka_unit_test(truncated_declaration_reports_error),
        cmocka_unit_test(missing_declarator_reports_error),
        cmocka_unit_test(missing_declarator_before_comma_reports_error),
        cmocka_unit_test(missing_type_reports_error),
        cmocka_unit_test(missing_expr_after_assign_reports_error),
        cmocka_unit_test(truncated_paren_expr_reports_error),
        cmocka_unit_test(truncated_paren_reports_error),
        cmocka_unit_test(unclosed_bracket_reports_error),
        cmocka_unit_test(unclosed_bracket_with_size_reports_error),
        cmocka_unit_test(unclosed_enum_brace_reports_error),
        cmocka_unit_test(truncated_brace_initializer_reports_error),
        cmocka_unit_test(bad_param_list_reports_error),
        cmocka_unit_test(truncated_param_list_reports_error),
        cmocka_unit_test(missing_paren_in_function_header_reports_error),
        cmocka_unit_test(truncated_if_header_reports_error),
        cmocka_unit_test(stray_comma_reports_error),
        cmocka_unit_test(stray_assign_reports_error),
        cmocka_unit_test(stray_lbraces_report_error),
        cmocka_unit_test(stray_rparens_report_error),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
