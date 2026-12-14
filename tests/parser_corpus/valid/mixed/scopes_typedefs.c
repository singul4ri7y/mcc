/* MCC parser corpus: valid/mixed/scopes_typedefs.c
 *
 * Purpose: exercise typedef visibility across file, function,
 *   and nested block scopes, including shadowing in an inner
 *   block and a function-local typedef.
 * Features: file-scope typedef, use before/inside functions,
 *   nested block shadowing, function-local typedef.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
typedef int sc_count_t;
sc_count_t sc_total = 0;
int sc_demo(int n) {
    sc_count_t acc = 0;
    {
        sc_count_t acc = 100;
        acc = acc + n;
        sc_total = acc;
    }
    acc = acc + 1;
    return acc;
}
typedef unsigned long sc_id_t;
sc_id_t sc_next(sc_id_t cur) {
    typedef int sc_step_t;
    sc_step_t s = 2;
    return cur + s;
}
