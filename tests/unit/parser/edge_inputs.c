/* Parser hostile-input edge tests (strict C99, single TU per test).
 *
 * Pins the parser's contract on inputs at the language boundary:
 * lexer error tokens in expression position, stray semicolons,
 * preprocessor lines (the pipeline has no preprocessor stage yet),
 * and empty aggregate bodies. All statuses were probed.
 *
 * Error tokens swallowed by the lexer (never reaching the parser) are
 * NOT here: `@ int x;` and `int x = { @ };` return STATUS_OK despite an
 * ERR diagnostic, which contradicts the recovery convention
 * (see regression_known_bugs.c 20-21).
 */
#include "parser_common.h"

/* error token where an initializer is required: hard error. */
static void token_error_in_initializer(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = @;");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* stray semicolons are accepted as empty declarations (DECL_KIND_EMPTY). */
static void stray_semicolons_are_empty_decls(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, ";;;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 3);
    assert_int_equal(decl_at(&fx, 0)->kind, DECL_KIND_EMPTY);
    assert_int_equal(decl_at(&fx, 1)->kind, DECL_KIND_EMPTY);
    assert_int_equal(decl_at(&fx, 2)->kind, DECL_KIND_EMPTY);
    parser_fixture_release(&fx);
}

/* no preprocessor stage exists, so `#include` lines are rejected. */
static void hash_include_line_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "#include <stdio.h>\nint x;");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* ... as are `#define` lines. */
static void hash_define_line_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "#define FOO 42\nint x;");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* empty struct bodies are rejected (grammar needs >= 1 member). */
static void empty_struct_body_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "struct SQE { };");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* empty enum bodies are rejected (grammar needs >= 1 enumerator). */
static void empty_enum_body_rejected(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "enum EQE { };");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(token_error_in_initializer),
        cmocka_unit_test(stray_semicolons_are_empty_decls),
        cmocka_unit_test(hash_include_line_rejected),
        cmocka_unit_test(hash_define_line_rejected),
        cmocka_unit_test(empty_struct_body_rejected),
        cmocka_unit_test(empty_enum_body_rejected),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
