/* MCC parser corpus: valid/enums/values.c
 *
 * Purpose: exercise explicit enumerator values, value
 *   expressions, negative values, and the trailing comma form.
 * Features: = constant, value expressions, negative value,
 *   trailing comma before }, each tag fresh per TU.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
enum EV_code { EV_OK = 0, EV_ERR = 1, EV_EOF = -1 };
enum EV_mask { EV_R = 1, EV_W = 2, EV_X = 4, EV_ALL = 7 };
enum EV_calc { EV_BASE = 10, EV_DBL = 10 + 10, EV_NEG = 0 - 3 };
enum EV_trail { EV_A, EV_B, EV_C, };
int ev_status = 1;
