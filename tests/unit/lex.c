#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <string.h>
#include <cmocka.h>

#include "lex.h"
#include "status.h"

#define FILENAME "test.c"

/******************************************************************************/
/* Helpers */
/******************************************************************************/

static void expect_kind(lex_t *lx, token_kind_t expected) {
    token_t t = lex_scan_token(lx);
    assert_int_equal(t.kind, expected);
}

static void expect_text(lex_t *lx, token_kind_t expected_kind,
                        const char *expected_text) {
    token_t t = lex_scan_token(lx);
    assert_int_equal(t.kind, expected_kind);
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
/* Empty / whitespace-only sources */
/******************************************************************************/

static void test_empty_source(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_only_whitespace(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "   \t  \v\f\r  \n  \n  ");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_only_line_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "// just a comment\n");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_only_block_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "/* just a comment */");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_whitespace_and_comments_mixed(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "  // line\n  /* block */  \n  ");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_unterminated_block_comment_at_eof(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "/* unterminated");
    /* The lexer skips the comment entirely; since no star-slash is found,
       it keeps consuming until EOF, then returns TOKEN_EOF from the
       outer scan. */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_line_comment_at_eof_no_newline(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "// comment with no newline");
    expect_kind(&lx, TOKEN_EOF);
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

static void test_identifiers_with_dollar(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "$foo bar$ baz$qux $$ $ x$");
    expect_text(&lx, TOKEN_IDENT, "$foo");
    expect_text(&lx, TOKEN_IDENT, "bar$");
    expect_text(&lx, TOKEN_IDENT, "baz$qux");
    expect_text(&lx, TOKEN_IDENT, "$$");
    expect_text(&lx, TOKEN_IDENT, "$");
    expect_text(&lx, TOKEN_IDENT, "x$");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_identifier_underscore_only(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "__   _a   _0   x_   _");
    expect_text(&lx, TOKEN_IDENT, "__");
    expect_text(&lx, TOKEN_IDENT, "_a");
    expect_text(&lx, TOKEN_IDENT, "_0");
    expect_text(&lx, TOKEN_IDENT, "x_");
    expect_text(&lx, TOKEN_IDENT, "_");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_identifier_after_number(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "123abc");
    expect_kind(&lx, TOKEN_NUMBER);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_EOF);

    lex_create(&lx, FILENAME, "0x1ABCp2foo");
    expect_kind(&lx, TOKEN_NUMBER);
    expect_kind(&lx, TOKEN_IDENT);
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

