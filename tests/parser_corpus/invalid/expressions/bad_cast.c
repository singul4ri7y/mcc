/* MCC parser corpus: invalid/expressions/bad_cast.c
 *
 * Purpose: negative test: cast with a missing operand expression
 *   must report a parse error.
 * Features: incomplete cast expression, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int bc_x = (int);
int bc_y = 3;
