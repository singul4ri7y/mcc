/* MCC parser corpus: invalid/recovery/recover_func.c
 *
 * Purpose: recovery test: a malformed declaration reports an
 *   error but the following function definition is still
 *   parsed and retained.
 * Features: panic-mode recovery across external declarations.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int = ;
int rf_f(int a) {
    return a;
}
