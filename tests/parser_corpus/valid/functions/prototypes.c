/* MCC parser corpus: valid/functions/prototypes.c
 *
 * Purpose: exercise function prototype declarations with varied
 *   parameter lists and return types (empty () form, never the
 *   rejected (void) form).
 * Features: multi-param prototypes, empty parameter list,
 *   pointer return, array parameter, static/extern prototypes.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int fp_add(int a, int b);
long fp_mul(long a, long b, long c);
char *fp_name(int id);
int fp_nop();
double fp_mix(int a, double b, char c);
int fp_arr(int data[10], int n);
static int fp_local(int x);
extern int fp_far(int x);