static void test_numbers_prefix_only(void **state) {
    lex_t lx;

    /* 0x with no hex digits */
    lex_create(&lx, FILENAME, "0x");
    expect_text(&lx, TOKEN_NUMBER, "0x");
    expect_kind(&lx, TOKEN_EOF);

    /* 0X with no hex digits */
    lex_create(&lx, FILENAME, "0X");
    expect_text(&lx, TOKEN_NUMBER, "0X");
    expect_kind(&lx, TOKEN_EOF);

    /* 0b with no binary digits */
    lex_create(&lx, FILENAME, "0b");
    expect_text(&lx, TOKEN_NUMBER, "0b");
    expect_kind(&lx, TOKEN_EOF);

    /* 0B with no binary digits */
    lex_create(&lx, FILENAME, "0B");
    expect_text(&lx, TOKEN_NUMBER, "0B");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_prefix_with_trailing_non_digit(void **state) {
    lex_t lx;

    lex_create(&lx, FILENAME, "0xz");
    expect_text(&lx, TOKEN_NUMBER, "0x");
    expect_text(&lx, TOKEN_IDENT, "z");
    expect_kind(&lx, TOKEN_EOF);

    lex_create(&lx, FILENAME, "0bz");
    expect_text(&lx, TOKEN_NUMBER, "0b");
    expect_text(&lx, TOKEN_IDENT, "z");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_hex_float_prefix_only(void **state) {
    lex_t lx;

    /* 0x without digits but with p exponent - but there's nothing before p */
    lex_create(&lx, FILENAME, "0xp+0");
    /* _numeric sees 0, matches x for hex, consumes no hex digits
       (p is not a hex digit), then matches '.': no (p != '.'),
       then _numeric_consume_exp(lx, 'p') - but _peek is 'p', matches,
       then advances past p, then +, then 0. So the whole thing is consumed. */
    expect_text(&lx, TOKEN_NUMBER, "0xp+0");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_separator_edge_cases(void **state) {
    lex_t lx;

    /* Separator in decimal */
    lex_create(&lx, FILENAME, "1'000'000");
    expect_text(&lx, TOKEN_NUMBER, "1'000'000");
    expect_kind(&lx, TOKEN_EOF);

    /* Separator in hex */
    lex_create(&lx, FILENAME, "0xDEAD'BEEF");
    expect_text(&lx, TOKEN_NUMBER, "0xDEAD'BEEF");
    expect_kind(&lx, TOKEN_EOF);

    /* Separator in binary */
    lex_create(&lx, FILENAME, "0b1010'0101");
    expect_text(&lx, TOKEN_NUMBER, "0b1010'0101");
    expect_kind(&lx, TOKEN_EOF);

    /* Separator in octal */
    lex_create(&lx, FILENAME, "0'777");
    expect_text(&lx, TOKEN_NUMBER, "0'777");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_suffix_followed_by_ident(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "1uL");
    /* u and L are both valid suffixes, so "1uL" is a single number token. */
    expect_text(&lx, TOKEN_NUMBER, "1uL");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_float_after_dot_without_digits(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, ". .5 1.5 .0");
    expect_kind(&lx, TOKEN_DOT);
    expect_text(&lx, TOKEN_NUMBER, ".5");
    expect_text(&lx, TOKEN_NUMBER, "1.5");
    expect_text(&lx, TOKEN_NUMBER, ".0");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_numbers_exponent_without_digits(void **state) {
    lex_t lx;

    /* 1e (no exponent digits) - should error */
    lex_create(&lx, FILENAME, "1e");
    /* _numeric_consume_exp sees 'e', advances, _peek is '\0',
       then ch < '0' || ch > '9' → error. */
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);

    /* 1e+ (no exponent digits after sign) */
    lex_create(&lx, FILENAME, "1e+");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);

    /* 1e- (no exponent digits after sign) */
    lex_create(&lx, FILENAME, "1e-");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_hex_float_exponent_without_digits(void **state) {
    lex_t lx;

    /* 0x1p (no exponent digits) */
    lex_create(&lx, FILENAME, "0x1p");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);

    /* 0x1p+ (no exponent digits after sign) */
    lex_create(&lx, FILENAME, "0x1p+");
    expect_kind(&lx, TOKEN_ERROR);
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

static void test_string_unterminated_eof(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"no newline");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_string_escape_sequences(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"\\0\" \"\\x41\" \"\\123\" \"\\u1234\"");
    expect_text(&lx, TOKEN_STRING, "\"\\0\"");
    expect_text(&lx, TOKEN_STRING, "\"\\x41\"");
    expect_text(&lx, TOKEN_STRING, "\"\\123\"");
    expect_text(&lx, TOKEN_STRING, "\"\\u1234\"");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_string_escape_newline(void **state) {
    lex_t lx;
    /* Escaped newline inside string: "foo\\\nbar" */
    lex_create(&lx, FILENAME, "\"foo\\\nbar\"");
    /* The lexer sees \, then advances (skips the newline),
       then continues until ". The newline is consumed as part of
       the string content. */
    expect_text(&lx, TOKEN_STRING, "\"foo\\\nbar\"");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_empty_string_prefixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "L\"\" u\"\" U\"\"");
    expect_text(&lx, TOKEN_STRING, "L\"\"");
    expect_text(&lx, TOKEN_STRING, "u\"\"");
    expect_text(&lx, TOKEN_STRING, "U\"\"");
    expect_kind(&lx, TOKEN_EOF);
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

static void test_char_unterminated_eof(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "'a");
    /* No newline, just EOF. */
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_char_unterminated_newline(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "'a\n");
    /* The newline inside a char literal triggers an error. */
    expect_kind(&lx, TOKEN_ERROR);
    /* After the error, only EOF remains. */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_char_escape_sequences(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "'\\x41' '\\012' '\\0'");
    expect_text(&lx, TOKEN_CHAR, "'\\x41'");
    expect_text(&lx, TOKEN_CHAR, "'\\012'");
    expect_text(&lx, TOKEN_CHAR, "'\\0'");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_char_multibyte(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "'ab' '\\x41\\x42'");
    /* C allows multi-byte character constants (implementation-defined). */
    expect_text(&lx, TOKEN_CHAR, "'ab'");
    expect_text(&lx, TOKEN_CHAR, "'\\x41\\x42'");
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
    expect_kind(&lx, TOKEN_ASTERISK);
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
    assert_int_equal(t.kind, TOKEN_EOF);
}

static void test_empty_block_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "/**/");
    /* Should be a no-op comment, then EOF. */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_block_comment_with_nested_star(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a /* ** */ b");
    expect_text(&lx, TOKEN_IDENT, "a");
    expect_text(&lx, TOKEN_IDENT, "b");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_comment_and_whitespace_between_tokens(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int/**/x//line\n+/*block*/y");
    expect_kind(&lx, TOKEN_INT);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_PLUS);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_slash_not_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a/b");
    /* / is not followed by / or *, so it's a division operator. */
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_SLASH);
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Error handling / unsupported characters */
/******************************************************************************/

static void test_unsupported_characters(void **state) {
    lex_t lx;

    /* @ triggers error (not in any character class). */
    lex_create(&lx, FILENAME, "@");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);

    /* ` triggers error (not in any character class). */
    lex_create(&lx, FILENAME, "`");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);

    /* Multi-byte UTF-8 chars like € may pass _is_alpha and form an identifier. */
    lex_create(&lx, FILENAME, "@int`");
    expect_kind(&lx, TOKEN_ERROR);  /* @ */
    expect_kind(&lx, TOKEN_INT);    /* int */
    expect_kind(&lx, TOKEN_ERROR);  /* ` */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_error_recovery(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "@ int ` x");
    expect_kind(&lx, TOKEN_ERROR);  /* @ -> unrecognized */
    expect_kind(&lx, TOKEN_INT);    /* int -> keyword */
    expect_kind(&lx, TOKEN_ERROR);  /* ` -> unrecognized */
    expect_kind(&lx, TOKEN_IDENT);  /* x -> identifier */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_multiple_errors_in_a_row(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "@@``");
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_ERROR);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_error_token_location(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int @ x");
    token_t t;
    t = lex_scan_token(&lx);  /* int at col 1, len 3 */
    assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx);  /* @ error - col has advanced past @ */
    assert_int_equal(t.kind, TOKEN_ERROR);
    assert_int_equal(t.loc.col, 6);
    t = lex_scan_token(&lx);  /* x at col 7 */
    assert_int_equal(t.loc.col, 7);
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

