#include "diag.h"
#include "mcir.h"
#include "ast.h"
#include "status.h"
#include "internal.h"
#include "std.h"
#include "utils/buffer.h"


/* Feature require diagnostics wrapper. */
static inline bool require_feature(
    mcir_ctx_t *restrict ctx,
    std_feature_t feature, span_id_t span
) {
    return std_require_feature(ctx->std, feature, span, ctx->report,
        ctx->arena);
}

/* Diagnostic helper/wrapper. */
static inline void lower_diag(
    mcir_ctx_t *restrict ctx,
    diag_kind_t kind, span_id_t span, diag_code_t code,
    const char *s_fmt, const char *l_fmt, ...
) {
    va_list va;  /* no init */
    va_start(va, l_fmt);
    (void) diag_add(ctx->report, ctx->arena, kind, span, code, s_fmt,
        l_fmt, va);
    va_end(va);
}

/* Followup diagnostic wrapper. */
static inline void lower_diag_followup(
    mcir_ctx_t *restrict ctx,
    diag_kind_t kind, span_id_t span,
    const char *s_fmt, const char *l_fmt, ...
) {
    va_list va;  /* no init */
    va_start(va, l_fmt);
    (void) diag_followup(ctx->report, ctx->arena, kind, span, s_fmt, l_fmt, va);
    va_end(va);
}

mcir_type_id_t lower_tag_spec(
    mcir_ctx_t *restrict ctx,
    tag_spec_t *restrict spec
) {
    return 0;
}

/* Lowers declaration specifier. */
static mcir_type_id_t lower_decl_spec(
    mcir_ctx_t *restrict ctx,
    decl_spec_t *restrict spec
) {
    mcir_type_id_t res = noid;

    /* Storage class type is dictated via the bit location. */
    if(spec->storage & (spec->storage - 1)) {
        lower_diag(ctx, DIAG_ERR, spec->span, DIAG_CODE_BAD_SPECIFIERS,
            "multiple storage classes in declaration specifier",
            "should be only one storage class");
    }

    /* Tag spec. */
    if(spec->tag_spec.kind != TAG_KIND_NONE) {
        /* We can't have type specifiers and tag in tandem. */
        if(spec->types != 0 || spec->tdef_name != NULL) {
            lower_diag(ctx, DIAG_ERR, spec->span, DIAG_CODE_BAD_SPECIFIERS,
                "multiple type specifiers in declaration specifier",
                "remove the tag or the type");
        }

        res = lower_tag_spec(ctx, &spec->tag_spec);
    }
    else if(spec->tdef_name != NULL) {
        const char *name = mcir_ctx_intern_cstr(ctx, spec->tdef_name);
        // TODO: write this after implementing the typing system
    }
    else if(spec->types == TYPE_NONE) {
        bool available = require_feature(ctx, STD_FEATURE_IMPLICIT_INT,
            spec->span);
        if(available) {
            lower_diag(ctx, DIAG_WARN, spec->span, DIAG_CODE_NONE,
                "type defaults to 'int'",
                "if this is unwanted behavior, add a type");
        }

        res = ctx->t.int_;
    }

end:
    return res;
}

/* Lowers function definition. */
static void lower_func(mcir_ctx_t *restrict ctx, decl_t *restrict decl) {

}

/* Lowers by creating declaration reference in global or local scope. */
status_t lower_init_declarator(
    mcir_ctx_t *restrict ctx,
    init_declarator_t *restrict init_decls,
    size_t size
) {
    return STATUS_OK;
}

/* Lowers the declaration */
static void lower_decl(mcir_ctx_t *restrict ctx, decl_t *restrict d) {
    /* Ignore empty declarations. */
    if(d->kind == DECL_KIND_EMPTY) goto end;

    /* Function declaration. */
    if(d->kind == DECL_KIND_FUNC) {
        lower_func(ctx, d);
        goto end;
    }

    mcir_type_id_t type = lower_decl_spec(ctx, &d->declspec);
    /* Lower init declarators. */
    for(uint32_t i = 0; i < (uint32_t) d->n; i++)
        lower_init_declarator(ctx, d->as.init_decls, d->n);

end:
    return;
}


/* Lowers the AST to unresolved typed Material C IR. Performs light semantic
   analysis, resets the context and migrates internal buffer to arena. */
status_t mcir_lower_mc_translation_unit(
    mcir_ctx_t *ctx,
    mcir_t *restrict mcir,
    buffer_t *restrict decls  /* AST */
) {
    status_t res = STATUS_OK;

    mcir_ctx_reset(ctx);
    BUFFER_FOREACH(decls, decl_t, d)
        lower_decl(ctx, d);

    /* Migrate and retrieve buffers. */
    mcir_ctx_migrate(ctx, mcir);

    return res;
}
