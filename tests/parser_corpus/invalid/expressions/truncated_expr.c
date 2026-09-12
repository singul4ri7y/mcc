/* MCC parser corpus: invalid/expressions/truncated_expr.c
 *
 * Purpose: negative test: initializer with a truncated binary
 *   expression (dangling operator) must report a parse error.
 * Features: incomplete additive expression, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int te_x = 1 + ;
int te_y = 2;
