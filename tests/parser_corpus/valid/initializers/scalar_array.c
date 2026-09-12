/* MCC parser corpus: valid/initializers/scalar_array.c
 *
 * Purpose: exercise scalar and array initializers: plain, braced,
 *   string, partial, multidimensional, and trailing-comma forms.
 * Features: expression init, brace init, string init of pointer
 *   and char array, partial init, nested brace init, trailing
 *   comma in initializer list.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int ia_one = 42;
int ia_expr = 1 + 2 * 3;
int ia_braced = { 7 };
double ia_f = 2.5;
const char *ia_hi = "hi";
char ia_word[4] = "abc";
int ia_list[3] = { 1, 2, 3 };
int ia_partial[5] = { 1, 2 };
int ia_matrix[2][2] = { { 1, 2 }, { 3, 4 } };
int ia_trail[3] = { 1, 2, 3, };
long ia_seq[4] = { 10, 20, 30, 40 };
