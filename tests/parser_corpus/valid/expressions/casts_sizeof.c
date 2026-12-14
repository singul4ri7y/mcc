/* MCC parser corpus: valid/expressions/casts_sizeof.c
 *
 * Purpose: exercise cast expressions and both sizeof forms.
 * Features: (int)/(double)/(long) casts, cast of parenthesized
 *   expression, sizeof(type-name), sizeof expression, cast of
 *   a sizeof result.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int cs_a = (int)3.7;
double cs_b = (double)3;
int cs_c = (int)(1 + 2);
double cs_d = (double)(3 / 2);
int cs_e = sizeof(int);
int cs_f = sizeof cs_a;
int cs_g = sizeof(double);
int cs_h = (int)sizeof(int);
long cs_i = (long)cs_a;
int cs_fn(int v) {
    int n = (int)(v * 2.5);
    return (int)sizeof(int) + n;
}
