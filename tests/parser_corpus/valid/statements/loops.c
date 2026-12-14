/* MCC parser corpus: valid/statements/loops.c
 *
 * Purpose: exercise all three iteration statements, including
 *   the C99 for-with-declaration form, break, and continue.
 * Features: while, do-while, for with expression clauses,
 *   for with declaration, break, continue, postfix ++.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int lp_sum(int n) {
    int total = 0;
    int i = 0;
    while (i < n) {
        total = total + i;
        i++;
    }
    return total;
}
int lp_count(int n) {
    int k = 0;
    int j;
    for (j = 0; j < n; j = j + 1) {
        k = k + 1;
    }
    for (int t = 0; t < n; t = t + 1) {
        k = k + t;
        if (k > 100) {
            break;
        }
    }
    do {
        k = k - 1;
        if (k < 0) {
            k = 0;
            continue;
        }
    } while (k > n);
    return k;
}
