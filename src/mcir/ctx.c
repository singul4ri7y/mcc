// create buffers because arena migrated
// reset maps

#include "internal.h"
#include "mcc.h"
#include "mcir.h"
#include "utils/buffer.h"
#include "utils/map.h"


/* HELPER FUNCTIONS. */

static inline mcir_id_t buff_push_with_id(
    buffer_t *restrict buff,
    const void *restrict value
) {
    mcir_id_t id = noid;
    if(!STATUS_ISOK(buffer_add(buff, value))) goto end;

    id = (mcir_id_t) buff->count - 1;

end:
    return id;
}

/* Inspired by boost::hash_combine(). */
static inline map_hash_t mix(map_hash_t h, map_hash_t v) {
    return h ^ (v + 0x3FF9E3779B97F4A8ULL + (h << 6) + (h >> 2));
}

/* Initial hasher for type interning hashmap. */
static map_key_t type_init_hash_fn(const void *restrict data, size_t size) {
    (void) size;
    const mcir_type_t *const type = (const mcir_type_t *const) data;

    /* Fun fact: The constant 0xCBF29CE484222325 is derived from hashing the
       ASCII string "chongo <Landon Curt Noll> /\../\" using the 64-bit FNV-0
       algorithm (hash starting at 0) with the 32-bit FNV prime (0x01000193).
       Landon Curt Noll was (not sure whether he still actively maintains) the
       maintainer and co-creator of Fowler–Noll–Vo hashing algorithm. */
    map_hash_t h = 0xCBF29CE484222325ULL;
    h = mix(h, (map_hash_t) type->kind);
    h = mix(h, (map_hash_t) type->quals);
    h = mix(h, (map_hash_t) type->base);
    // TODO: complete this function, account for function types and other stuff.
    return (map_key_t) h;
}

/* Type interning hashmap equality function. */
static bool type_eq_fn(
    const void *restrict key, const void *restrict matched_key,
    size_t size
) {
    // TODO: make it sophisticated, when we involve fn parameters.
    return !memcmp(key, matched_key, size * sizeof(char));
}


/* MCIR INTERNAL FUNCTIONS. */

/* Intern C string. */
const char *mcir_ctx_intern_cstr(mcir_ctx_t *restrict ctx, const char *str) {
    const char *res = NULL;
    const char *value = MAP_GET(&ctx->string_intern, str);
    if(value) { res = value; goto end; }

    /* Otherwise, intern the string and return. */
    res = arena_strdup(ctx->arena, str);
    if(!STATUS_ISOK(MAP_SET(&ctx->string_intern, str, res)))
        res = NULL;

end:
    return res;
}

/* Reset MCIR context structure. */
void mcir_ctx_reset(mcir_ctx_t *restrict ctx) {
    if(ctx == NULL) goto end;

    /* Reset maps. */
    map_reset(&ctx->string_intern);
    map_reset(&ctx->type_intern);

    /* Reset symbol table. */
    for(uint32_t i = 0; i < NAMESPACE_COUNT_; i++) {
        map_reset(&ctx->symtab.lookup[i]);
        buffer_reset(&ctx->symtab.symbols[i]);
    }

    /* Create buffers, as they are migrated to arena and retrieved in 'mcir_t'
       structure. */
    status_t stat = BUFFER_CREATE(&ctx->types, mcir_type_t);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to create buffer to store MCIR types");

    stat = BUFFER_CREATE(&ctx->decls, mcir_decl_t);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to create buffer to store MCIR declarations");

    /* Basic types. */
    ctx->bt.int_ = mcir_ctx_basic_type(ctx, MCIR_TYPE_INT);
    ctx->bt.err = mcir_ctx_basic_type(ctx, MCIR_TYPE_ERR);

end:
    return;
}

/* Migrate buffers to from context to MCIR container. */
void mcir_ctx_migrate(mcir_ctx_t *restrict ctx, mcir_t *restrict mcir) {
    if(ctx == NULL || mcir == NULL) goto end;

    memset(mcir, 0x00, sizeof(*mcir));

    status_t stat = buffer_arena_migrate(&ctx->types, ctx->arena);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to migrate MCIR type buffer to arena");
    mcir->types = buffer_retrieve(&ctx->types, NULL);

    stat = buffer_arena_migrate(&ctx->decls, ctx->arena);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to migrate MCIR declaration buffer to arena");
    mcir->decls = buffer_retrieve(&ctx->decls, NULL);

    // TODO: add more buffers.

end:
    return;
}

/* Pop out a scope and flush out all the symbols within. */
void mcir_ctx_scope_pop(mcir_ctx_t *restrict ctx) {
    for(uint32_t ns = 0; ns < NAMESPACE_COUNT_; ns++) {
        /* Scope stacks, start flushing from the right. */
        const mcir_syminfo_t *info = NULL;
        while((info = BUFFER_BACK(&ctx->symtab.symbols[ns], mcir_syminfo_t))) {
            /* We have flushed out all the symbols in the scope, bail. */
            if(info->depth < ctx->depth) break;

            /* Risky from memory safety perspective, but it's fine in this case.
               BUFFER_POP() just updates the buffer count. */
            (void) BUFFER_POP(&ctx->symtab.symbols[ns], void);

            /* No previous symbol. Remove from map. */
            if(info->prev == noid) {
                if(!MAP_FUCKOFF(&ctx->symtab.lookup[ns], info->name))
                    fatal_error("failed to scope pop: could not remove symbol");

                continue;
            }

            /* Update symbol to it's shadow. */
            status_t stat = MAP_SET(&ctx->symtab.lookup[ns], info->name,
                &info->prev);
            if(!STATUS_ISOK(stat)) {
                fatal_error("failed to scope pop: could not flush out symbol");
            }
        }
    }

    ctx->depth--;
}

