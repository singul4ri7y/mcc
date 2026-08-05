#include "ast.h"


static void dump_decl(decl_t *restrict d) {

}


/* Prints an entire translation unit AST. */
void ast_dump_mc_translation_unit(buffer_t *restrict decls) {
    BUFFER_FOREACH(decls, decl_t, d) {
        dump_decl(d);
    }
}
