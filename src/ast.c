#include <stdio.h>
#include "ast.h"


static void render_indent(int depth) {
    while(depth--)
        printf("  ");
}

static void render_decl(decl_t *restrict d, int depth) {
    render_indent(depth);
    switch(d->kind) {
    case DECL_KIND_FUNC:
        printf("!FuncDecl\n");
        break;

    case DECL_KIND_OBJ:
        printf("!VarDecl\n");
        break;

    default:
        printf("!<%sdeclaration>", depth == 0 ? "external " : "");
    }
}


/* Prints an entire translation unit AST. */
void ast_dump_mc_translation_unit(buffer_t *restrict decls) {
    BUFFER_FOREACH(decls, decl_t, d) {
        render_decl(d, 0);
    }
}
