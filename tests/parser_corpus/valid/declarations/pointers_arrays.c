/* MCC parser corpus: valid/declarations/pointers_arrays.c
 *
 * Purpose: exercise pointer declarators (single/double) and array
 *   declarators (1-D, 2-D, array of pointers) without any
 *   parenthesized declarators.
 * Features: *, **, fixed-size arrays, multidimensional arrays,
 *   array of pointers, string literal initializer.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int *pa_p;
int **pa_pp;
char *pa_name;
const char *pa_text = "hello";
int pa_vec[10];
int pa_mat[2][3];
int *pa_ptrs[4];
char pa_buf[16];
double *pa_dp;
long pa_tail[8];