static void test_location_after_line_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a // comment\nb");
    token_t t;
    t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 1);
    assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 2);
    assert_int_equal(t.loc.col, 1);
}

static void test_location_after_block_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a /* comment */ b");
    token_t t;
    t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 1);
    assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 1);
    assert_int_equal(t.loc.col, 17);  /* 'b' after the comment */
}

static void test_location_multiline_block_comment(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "a /*\ncomment\n*/ b");
    token_t t;
    t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 1);
    assert_int_equal(t.loc.col, 1);
    t = lex_scan_token(&lx);
    /* After two newlines inside the comment, we are on row 3. */
    assert_int_equal(t.loc.row, 3);
    assert_int_equal(t.loc.col, 4);
}

static void test_location_whitespace_only_line(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "  \n  x");
    token_t t = lex_scan_token(&lx);
    assert_int_equal(t.loc.row, 2);
    assert_int_equal(t.loc.col, 3);
    expect_kind(&lx, TOKEN_EOF);
}

static void test_location_filename(void **state) {
    lex_t lx;
    lex_create(&lx, "myfile.c", "int x;");
    token_t t = lex_scan_token(&lx);
    assert_string_equal(t.loc.filename, "myfile.c");
    t = lex_scan_token(&lx);
    assert_string_equal(t.loc.filename, "myfile.c");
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
/* Operator edge cases */
/******************************************************************************/

static void test_operator_dot_without_following_digit(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, ". .x ... .");
    expect_kind(&lx, TOKEN_DOT);
    expect_kind(&lx, TOKEN_DOT);    /* .x → DOT then IDENT */
    expect_kind(&lx, TOKEN_IDENT);
    expect_kind(&lx, TOKEN_ELLIPSIS);
    expect_kind(&lx, TOKEN_DOT);    /* ... then . */
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operator_dot_with_following_digit(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, ".5 1.5 .0");
    expect_text(&lx, TOKEN_NUMBER, ".5");
    expect_text(&lx, TOKEN_NUMBER, "1.5");
    expect_text(&lx, TOKEN_NUMBER, ".0");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_operator_hash_variants(void **state) {
    lex_t lx;

    lex_create(&lx, FILENAME, "#");
    expect_kind(&lx, TOKEN_HASH);
    expect_kind(&lx, TOKEN_EOF);

    lex_create(&lx, FILENAME, "##");
    expect_kind(&lx, TOKEN_HHASH);
    expect_kind(&lx, TOKEN_EOF);

    /* ### → ## then # */
    lex_create(&lx, FILENAME, "###");
    expect_kind(&lx, TOKEN_HHASH);
    expect_kind(&lx, TOKEN_HASH);
    expect_kind(&lx, TOKEN_EOF);
}

/******************************************************************************/
/* Integration: lex_scan_tokens */
/******************************************************************************/

static void test_scan_tokens_empty(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "");

    buffer_t buff;
    BUFFER_CREATE(&buff, token_t);
    int ret = lex_scan_tokens(&lx, &buff);
    assert_int_equal(ret, STATUS_OK);
    assert_int_equal(buff.count, 1);  /* just TOKEN_EOF */

    token_t *tok = (token_t *)buff.data;
    assert_int_equal(tok[0].kind, TOKEN_EOF);

    buffer_release(&buff);
}

