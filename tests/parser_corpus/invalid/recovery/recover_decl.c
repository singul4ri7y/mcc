/* MCC parser corpus: invalid/recovery/recover_decl.c
 *
 * Purpose: recovery test: a bad initializer reports an error
 *   but the parser synchronizes so later declarations (y, z)
 *   are still collected.
 * Features: panic-mode recovery at declaration boundary.
 * Standard: ISO C99 (invalid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
int rc_x = ;
int rc_y;
int rc_z;
