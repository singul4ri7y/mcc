/* MCC parser corpus: invalid/declarations/missing_semicolon.c
 *
 * Purpose: negative test: missing semicolon between two object
 *   declarations must report a parse error (recovery keeps both
 *   declarator names visible).
 * Features: declaration separator error, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int im_x int im_y;
