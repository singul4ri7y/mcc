/* MCC parser corpus: valid/structs_unions/typedef_struct.c
 *
 * Purpose: exercise typedef combined with struct definitions
 *   and ordinary typedef aliases, then use the aliases.
 * Features: typedef of named struct, typedef-name object
 *   declarations with initializers, typedef of arithmetic
 *   type, typedef of array type with brace init.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
typedef struct TS_pt { int x; int y; } ts_point_t;
ts_point_t ts_origin = { 0, 0 };
typedef struct TS_node { int value; int next; } ts_node_t;
ts_node_t ts_head = { 1, 0 };
typedef unsigned long ts_size_t;
ts_size_t ts_count = 16;
typedef int ts_vec_t[4];
ts_vec_t ts_axes = { 1, 2, 3, 4 };
