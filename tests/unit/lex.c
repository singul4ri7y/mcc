#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <string.h>
#include <cmocka.h>

#include "lex.h"

#define FILENAME "test.c"

/******************************************************************************/
/* Helpers */
/******************************************************************************/

static void expect_kind(lex_t *lx, token_type_t expected) {
    token_t t = lex_scan_token(lx);
    assert_int_equal(t.type, expected);
}

static void expect_text(lex_t *lx, token_type_t expected_kind,
                        const char *expected_text) {
    token_t t = lex_scan_token(lx);
    assert_int_equal(t.type, expected_kind);
    assert_int_equal(t.length, (int)strlen(expected_text));
    assert_memory_equal(t.start, expected_text, (size_t)t.length);
}

/******************************************************************************/
/* Keywords */
/******************************************************************************/

static void test_keywords_basic(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int char float double void short long");
    expect_kind(&lx, TOKEN_INT);
    expect_kind(&lx, TOKEN_CHARKW);
    expect_kind(&lx, TOKEN_FLOAT);
    expect_kind(&lx, TOKEN_DOUBLE);
    expect_kind(&lx, TOKEN_VOID);
    expect_kind(&lx, TOKEN_SHORT);
    expect_kind(&lx, TOKEN_LONG);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_keywords_control_flow(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "if else for while do switch case default break continue return goto");
    expect_kind(&lx, TOKEN_IF);
    expect_kind(&lx, TOKEN_ELSE);
    expect_kind(&lx, TOKEN_FOR);
    expect_kind(&lx, TOKEN_WHILE);
    expect_kind(&lx, TOKEN_DO);
    expect_kind(&lx, TOKEN_SWITCH);
    expect_kind(&lx, TOKEN_CASE);
    expect_kind(&lx, TOKEN_DEFAULT);
    expect_kind(&lx, TOKEN_BREAK);
    expect_kind(&lx, TOKEN_CONTINUE);
    expect_kind(&lx, TOKEN_RETURN);
    expect_kind(&lx, TOKEN_GOTO);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_keywords_storage_qualifiers(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "static extern inline const volatile restrict auto register");
    expect_kind(&lx, TOKEN_STATIC);
    expect_kind(&lx, TOKEN_EXTERN);
    expect_kind(&lx, TOKEN_INLINE);
    expect_kind(&lx, TOKEN_CONST);
    expect_kind(&lx, TOKEN_VOLATILE);
    expect_kind(&lx, TOKEN_RESTRICT);
    expect_kind(&lx, TOKEN_AUTO);
    expect_kind(&lx, TOKEN_REGISTER);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_keywords_aggregate(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "struct union enum typedef sizeof signed unsigned");
    expect_kind(&lx, TOKEN_STRUCT);
    expect_kind(&lx, TOKEN_UNION);
    expect_kind(&lx, TOKEN_ENUM);
    expect_kind(&lx, TOKEN_TYPEDEF);
    expect_kind(&lx, TOKEN_SIZEOF);
    expect_kind(&lx, TOKEN_SIGNED);
    expect_kind(&lx, TOKEN_UNSIGNED);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_keywords_c_extensions(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "_Bool _Complex _Imaginary");
    expect_kind(&lx, TOKEN__BOOL);
    expect_kind(&lx, TOKEN__COMPLEX);
    expect_kind(&lx, TOKEN__IMAGINARY);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_keywords_no_prefix_bleed(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "iff");   expect_kind(&lx, TOKEN_IDENT);
    lex_create(&lx, FILENAME, "fort");  expect_kind(&lx, TOKEN_IDENT);
    lex_create(&lx, FILENAME, "doing"); expect_kind(&lx, TOKEN_IDENT);
    lex_create(&lx, FILENAME, "intern");expect_kind(&lx, TOKEN_IDENT);
    lex_create(&lx, FILENAME, "chars");     expect_kind(&lx, TOKEN_IDENT);
}

