/* MCC parser corpus: valid/initializers/designated.c
 *
 * Purpose: exercise C99 designated initializers. Each struct is
 *   defined and initialized in ONE declaration with a FRESH tag
 *   (never reuse a tag in one TU: known parser limitation).
 * Features: .field designators, multiple designators, mixed
 *   positional/designated items, [index] designators, chained
 *   .field[index] designation.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
struct DG01 { int a; int b; } dg_obj = { .b = 10 };
struct DG02 { int x; int y; } dg_both = { .x = 1, .y = 2 };
struct DG03 { int p; int q; } dg_mix = { 1, .q = 2 };
int dg_slots[6] = { [2] = 10, [4] = 20 };
struct DG04 { int v[3]; int w; } dg_chain = { .v[1] = 5 };
struct DG05 { int m; int n; } dg_single = { .m = 7 };
