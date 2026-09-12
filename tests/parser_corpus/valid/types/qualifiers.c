/* MCC parser corpus: valid/types/qualifiers.c
 *
 * Purpose: exercise const/volatile/restrict qualifier placement
 *   on objects, pointers, and locals.
 * Features: const, volatile, const volatile, pointer const,
 *   pointer to const, pointer to volatile, restrict pointer,
 *   string literal through const pointer.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
const int tq_limit = 64;
volatile int tq_tick;
const volatile int tq_status = 1;
int *const tq_fixed;
const int *tq_ro;
volatile int *tq_hw;
int *restrict tq_seq;
const char *const tq_name = "mcc";
long tq_mix(int n) {
    const int step = 2;
    volatile int acc = n;
    acc = acc + step;
    return acc;
}
