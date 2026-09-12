/* MCC parser corpus: valid/mixed/control_flow.c
 *
 * Purpose: exercise combined control flow: if-without-else,
 *   switch, and loops in one translation unit (no else: known
 *   parser limitation).
 * Features: if without else, sequential ifs, switch/case/
 *   default/break, while loop, nested blocks.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int cf_abs(int v) {
    if (v < 0) {
        return 0 - v;
    }
    return v;
}
int cf_classify(int v) {
    int r = 0;
    if (v > 0) {
        r = 1;
    }
    if (v < 0) {
        r = 2;
    }
    switch (r) {
    case 0:
        r = 10;
        break;
    case 1:
        r = 11;
        break;
    default:
        r = 12;
        break;
    }
    while (r > 20) {
        r = r - 1;
    }
    return r;
}
