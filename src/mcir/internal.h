/* MCIR internal header file to share context specific internal functions. These
   function mutates the context. */

#ifndef MCC_MCIR_INTERNAL_H
#define MCC_MCIR_INTERNAL_H

#include "mcir.h"


/* Intern C string. */
const char *mcir_ctx_intern_cstr(mcir_ctx_t *restrict ctx, const char *str);

/* Reset MCIR context structure. */
void mcir_ctx_reset(mcir_ctx_t *restrict ctx);

/* Migrate buffers to from context to MCIR container. */
void mcir_ctx_migrate(mcir_ctx_t *restrict ctx, mcir_t *restrict mcir);

/* Push a scope. */
static inline void mcir_ctx_scope_push(mcir_ctx_t *restrict ctx) {
    ctx->depth++;
}

/* Pop out a scope and flush out all the symbols within. */
void mcir_ctx_scope_pop(mcir_ctx_t *restrict ctx);

/* Search for a symbol in the symbol lookup table. */
mcir_sym_id_t mcir_ctx_lookup_symbol(
    mcir_ctx_t *restrict ctx,
    mcir_symbol_ns_t namespace,
    const char *name
);

/* Register a symbol. */
void mcir_ctx_register_symbol(
    mcir_ctx_t *restrict ctx,
    mcir_symbol_ns_t namespace,
    const char *name,
    mcir_decl_id_t id
);

/* Get the interned type id of the given type. Also pushes the type to the
   buffer. */
mcir_type_id_t mcir_ctx_intern_type(
    mcir_ctx_t *restrict ctx,
    const mcir_type_t *restrict type
);

/* Create unqualified basic types. */
mcir_type_id_t mcir_ctx_basic_type(
    mcir_ctx_t *restrict ctx,
    mcir_type_kind_t kind
);

#endif  /* MCC_MCIR_INTERNAL_H */