/******************************************************************************/
/* Identifiers */
/******************************************************************************/

static void test_identifiers(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "foo _bar baz123 __func__ x _");
    expect_text(&lx, TOKEN_IDENT, "foo");
    expect_text(&lx, TOKEN_IDENT, "_bar");
    expect_text(&lx, TOKEN_IDENT, "baz123");
    expect_text(&lx, TOKEN_IDENT, "__func__");
    expect_text(&lx, TOKEN_IDENT, "x");
    expect_text(&lx, TOKEN_IDENT, "_");
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Numbers */
/******************************************************************************/

static void test_numbers_decimal(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "0 42 100 99999");
    expect_text(&lx, TOKEN_NUMBER, "0");
    expect_text(&lx, TOKEN_NUMBER, "42");
    expect_text(&lx, TOKEN_NUMBER, "100");
    expect_text(&lx, TOKEN_NUMBER, "99999");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_hex(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "0xFF 0xDEAD 0XaBcDeF 0x0");
    expect_text(&lx, TOKEN_NUMBER, "0xFF");
    expect_text(&lx, TOKEN_NUMBER, "0xDEAD");
    expect_text(&lx, TOKEN_NUMBER, "0XaBcDeF");
    expect_text(&lx, TOKEN_NUMBER, "0x0");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_octal(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "010 077 0755");
    expect_text(&lx, TOKEN_NUMBER, "010");
    expect_text(&lx, TOKEN_NUMBER, "077");
    expect_text(&lx, TOKEN_NUMBER, "0755");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_binary(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "0b1010 0B1111 0b0");
    expect_text(&lx, TOKEN_NUMBER, "0b1010");
    expect_text(&lx, TOKEN_NUMBER, "0B1111");
    expect_text(&lx, TOKEN_NUMBER, "0b0");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_integer_suffixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "1u 2U 3l 4L 5ll 6LL 7ul 8UL 9ull 10ULL 11LLU");
    expect_text(&lx, TOKEN_NUMBER, "1u");
    expect_text(&lx, TOKEN_NUMBER, "2U");
    expect_text(&lx, TOKEN_NUMBER, "3l");
    expect_text(&lx, TOKEN_NUMBER, "4L");
    expect_text(&lx, TOKEN_NUMBER, "5ll");
    expect_text(&lx, TOKEN_NUMBER, "6LL");
    expect_text(&lx, TOKEN_NUMBER, "7ul");
    expect_text(&lx, TOKEN_NUMBER, "8UL");
    expect_text(&lx, TOKEN_NUMBER, "9ull");
    expect_text(&lx, TOKEN_NUMBER, "10ULL");
    expect_text(&lx, TOKEN_NUMBER, "11LLU");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_float_decimal(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "3.14 .5 1. 1e10 1.5e-3 2.0E+4");
    expect_text(&lx, TOKEN_NUMBER, "3.14");
    expect_text(&lx, TOKEN_NUMBER, ".5");
    expect_text(&lx, TOKEN_NUMBER, "1.");
    expect_text(&lx, TOKEN_NUMBER, "1e10");
    expect_text(&lx, TOKEN_NUMBER, "1.5e-3");
    expect_text(&lx, TOKEN_NUMBER, "2.0E+4");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_float_suffixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "1.0f 2.0F 3.0l 4.0L");
    expect_text(&lx, TOKEN_NUMBER, "1.0f");
    expect_text(&lx, TOKEN_NUMBER, "2.0F");
    expect_text(&lx, TOKEN_NUMBER, "3.0l");
    expect_text(&lx, TOKEN_NUMBER, "4.0L");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_hex_float(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "0x1p+0 0x1.8p+1 0XABCp-4");
    expect_text(&lx, TOKEN_NUMBER, "0x1p+0");
    expect_text(&lx, TOKEN_NUMBER, "0x1.8p+1");
    expect_text(&lx, TOKEN_NUMBER, "0XABCp-4");
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Strings */
/******************************************************************************/

