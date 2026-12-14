/* MCC parser corpus: valid/enums/basic.c
 *
 * Purpose: exercise basic enum definitions, define-and-declare
 *   objects of enum type, and a typedef alias of an enum.
 * Features: enumerator lists, enum object declaration in the
 *   same decl, typedef of enum plus typedef-name use.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
enum EB_day { EB_MON, EB_TUE, EB_WED, EB_THU, EB_FRI };
enum EB_mode { EB_OFF, EB_ON } eb_switch = 1;
typedef enum EB_color { EB_RED, EB_GREEN, EB_BLUE } eb_color_t;
eb_color_t eb_fav = 0;
enum EB_single { EB_ONLY } eb_one;
