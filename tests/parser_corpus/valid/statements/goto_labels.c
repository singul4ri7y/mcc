/* MCC parser corpus: valid/statements/goto_labels.c
 *
 * Purpose: exercise goto jumps and programmer-defined labels,
 *   forward and backward, without any else branches.
 * Features: goto, named labels, forward jump, backward jump
 *   forming a loop, label before a return statement.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int gl_demo(int v) {
    int r = 0;
    if (v) {
        r = 1;
        goto done;
    }
    r = 2;
done:
    return r;
}
int gl_loop(int n) {
    int i = 0;
again:
    i = i + 1;
    if (i < n) {
        goto again;
    }
    return i;
}
