/* MCC parser corpus: valid/structs_unions/structs.c
 *
 * Purpose: exercise struct definitions: plain, initialized,
 *   nested, named bitfields, array/pointer/multi-declarator
 *   members. Every tag is fresh and appears in one declaration
 *   only (known parser limitation on tag reuse).
 * Features: struct definition, define-and-declare, nested
 *   struct member, named bitfields, array member, pointer
 *   member, multi-declarator member, char literal init.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
struct ST_pt { int x; int y; int z; } st_point = { 1, 2, 3 };
struct ST_rec { long id; char tag; int score; } st_item = { 7, 'a', 100 };
struct ST_outer { struct ST_inner { int a; int b; } pair; int total; } st_tree = { { 1, 2 }, 3 };
struct ST_flags { unsigned int ready : 1; unsigned int mode : 3; unsigned int code : 4; } st_reg;
struct ST_buf { int len; char data[8]; int *cursor; } st_io;
struct ST_multi { int p, q; } st_pair = { 4, 5 };
