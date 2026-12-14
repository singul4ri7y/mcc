/* MCC parser corpus: valid/expressions/arithmetic.c
 *
 * Purpose: exercise additive, multiplicative, shift, and unary
 *   arithmetic operators plus precedence boundaries.
 * Features: +, -, *, /, %, <<, unary +/-, parenthesized grouping,
 *   precedence of * over +, << below +.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int ae_r1 = 1 + 2 * 3;
int ae_r2 = 10 - 4 - 3;
int ae_r3 = 20 / 4 + 1;
int ae_r4 = 20 % 7;
int ae_r5 = 1 + 2 << 3;
int ae_r6 = -5 + 8;
int ae_r7 = (1 + 2) * 3;
int ae_r8 = 100 * 2 / 5;
double ae_f1 = 1.5 + 2.5 * 2.0;
int ae_r9 = 2 * 3 % 4;
int ae_r10 = 10 - +2;
int ae_r11 = -2 * -3;
