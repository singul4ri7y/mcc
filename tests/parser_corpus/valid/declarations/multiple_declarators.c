/* MCC parser corpus: valid/declarations/multiple_declarators.c
 *
 * Purpose: exercise comma-separated init-declarator lists, mixing
 *   plain, initialized, pointer, and array declarators.
 * Features: multiple declarators, mixed pointer declarator,
 *   per-declarator initializers, array declarator in list.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int md_a, md_b, md_c;
int md_x = 1, md_y = 2, md_z = 3;
int *md_p, md_q;
char md_c1 = 'a', md_c2 = 'b';
long md_m1, *md_m2, md_m3[4];
static int md_s1, md_s2 = 9;
const float md_f1 = 1.5, md_f2 = 2.5;
int md_sum = 1 + 2, md_prod = 3 * 4;
