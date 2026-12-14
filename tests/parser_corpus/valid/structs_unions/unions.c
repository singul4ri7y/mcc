/* MCC parser corpus: valid/structs_unions/unions.c
 *
 * Purpose: exercise union definitions mirroring the struct
 *   corpus: plain, initialized, nested struct member, named
 *   bitfields, and a typedef alias. Every tag is fresh and
 *   appears in one declaration only.
 * Features: union definition, define-and-declare, positional
 *   init, nested struct member, named bitfields, typedef of
 *   union plus use of the typedef name.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
union UN_num { int i; float f; char c[4]; } un_data = { 1 };
union UN_stamp { long ticks; unsigned int bits; } un_mark = { 5 };
union UN_mix { struct UN_parts { int lo; int hi; } halves; long whole; } un_view;
union UN_flag { unsigned int on : 1; unsigned int level : 3; } un_ctl;
typedef union UN_alias { int i; double d; } un_alias_t;
un_alias_t un_copy;
