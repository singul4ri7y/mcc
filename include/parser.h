#ifndef MCC_PARSER_H
#define MCC_PARSER_H

#include <stdbool.h>
#include "utils/buffer.h"
#include "lex.h"
#include "ast.h"


typedef struct parser {
    arena_t *arena;
    tk_t *tk_kind;
    token_rest_t *tk_rest;    /* rest of the token info */
    int count;                /* token count */
    int pos;                  /* current token position. */
    buffer_t *report;
    buffer_t *spans;          /* buffer to hold spans */
    diag_t *lex_report;
    buffer_t scopes;
    unsigned int panic_mode : 1;
    unsigned int had_error : 1;
} parser_t;


/* Initialize/create the parser. */
status_t parser_create(
    parser_t *restrict p, arena_t *restrict arena,
    const char *src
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

#endif  // MCC_PARSER_H
