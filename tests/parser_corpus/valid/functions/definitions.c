/* MCC parser corpus: valid/functions/definitions.c
 *
 * Purpose: exercise function definitions with bodies: simple
 *   return, loop with locals, static helper, and cross-calls.
 * Features: function definitions, local declarations, while
 *   loop, static function, call expression, return expressions.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int fd_add(int a, int b) {
    return a + b;
}
long fd_fact(int n) {
    long acc = 1;
    int i = 1;
    while (i < n) {
        acc = acc * i;
        i = i + 1;
    }
    return acc;
}
static int fd_helper(int x) {
    return x * 2;
}
int fd_use(int v) {
    int r = fd_helper(v);
    return r + 1;
}
