/* MCC parser corpus: invalid/statements/bad_for_header.c
 *
 * Purpose: negative test: for header with an empty init
 *   declaration must report a parse error without crashing;
 *   the loop and the trailing return remain visible.
 * Features: malformed for init clause, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int bh_for(int a) {
    for (int i = ; i < 10; i = i + 1) {
        return 1;
    }
    return 0;
}
