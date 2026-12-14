/* MCC parser corpus: valid/expressions/logical_bitwise.c
 *
 * Purpose: exercise logical and bitwise operators plus their
 *   precedence boundaries (e.g. & binds tighter than ==).
 * Features: &&, ||, !, &, |, ^, ~, <<, >>, precedence nesting.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int lb_r1 = 1 && 0;
int lb_r2 = 1 || 0 || 1;
int lb_r3 = 5 & 3;
int lb_r4 = 5 | 2;
int lb_r5 = 5 ^ 3;
int lb_r6 = ~5;
int lb_r7 = 1 << 4;
int lb_r8 = 256 >> 3;
int lb_r9 = 1 && 1 || 0;
int lb_r10 = !0;
int lb_r11 = 5 & 3 | 1;
int lb_r12 = 5 ^ 3 & 6;
