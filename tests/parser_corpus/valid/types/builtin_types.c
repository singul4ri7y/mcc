/* MCC parser corpus: valid/types/builtin_types.c
 *
 * Purpose: declare one object of each C99 builtin type
 *   specifier combination supported by the grammar.
 * Features: void pointer, char/short/int/long variants,
 *   long long, float, double, long double, signed/unsigned,
 *   _Bool, _Complex, _Imaginary.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
void *bt_blob;
char bt_ch;
short bt_s;
int bt_i;
long bt_l;
long long bt_ll;
float bt_f;
double bt_d;
signed char bt_sc;
unsigned char bt_uc;
signed int bt_si;
unsigned int bt_ui;
unsigned long bt_ul;
unsigned long long bt_ull;
_Bool bt_flag;
_Complex bt_cx;
_Imaginary bt_im;
long double bt_ld;
