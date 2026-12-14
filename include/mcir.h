#ifndef MCC_MCIR_H
#define MCC_MCIR_H

#include <stdio.h>
#include <stdint.h>
#include "utils/arena.h"
#include "utils/buffer.h"
#include "utils/map.h"
#include "mcc.h"
#include "status.h"
#include "diag.h"
#include "std.h"


/* 32-bit unsigned IDs for indexing into IR context buffers, such as. types,
   functions, scopes, declarations etc. Every construct in IR is a "construct"
   stored in a buffer with an ID. */
typedef mcc_id_t mcir_id_t;
typedef mcir_id_t mcir_type_id_t;
typedef mcir_id_t mcir_sym_id_t;  /* symbol id */

/* Fundamental struct storing types of expressions, declarations, tags etc. AST
   enums for types are reused. */
typedef struct mcir_type {
    unsigned int quals : 16;
    unsigned int type : 16;
} mcir_type_t;

/* The whole Material C Intermediate Representation container. Consider this as
   viewing/dereferencing or indexing into the context structure, which stores
   the original built MCIR and it's intermediaries. */
typedef struct mcir {
    mcir_type_t *types;
} mcir_t;

/* C uses name resolution namespaces. Labels and members are kept per function
   and tag respectively. */
typedef enum mcir_symbol_ns {
    NAMESPACE_ORDINARY = 0,  /* for ordinary variables, function names etc. */
    NAMESPACE_TAG,           /* for tag name resolution */

    NAMESPACE_COUNT_
} mcir_symbol_ns_t;

/* Stores symbol information, alongside previous shadowed symbol. A symbol is
   shadowed when there is a similar symbol in the symbol map/table, e.g. when
   you declare variables of the same name in two different scope. */
typedef struct mcir_syminfo {
    const char *name;     /* symbol name, needed during scope pop */
    mcir_sym_id_t prev;   /* previous shadowed symbol id */
    uint32_t depth;       /* scope depth of the symbol */
    mcir_id_t id;
} mcir_syminfo_t;

/* Symbol table per scope. Hashmap stores the symbol id, which is an index to
   the symbol info buffer. During shadowing, the symbol id is changed. */
typedef struct mcir_symtab {
    /* Lookup table for symbols. Returns symbol id. */
    map_t lookup[NAMESPACE_COUNT_];
    buffer_t symbols[NAMESPACE_COUNT_];  /* mcir_syminfo_t */
} mcir_symtab_t;

/* Context with intermediate buffers, maps etc. during IR lowering and light
   semantic analysis. */
typedef struct mcir_ctx {
    /* Map for string interning. C string in, interned C string out. */
    map_t string_intern;
    map_t type_intern;     /* mcir_type_t -> mcir_type_id_t (interned) */
    mcir_symtab_t symtab;

    arena_t *arena;        /* store MCIR and diagnostics */
    buffer_t *report;      /* report buffer */

    /* IR buffers. */
    buffer_t types;        /* mcir_type_t */

    /* Frequently used builtin types. Initialized during creation of context. */
    struct {
        mcir_type_id_t int_;
    } t;

    uint32_t depth;    /* current scope depth */
    std_t std;
} mcir_ctx_t;


/* Initialize MCIR context structure. */
status_t mcir_ctx_create(
    mcir_ctx_t *restrict mctx,
    arena_t *restrict mcir_arena,
    buffer_t *restrict report,
    std_t current_std
);

/* Lowers the AST to unresolved typed Material C IR. Performs light semantic
   analysis, resets the context and migrates internal buffer to arena. */
status_t mcir_lower_mc_translation_unit(
    mcir_ctx_t *ctx,
    mcir_t *restrict mcir,
    buffer_t *restrict decls  /* AST */
);

/* Release MCIR context structure. */
void mcir_ctx_release(mcir_ctx_t *restrict ctx);

/* Print/dump MCIR in given file stream. */
void mcir_dump(mcir_t *restrict ir, FILE *restrict stream);

#endif  /* MCC_MCIR_H */