static void test_strings_plain(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"hello\" \"\" \"world\"");
    expect_text(&lx, TOKEN_STRING, "\"hello\"");
    expect_text(&lx, TOKEN_STRING, "\"\"");
    expect_text(&lx, TOKEN_STRING, "\"world\"");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_strings_escapes_in_span(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"\\n\" \"\\t\" \"\\\\\" \"\\\"\"");
    expect_text(&lx, TOKEN_STRING, "\"\\n\"");
    expect_text(&lx, TOKEN_STRING, "\"\\t\"");
    expect_text(&lx, TOKEN_STRING, "\"\\\\\"");
    expect_text(&lx, TOKEN_STRING, "\"\\\"\"");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_strings_prefixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "L\"wide\" u\"u16\" U\"u32\"");
    expect_text(&lx, TOKEN_STRING, "L\"wide\"");
    expect_text(&lx, TOKEN_STRING, "u\"u16\"");
    expect_text(&lx, TOKEN_STRING, "U\"u32\"");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_string_unterminated(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"oops\n");
    expect_kind(&lx, TOKEN_ERROR);
}

/******************************************************************************/
/* Character literals */
/******************************************************************************/

static void test_char_literals(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "'a' '\\n' '\\\\' '0'");
    expect_text(&lx, TOKEN_CHAR, "'a'");
    expect_text(&lx, TOKEN_CHAR, "'\\n'");
    expect_text(&lx, TOKEN_CHAR, "'\\\\'");
    expect_text(&lx, TOKEN_CHAR, "'0'");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_char_prefixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "L'w' u'u' U'U'");
    expect_text(&lx, TOKEN_CHAR, "L'w'");
    expect_text(&lx, TOKEN_CHAR, "u'u'");
    expect_text(&lx, TOKEN_CHAR, "U'U'");
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Preprocessor */
/******************************************************************************/

static void test_pp_hash(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "#include <stdio.h>\nint x;");
    expect_kind(&lx, TOKEN_HASH);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_LT);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_DOT);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_GT);
    expect_kind(&lx, TOKEN_INT);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_SEMICOLON);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_pp_hash_hash(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "x ## y");
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_HHASH);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Operators */
/******************************************************************************/

