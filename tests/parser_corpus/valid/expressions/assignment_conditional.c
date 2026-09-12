/* MCC parser corpus: valid/expressions/assignment_conditional.c
 *
 * Purpose: exercise assignment operators and the conditional
 *   operator, including right-associative assignment chains.
 * Features: =, +=, -=, *=, /=, %=, <<=, >>=, &=, ^=, ?:,
 *   nested conditional (right assoc), assignment chains.
 *   NOTE: |= is intentionally absent (not in grammar.txt).
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int ac_max = 1 ? 2 : 3;
int ac_nested = 0 ? 1 : 1 ? 2 : 3;
int ac_pick = 1 || 0 ? 4 : 5;
int ac_chain = 1;
int ac_fn(int v) {
    int loc = v;
    loc = v + 1;
    loc += 2 * v;
    loc -= 1;
    loc *= 2;
    loc /= 3;
    loc %= 5;
    loc <<= 1;
    loc >>= 1;
    loc &= 7;
    loc ^= loc;
    return loc;
}