/* Search for a symbol in the symbol lookup table. */
mcir_sym_id_t mcir_ctx_lookup_symbol(
    mcir_ctx_t *restrict ctx,
    mcir_symbol_ns_t namespace,
    const char *name
) {
    mcir_sym_id_t id = noid;
    const mcir_sym_id_t *grep = MCIR_SYMGET(ctx, namespace, name);
    if(grep == NULL) goto end;

    id = *grep;

end:
    return id;
}

/* Register a symbol. */
void mcir_ctx_register_symbol(
    mcir_ctx_t *restrict ctx,
    mcir_symbol_ns_t namespace,
    const char *name,
    mcir_decl_id_t id
) {
    mcir_syminfo_t info = { 0 };
    info.depth = ctx->depth;
    info.name = name;
    info.prev = mcir_ctx_lookup_symbol(ctx, namespace, name);
    info.id = id;

    mcir_sym_id_t new_iid = buff_push_with_id(&ctx->symtab.symbols[namespace],
        &info);
    if(new_iid == noid)
        fatal_error("failed to push symbol info to the info buffer");

    /* Update lookup table. */
    if(!STATUS_ISOK(MAP_SET(&ctx->symtab.lookup[namespace], name, &new_iid)))
        fatal_error("failed to update symbol lookup table");
}

/* Get the interned type id of the given type. Also pushes the type to the
   buffer. */
mcir_type_id_t mcir_ctx_intern_type(
    mcir_ctx_t *restrict ctx,
    const mcir_type_t *restrict type
) {
    mcir_type_id_t res = noid;
    mcir_type_id_t *grep = map_get(&ctx->type_intern, type, sizeof(*type));
    if(grep != NULL) {
        res = *grep;
        goto end;
    }

    res = buff_push_with_id(&ctx->types, type);
    if(res == noid)
        fatal_error("failed to push a type to the buffer");

    status_t stat = map_set(&ctx->type_intern, type, sizeof(*type), &res);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to intern type");

end:
    return res;
}

/* Create unqualified basic types. */
mcir_type_id_t mcir_ctx_basic_type(
    mcir_ctx_t *restrict ctx,
    mcir_type_kind_t kind
) {
    mcir_type_t type = { 0 };
    type.kind = kind;
    type.quals = MCIR_QUAL_NONE;
    type.base = noid;

    return mcir_ctx_intern_type(ctx, &type);
}


/* mcir.h HEADER FUNCTIONS. */

/* Initialize MCIR context structure. */
status_t mcir_ctx_create(
    mcir_ctx_t *restrict ctx,
    arena_t *restrict mcir_arena,
    buffer_t *restrict report,
    std_t current_std
) {
    status_t res = STATUS_OK;
    if(ctx == NULL || mcir_arena == NULL || report == NULL) {
        res = STATUS_NOARG;
        goto end;
    }

    memset(ctx, 0x00, sizeof(*ctx));

    /* Hash map for string interning. */
    res = MAP_CREATE(&ctx->string_intern, const char *);
    if(!STATUS_ISOK(res))
        fatal_error("failed to create string interning hashmap");

    /* Hash map for type interning. */
    res = map_create(&ctx->type_intern, type_init_hash_fn, type_eq_fn,
        sizeof(mcir_type_t), sizeof(mcir_type_id_t),
        MAP_DEFAULT_CUCKOO_KICK_COUNT, false);
    if(!STATUS_ISOK(res))
        fatal_error("failed to create type interning hashmap");

    /* Initialize symbol table. */
    for(uint32_t i = 0; i < NAMESPACE_COUNT_; i++) {
        res = MAP_CREATE(&ctx->symtab.lookup[i], mcir_sym_id_t);
        if(!STATUS_ISOK(res))
            fatal_error("failed to create symbol lookup table");

        res = BUFFER_CREATE(&ctx->symtab.symbols[i], mcir_syminfo_t);
        if(!STATUS_ISOK(res))
            fatal_error("failed to create symbol info buffer");
    }

    ctx->arena = mcir_arena;
    ctx->report = report;
    ctx->std = current_std;

end:
    return res;
}

/* Release MCIR context structure. */
void mcir_ctx_release(mcir_ctx_t *restrict ctx) {
    if(ctx == NULL) goto end;

    map_release(&ctx->string_intern);
    map_release(&ctx->type_intern);

    /* Free symbol table. */
    for(uint32_t i = 0; i < NAMESPACE_COUNT_; i++) {
        map_release(&ctx->symtab.lookup[i]);
        buffer_release(&ctx->symtab.symbols[i]);
    }

end:
    return;
}
