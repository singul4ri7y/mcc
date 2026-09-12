/* MCC parser corpus: valid/declarations/storage_qualifiers.c
 *
 * Purpose: exercise storage-class specifiers and type qualifiers
 *   on file-scope and block-scope declarations.
 * Features: static, extern, typedef, const, volatile, auto,
 *   register, const-qualified pointer, typedef-name use.
 * Standard: ISO C99 (valid).
 * Provenance: original file authored for MCC; public suites
 *   (c-testsuite, GCC torture, CSmith) used only as conceptual
 *   guidance, no third-party code copied.
 */
static int sq_hidden;
extern int sq_shared;
const int sq_limit = 100;
volatile int sq_sensor;
typedef int sq_int_t;
sq_int_t sq_alias_obj;
static const long sq_table = 40;
const int *sq_ro_ptr;
int sq_use_it(int p) {
    auto int loc = p;
    register int fast = loc + 1;
    static int calls = 0;
    calls = calls + 1;
    return fast + calls;
}
