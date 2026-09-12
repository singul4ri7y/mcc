/* MCC parser corpus: invalid/statements/bad_if_header.c
 *
 * Purpose: negative test: if header missing the closing paren
 *   must report a parse error without crashing; the if and the
 *   trailing return remain visible after recovery.
 * Features: malformed if header, error recovery.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int bh_if(int a) {
    if (a {
        return 1;
    }
    return 0;
}