static void test_operators_arithmetic(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "+ - * / %");
    expect_kind(&lx, TOKEN_PLUS);
    expect_kind(&lx, TOKEN_MINUS);
    expect_kind(&lx, TOKEN_STAR);
    expect_kind(&lx, TOKEN_SLASH);
    expect_kind(&lx, TOKEN_PERCENT);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_increment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "++ -- += -= *= /= %=");
    expect_kind(&lx, TOKEN_INC);
    expect_kind(&lx, TOKEN_DEC);
    expect_kind(&lx, TOKEN_ADDASGN);
    expect_kind(&lx, TOKEN_SUBASGN);
    expect_kind(&lx, TOKEN_MULASGN);
    expect_kind(&lx, TOKEN_DIVASGN);
    expect_kind(&lx, TOKEN_MODASGN);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_bitwise(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "& | ^ ~ &= |= ^=");
    expect_kind(&lx, TOKEN_AND);
    expect_kind(&lx, TOKEN_OR);
    expect_kind(&lx, TOKEN_XOR);
    expect_kind(&lx, TOKEN_NOT);
    expect_kind(&lx, TOKEN_ANDASGN);
    expect_kind(&lx, TOKEN_ORASGN);
    expect_kind(&lx, TOKEN_XORASGN);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_logical(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "&& || !");
    expect_kind(&lx, TOKEN_LOGAND);
    expect_kind(&lx, TOKEN_LOGOR);
    expect_kind(&lx, TOKEN_LOGNOT);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_comparison(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "== != < <= > >=");
    expect_kind(&lx, TOKEN_EQ);
    expect_kind(&lx, TOKEN_NE);
    expect_kind(&lx, TOKEN_LT);
    expect_kind(&lx, TOKEN_LE);
    expect_kind(&lx, TOKEN_GT);
    expect_kind(&lx, TOKEN_GE);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_shift(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "<< >> <<= >>=");
    expect_kind(&lx, TOKEN_SHL);
    expect_kind(&lx, TOKEN_SHR);
    expect_kind(&lx, TOKEN_SHLASGN);
    expect_kind(&lx, TOKEN_SHRASGN);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_member(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, ". -> ...");
    expect_kind(&lx, TOKEN_DOT);
    expect_kind(&lx, TOKEN_ARROW);
    expect_kind(&lx, TOKEN_ELLIPSIS);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_assign_and_misc(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "= ? : , ; ( ) [ ] { }");
    expect_kind(&lx, TOKEN_ASGN);
    expect_kind(&lx, TOKEN_QUESTION);
    expect_kind(&lx, TOKEN_COLON);
    expect_kind(&lx, TOKEN_COMMA);
    expect_kind(&lx, TOKEN_SEMICOLON);
    expect_kind(&lx, TOKEN_LPAREN);
    expect_kind(&lx, TOKEN_RPAREN);
    expect_kind(&lx, TOKEN_LSQUARE);
    expect_kind(&lx, TOKEN_RSQUARE);
    expect_kind(&lx, TOKEN_LBRACE);
    expect_kind(&lx, TOKEN_RBRACE);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operators_maximal_munch(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, ">>="); expect_kind(&lx, TOKEN_SHRASGN); expect_kind(&lx, TOKEN_EOF);
    lex_create(&lx, FILENAME, "<<="); expect_kind(&lx, TOKEN_SHLASGN); expect_kind(&lx, TOKEN_EOF);
    lex_create(&lx, FILENAME, "..."); expect_kind(&lx, TOKEN_ELLIPSIS);  expect_kind(&lx, TOKEN_EOF);
    lex_create(&lx, FILENAME, "->");  expect_kind(&lx, TOKEN_ARROW);     expect_kind(&lx, TOKEN_EOF);
    lex_create(&lx, FILENAME, "++");  expect_kind(&lx, TOKEN_INC); expect_kind(&lx, TOKEN_EOF);
    lex_create(&lx, FILENAME, "--");  expect_kind(&lx, TOKEN_DEC);    expect_kind(&lx,TOKEN_EOF);
}

/******************************************************************************/
/* Comments */
/******************************************************************************/

static void test_line_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a // this is a comment\nb");
    expect_text(&lx, TOKEN_IDENT, "a");
    expect_text(&lx, TOKEN_IDENT, "b");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_block_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a /* comment */ b");
    expect_text(&lx, TOKEN_IDENT, "a");
    expect_text(&lx, TOKEN_IDENT, "b");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_block_comment_multiline(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a /* line1\n   line2\n   line3 */ b");
    expect_text(&lx, TOKEN_IDENT, "a");
    expect_text(&lx, TOKEN_IDENT, "b");
    token_t t = lex_scan_token(&lx);
    assert_int_equal(t.type, TOKEN_EOF);
}

/******************************************************************************/
/* Location tracking */
/******************************************************************************/

static void test_location_line(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a\nb\nc");
    token_t t;
    t = lex_scan_token(&lx); assert_int_equal(t.loc.row, 1);
    t = lex_scan_token(&lx); assert_int_equal(t.loc.row, 2);
    t = lex_scan_token(&lx); assert_int_equal(t.loc.row, 3);
}

static void test_location_col(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int x;");
    token_t t;
    t = lex_scan_token(&lx); assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx); assert_int_equal(t.loc.col, 5);
    t = lex_scan_token(&lx); assert_int_equal(t.loc.col, 6);
}

