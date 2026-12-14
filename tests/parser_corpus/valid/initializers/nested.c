/* MCC parser corpus: valid/initializers/nested.c
 *
 * Purpose: exercise nested (multi-level) brace initializer lists
 *   for multidimensional arrays and nested structs.
 * Features: 2-D array init, struct with array member init,
 *   nested struct positional init, 3-D array init. Each struct
 *   tag is fresh and used in one declaration only.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int ne_grid[2][2] = { { 1, 2 }, { 3, 4 } };
struct NE01 { int a[2]; int b; } ne_rec = { { 1, 2 }, 3 };
struct NE02 { struct NE03 { int x; int y; } inner; int z; } ne_deep = { { 4, 5 }, 6 };
int ne_cube[2][2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
long ne_seq[4] = { 10, 20, 30, 40 };
