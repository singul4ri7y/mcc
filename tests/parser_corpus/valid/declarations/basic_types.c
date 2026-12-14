/* MCC parser corpus: valid/declarations/basic_types.c
 *
 * Purpose: exercise plain object declarations over the core C99
 *   builtin type specifiers (one declarator per declaration).
 * Features: char, short, int, long, long long, float, double,
 *   signed, unsigned specifier combinations.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int bi_count;
char bi_letter;
short bi_small;
long bi_big;
float bi_ratio;
double bi_precise;
signed int bi_signed_val;
unsigned int bi_flags;
long long bi_huge;
unsigned long bi_ubig;
signed char bi_schar;
unsigned char bi_uchar;
long double bi_ldouble;
