/* MCC parser corpus: valid/functions/variadic_kr.c
 *
 * Purpose: exercise variadic prototypes and an old-style K&R
 *   function definition (both supported by the grammar).
 * Features: ... variadic parameters, K&R identifier parameter
 *   list with separate declarations, multi-argument call.
 * Standard: ISO C99 (valid; K&R definitions are accepted by
 *   the MCC grammar as a documented extension point).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int vk_sum(int n, ...);
int vk_log(const char *fmt, ...);
int vk_old(a, b) int a; int b; {
    return a + b;
}
int vk_call(int x) {
    int r = vk_sum(x, 1, 2);
    return r;
}
