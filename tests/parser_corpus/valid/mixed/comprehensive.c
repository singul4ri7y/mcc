/* MCC parser corpus: valid/mixed/comprehensive.c
 *
 * Purpose: small realistic program combining typedef, struct,
 *   enum, globals, loops, if-without-else, switch, and calls.
 *   Each tag is defined once and never re-mentioned (known
 *   parser limitation); no else, no (void), no parenthesized
 *   declarators.
 * Features: typedef member type, struct object with init,
 *   enum object, for loop, nested if, switch, helper call.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
typedef unsigned int cp_flags_t;
struct CP_cfg { int limit; int step; cp_flags_t flags; } cp_cfg = { 100, 2, 7 };
enum CP_state { CP_IDLE, CP_RUN, CP_DONE } cp_state = 0;
int cp_advance(int cur, int n) {
    int i = 0;
    int acc = cur;
    for (i = 0; i < n; i = i + 1) {
        acc = acc + 1;
        if (acc > 1000) {
            acc = 1000;
        }
    }
    return acc;
}
int cp_run(int n) {
    int v = cp_advance(0, n);
    cp_state = 2;
    switch (v) {
    case 0:
        cp_state = 1;
        break;
    default:
        cp_state = 2;
        break;
    }
    return v;
}
