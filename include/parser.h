#ifndef MCC_PARSER_H
#define MCC_PARSER_H

#include <stdbool.h>
#include "mcc.h"
#include "utils/buffer.h"
#include "utils/map.h"
#include "lex.h"

/* Attaches with typedef name mapping to store scope information. */
typedef struct tdef_binding {
    const char *name;
    int scope_count;
    struct tdef_binding *prev;
} tdef_binding_t;

typedef struct scopes {
    int count;
    map_t tdefs;
    buffer_t tdef_bindings;  /* stack of binding pointers */
} scopes_t;

typedef struct parser {
    arena_t *ast_arena;
    arena_t *misc_arena;      /* arena to store diags and misc stuff */
    tk_t *tk_kind;
    token_rest_t *tk_rest;    /* rest of the token info */
    int count;                /* token count */
    int pos;                  /* current token position. */
    buffer_t *report;
    buffer_t *spans;          /* buffer to hold spans */
    scopes_t scopes;
    unsigned int panic_mode : 1;
    unsigned int had_error : 1;
    unsigned int std : 4;
} parser_t;


/* Initialize/create the parser. */
status_t parser_create(
    parser_t *restrict p,
    compile_ctx_t *restrict cctx,
    arena_t *restrict ast_arena,
    arena_t *restrict misc_arena
);

/* (Re)loads the parser with source tokens, error report buff and new scope
   buffer. */
status_t parser_reload(
    parser_t *restrict p,
    buffer_t *restrict report, buffer_t *restrict spans,
    const char *source
);

/* Parse a Material C translation unit. Buffer is created and migrated. */
status_t parse_mc_translation_unit(
    parser_t *restrict p,
    buffer_t *restrict report,
    buffer_t *restrict decls, buffer_t *restrict spans,
    const char *source
);

/* Returns true if everything is alright with the parser. */
bool parser_everything_aight(parser_t *restrict p);

/* Destroy parser. */
void parser_release(parser_t *restrict p);

#endif  /* MCC_PARSER_H */
