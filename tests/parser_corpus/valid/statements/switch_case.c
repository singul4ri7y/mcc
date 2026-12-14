/* MCC parser corpus: valid/statements/switch_case.c
 *
 * Purpose: exercise switch selection with case/default labels,
 *   with and without break termination.
 * Features: switch, case with constant expressions, default,
 *   break, return inside switch arms.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int sw_kind(int v) {
    switch (v) {
    case 0:
        return 0;
    case 1:
        return 1;
    case 2:
        return 2;
    default:
        return 9;
    }
}
int sw_fall(int v) {
    int r = 0;
    switch (v) {
    case 1:
        r = 10;
        break;
    case 2:
        r = 20;
        break;
    default:
        r = 30;
        break;
    }
    return r;
}