static void test_scan_tokens_simple(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int x = 42;");

    buffer_t buff;
    BUFFER_CREATE(&buff, token_t);
    int ret = lex_scan_tokens(&lx, &buff);
    assert_int_equal(ret, STATUS_OK);

    token_kind_t expected[] = {
        TOKEN_INT, TOKEN_IDENT, TOKEN_ASGN, TOKEN_NUMBER, TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    assert_int_equal(buff.count, sizeof expected / sizeof expected[0]);

    token_t *tok = (token_t *)buff.data;
    for (size_t i = 0; i < buff.count; i++)
        assert_int_equal(tok[i].kind, expected[i]);

    buffer_release(&buff);
}

static void test_scan_tokens_with_errors(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int @ x");

    buffer_t buff;
    BUFFER_CREATE(&buff, token_t);
    int ret = lex_scan_tokens(&lx, &buff);
    assert_int_equal(ret, STATUS_OK);
    assert_int_equal(buff.count, 4);  /* INT, ERROR, IDENT, EOF */

    token_t *tok = (token_t *)buff.data;
    assert_int_equal(tok[0].kind, TOKEN_INT);
    assert_int_equal(tok[1].kind, TOKEN_ERROR);
    assert_int_equal(tok[2].kind, TOKEN_IDENT);
    assert_int_equal(tok[3].kind, TOKEN_EOF);

    buffer_release(&buff);
}

static void test_scan_tokens_unterminated_string(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "\"oops");

    buffer_t buff;
    BUFFER_CREATE(&buff, token_t);
    int ret = lex_scan_tokens(&lx, &buff);
    assert_int_equal(ret, STATUS_OK);
    /* ERROR token for unterminated string, then EOF. */
    assert_int_equal(buff.count, 2);

    token_t *tok = (token_t *)buff.data;
    assert_int_equal(tok[0].kind, TOKEN_ERROR);
    assert_int_equal(tok[1].kind, TOKEN_EOF);

    buffer_release(&buff);
}