static void test_location_after_newline(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int\n    x;");
    token_t t;
    t = lex_scan_token(&lx); assert_int_equal(t.loc.row, 1); assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx); assert_int_equal(t.loc.row, 2); assert_int_equal(t.loc.col, 5);
    t = lex_scan_token(&lx);     assert_int_equal(t.loc.row, 2); assert_int_equal(t.loc.col, 6);
}

/******************************************************************************/
/* Snippets (integration) */
/******************************************************************************/

static void test_snippet_function(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int add(int a, int b) { return a + b; }");
    token_type_t expected[] = {
        TOKEN_INT, TOKEN_IDENT, TOKEN_LPAREN,
        TOKEN_INT, TOKEN_IDENT, TOKEN_COMMA,
        TOKEN_INT, TOKEN_IDENT, TOKEN_RPAREN,
        TOKEN_LBRACE,
        TOKEN_RETURN, TOKEN_IDENT, TOKEN_PLUS, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_RBRACE,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_struct(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "typedef struct { int x; float y; } Point;");
    token_type_t expected[] = {
        TOKEN_TYPEDEF, TOKEN_STRUCT, TOKEN_LBRACE,
        TOKEN_INT,   TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_FLOAT, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_RBRACE, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_pointer_arithmetic(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "p->x = arr[i++];");
    token_type_t expected[] = {
        TOKEN_IDENT, TOKEN_ARROW, TOKEN_IDENT, TOKEN_ASGN,
        TOKEN_IDENT, TOKEN_LSQUARE, TOKEN_IDENT, TOKEN_INC, TOKEN_RSQUARE,
        TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        /* Keywords */
        cmocka_unit_test(test_keywords_basic),
        cmocka_unit_test(test_keywords_control_flow),
        cmocka_unit_test(test_keywords_storage_qualifiers),
        cmocka_unit_test(test_keywords_aggregate),
        cmocka_unit_test(test_keywords_c_extensions),
        cmocka_unit_test(test_keywords_no_prefix_bleed),

        /* Identifiers */
        cmocka_unit_test(test_identifiers),

        /* Numbers */
        cmocka_unit_test(test_numbers_decimal),
        cmocka_unit_test(test_numbers_hex),
        cmocka_unit_test(test_numbers_octal),
        cmocka_unit_test(test_numbers_binary),
        cmocka_unit_test(test_numbers_integer_suffixes),
        cmocka_unit_test(test_numbers_float_decimal),
        cmocka_unit_test(test_numbers_float_suffixes),
        cmocka_unit_test(test_numbers_hex_float),

        /* Strings */
        cmocka_unit_test(test_strings_plain),
        cmocka_unit_test(test_strings_escapes_in_span),
        cmocka_unit_test(test_strings_prefixes),
        cmocka_unit_test(test_string_unterminated),

        /* Character literals */
        cmocka_unit_test(test_char_literals),
        cmocka_unit_test(test_char_prefixes),

        /* Preprocessor */
        cmocka_unit_test(test_pp_hash),
        cmocka_unit_test(test_pp_hash_hash),

        /* Operators */
        cmocka_unit_test(test_operators_arithmetic),
        cmocka_unit_test(test_operators_increment),
        cmocka_unit_test(test_operators_bitwise),
        cmocka_unit_test(test_operators_logical),
        cmocka_unit_test(test_operators_comparison),
        cmocka_unit_test(test_operators_shift),
        cmocka_unit_test(test_operators_member),
        cmocka_unit_test(test_operators_assign_and_misc),
        cmocka_unit_test(test_operators_maximal_munch),

        /* Comments */
        cmocka_unit_test(test_line_comment),
        cmocka_unit_test(test_block_comment),
        cmocka_unit_test(test_block_comment_multiline),

        /* Location tracking */
        cmocka_unit_test(test_location_line),
        cmocka_unit_test(test_location_col),
        cmocka_unit_test(test_location_after_newline),

        /* Snippets */
        cmocka_unit_test(test_snippet_function),
        cmocka_unit_test(test_snippet_struct),
        cmocka_unit_test(test_snippet_pointer_arithmetic),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
