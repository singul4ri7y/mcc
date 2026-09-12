/* MCC parser corpus: invalid/declarations/bad_declarator.c
 *
 * Purpose: negative test: declaration with a missing declarator
 *   must report a parse error while the following declaration
 *   remains recoverable.
 * Features: malformed init-declarator, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int = 3;
int ib_ok;