/******************************************************************************/
/* Snippets (integration) */
/******************************************************************************/

static void test_snippet_function(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "int add(int a, int b) { return a + b; }");
    token_kind_t expected[] = {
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
    token_kind_t expected[] = {
        TOKEN_TYPEDEF, TOKEN_STRUCT, TOKEN_LBRACE,
        TOKEN_INT,   TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_FLOAT, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_RBRACE, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_for_loop(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "for (int i = 0; i < 10; i++) {}");
    token_kind_t expected[] = {
        TOKEN_FOR, TOKEN_LPAREN,
        TOKEN_INT, TOKEN_IDENT, TOKEN_ASGN, TOKEN_NUMBER, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_LT, TOKEN_NUMBER, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_INC,
        TOKEN_RPAREN, TOKEN_LBRACE, TOKEN_RBRACE,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_mixed_operators(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "x <<= 2; y >>= 3; a &= b; c |= d; e ^= f;");
    token_kind_t expected[] = {
        TOKEN_IDENT, TOKEN_SHLASGN, TOKEN_NUMBER, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_SHRASGN, TOKEN_NUMBER, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_ANDASGN, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_ORASGN,  TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_IDENT, TOKEN_XORASGN, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_preprocessor_directive(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "#define FOO 42\nint x;");
    token_kind_t expected[] = {
        TOKEN_HASH,
        TOKEN_IDENT,   /* define */
        TOKEN_IDENT,   /* FOO */
        TOKEN_NUMBER,  /* 42 */
        TOKEN_INT, TOKEN_IDENT, TOKEN_SEMICOLON,
        TOKEN_EOF,
    };
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++)
        expect_kind(&lx, expected[i]);
}

static void test_snippet_hex_float_with_suffixes(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "0x1.0p+2f 0xABCDp-4L");
    expect_text(&lx, TOKEN_NUMBER, "0x1.0p+2f");
    expect_text(&lx, TOKEN_NUMBER, "0xABCDp-4L");
    expect_kind(&lx, TOKEN_EOF);
}

static void test_snippet_pointer_arithmetic(void **state) {
    lex_t lx;
    lex_create(&lx, FILENAME, "p->x = arr[i++];");
    token_kind_t expected[] = {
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

        /* Empty / whitespace */
        cmocka_unit_test(test_empty_source),
        cmocka_unit_test(test_only_whitespace),
        cmocka_unit_test(test_only_line_comment),
        cmocka_unit_test(test_only_block_comment),
        cmocka_unit_test(test_whitespace_and_comments_mixed),
        cmocka_unit_test(test_unterminated_block_comment_at_eof),
        cmocka_unit_test(test_line_comment_at_eof_no_newline),

        /* Identifiers */
        cmocka_unit_test(test_identifiers),
        cmocka_unit_test(test_identifiers_with_dollar),
        cmocka_unit_test(test_identifier_underscore_only),
        cmocka_unit_test(test_identifier_after_number),

        /* Numbers */
        cmocka_unit_test(test_numbers_decimal),
        cmocka_unit_test(test_numbers_hex),
        cmocka_unit_test(test_numbers_octal),
        cmocka_unit_test(test_numbers_binary),
        cmocka_unit_test(test_numbers_integer_suffixes),
        cmocka_unit_test(test_numbers_float_decimal),
        cmocka_unit_test(test_numbers_float_suffixes),
        cmocka_unit_test(test_numbers_hex_float),
        cmocka_unit_test(test_numbers_prefix_only),
        cmocka_unit_test(test_numbers_prefix_with_trailing_non_digit),
        cmocka_unit_test(test_numbers_hex_float_prefix_only),
        cmocka_unit_test(test_numbers_separator_edge_cases),
        cmocka_unit_test(test_numbers_suffix_followed_by_ident),
        cmocka_unit_test(test_float_after_dot_without_digits),
        cmocka_unit_test(test_numbers_exponent_without_digits),
        cmocka_unit_test(test_hex_float_exponent_without_digits),

        /* Strings */
        cmocka_unit_test(test_strings_plain),
        cmocka_unit_test(test_strings_escapes_in_span),
        cmocka_unit_test(test_strings_prefixes),
        cmocka_unit_test(test_string_unterminated),
        cmocka_unit_test(test_string_unterminated_eof),
        cmocka_unit_test(test_string_escape_sequences),
        cmocka_unit_test(test_string_escape_newline),
        cmocka_unit_test(test_empty_string_prefixes),

        /* Character literals */
        cmocka_unit_test(test_char_literals),
        cmocka_unit_test(test_char_prefixes),
        cmocka_unit_test(test_char_unterminated_eof),
        cmocka_unit_test(test_char_unterminated_newline),
        cmocka_unit_test(test_char_escape_sequences),
        cmocka_unit_test(test_char_multibyte),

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
        cmocka_unit_test(test_operator_dot_without_following_digit),
        cmocka_unit_test(test_operator_dot_with_following_digit),
        cmocka_unit_test(test_operator_hash_variants),

        /* Comments */
        cmocka_unit_test(test_line_comment),
        cmocka_unit_test(test_block_comment),
        cmocka_unit_test(test_block_comment_multiline),
        cmocka_unit_test(test_empty_block_comment),
        cmocka_unit_test(test_block_comment_with_nested_star),
        cmocka_unit_test(test_comment_and_whitespace_between_tokens),
        cmocka_unit_test(test_slash_not_comment),

        /* Error handling */
        cmocka_unit_test(test_unsupported_characters),
        cmocka_unit_test(test_error_recovery),
        cmocka_unit_test(test_multiple_errors_in_a_row),
        cmocka_unit_test(test_error_token_location),

        /* Location tracking */
        cmocka_unit_test(test_location_line),
        cmocka_unit_test(test_location_col),
        cmocka_unit_test(test_location_after_newline),
        cmocka_unit_test(test_location_after_line_comment),
        cmocka_unit_test(test_location_after_block_comment),
        cmocka_unit_test(test_location_multiline_block_comment),
        cmocka_unit_test(test_location_whitespace_only_line),
        cmocka_unit_test(test_location_filename),

        /* lex_scan_tokens integration */
        cmocka_unit_test(test_scan_tokens_empty),
        cmocka_unit_test(test_scan_tokens_simple),
        cmocka_unit_test(test_scan_tokens_with_errors),
        cmocka_unit_test(test_scan_tokens_unterminated_string),

        /* Snippets */
        cmocka_unit_test(test_snippet_function),
        cmocka_unit_test(test_snippet_struct),
        cmocka_unit_test(test_snippet_for_loop),
        cmocka_unit_test(test_snippet_mixed_operators),
        cmocka_unit_test(test_snippet_preprocessor_directive),
        cmocka_unit_test(test_snippet_hex_float_with_suffixes),
        cmocka_unit_test(test_snippet_pointer_arithmetic),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
