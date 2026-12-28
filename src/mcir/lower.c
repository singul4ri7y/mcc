#include "diag.h"
#include "mcir.h"
#include "ast.h"
#include "status.h"
#include "internal.h"
#include "std.h"
#include "utils/buffer.h"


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

/* Feature require diagnostics wrapper. */
static inline bool require_feature(
    mcir_ctx_t *restrict ctx,
    std_feature_t feature, span_id_t span
) {
    return std_require_feature(ctx->std, feature, span, ctx->report,
        ctx->arena);
}

/* Create a basic MCIR unqualified type and perform semantic analysis. */
#define SIGNS     (TYPE_SIGNED | TYPE_UNSIGNED)
#define LONGS     (TYPE_LONG | TYPE_LONGLONG)
#define SIZES     (LONGS | TYPE_SHORT)
#define CPLX      (TYPE_COMPLEX | TYPE_IMAGINARY)
#define FLT       (TYPE_FLOAT | TYPE_DOUBLE)
#define NARITH    (TYPE_VOID | TYPE_BOOL)
#define DATA      (NARITH | FLT | TYPE_INT | TYPE_CHAR)
static mcir_type_id_t lower_basic_type(
    mcir_ctx_t *restrict ctx,
    type_t types,
    span_id_t span
) {
    /* All available types flags/tokens and associated name string. */
    static const struct {
        type_t type;
        const char *name;
    } av_types[] = {  /* available types */
        { TYPE_SIGNED, "signed" }, { TYPE_UNSIGNED, "unsigned" },
        { TYPE_SHORT, "short" }, { TYPE_LONG, "long" },
        { TYPE_LONGLONG, "long long" }, {TYPE_COMPLEX, "_Complex" },
        { TYPE_IMAGINARY, "_Imaginary" }, { TYPE_VOID, "void" },
        { TYPE_BOOL, "_Bool" }, { TYPE_CHAR, "char" }, { TYPE_INT, "int" },
        { TYPE_FLOAT, "float" }, { TYPE_DOUBLE, "double" }
    };
    static const int nav_types = (int) sizeof(av_types) /
        sizeof(av_types[0]);

    /* Type rules. */
    static const char *const remove_both_msg = "both '%s' and '%s' in "
        "a single type specifier";
    static const char *const remove_both_label = "remove either '%s' or '%s'";
    /* 'lhs' types cannot be mixed with 'rhs' types. */
    static const struct {
        type_t lhs, rhs;
        const char *const msg, *const label;
    } rules[] = {
        { SIGNS, SIGNS, remove_both_msg, remove_both_label },
        { SIZES, SIZES, remove_both_msg, remove_both_label },
        { CPLX, CPLX, remove_both_msg, remove_both_label },
        { DATA, DATA, "both '%s' and '%s' as type specifier",
            "keep either '%s' or '%s'" },
        { SIGNS, NARITH | FLT, "'%s' cannot be used in tandem with '%s'",
            "remove '%s'" },
        { TYPE_LONGLONG, TYPE_DOUBLE, "'long long double' is not a type",
            "use 'long double'" },
        { TYPE_SHORT, NARITH | TYPE_CHAR | FLT, remove_both_msg,
            remove_both_label },
        { LONGS, NARITH | TYPE_CHAR | TYPE_FLOAT, remove_both_msg,
            remove_both_label },
        { CPLX, SIGNS | TYPE_SHORT | TYPE_LONGLONG | NARITH | TYPE_CHAR |
            TYPE_INT,
            "'%s' requires a floating type, not '%s'",
            "remove '%s' and use a floating type" }
    };
    static const int nrules = (int) sizeof(rules) / sizeof(rules[0]);

    mcir_type_id_t res = noid;

    if(types == TYPE_NONE) {
        lower_diag(ctx, DIAG_ERR, span, DIAG_CODE_BAD_SPECIFIERS,
            "missing type specifier",
            "add a type specifier, e.g. 'int'");
        goto end;
    }

    /* Check whether we have unhandled type specifiers. */
    type_t unknowns = types;
    for(int i = 0; i < nav_types; i++)
        unknowns &= ~av_types[i].type;
    if(unknowns != 0) {
        lower_diag(ctx, DIAG_ERR, span, DIAG_CODE_BAD_SPECIFIERS,
            "unhandled type specifier(s)",
            "this is likely a compiler bug, please report");
        goto end;
    }

    /* Type sanity check. */
    bool sane = true;
    for(int i = 0; i < nrules; i++) {
        type_t lhs = types & rules[i].lhs;
        type_t rhs = types & rules[i].rhs;

        /* In ideal non-erroneous case, either lhs or rhs should be TYPE_NONE
           or 0. If both are set to some type that suggests we got a rule
           hit. */
        const char *lhs_name = NULL;
        const char *rhs_name = NULL;
        for(int j = 0; j < nav_types; j++) {
            if(lhs_name == NULL && (lhs & av_types[j].type)) {
                lhs_name = av_types[j].name;
                /* We might have the same type in rhs, remove that. E.g. if we
                   have signs against signs, both rhs and lhs will have same
                   types. */
                rhs &= ~av_types[j].type;
            }
            else if(rhs_name == NULL && (rhs & av_types[j].type)) {
                rhs_name = av_types[j].name;
                break;
            }
        }

        if(lhs_name != NULL && rhs_name != NULL) {
            lower_diag(ctx, DIAG_ERR, span, DIAG_CODE_BAD_SPECIFIERS,
                rules[i].msg, rules[i].label,
                lhs_name, rhs_name, lhs_name, rhs_name);
            sane = false;  /* we encountered rule break, error */
        }
    }

    /* Type rules sanity check failed. */
    if(!sane) goto end;
    if((types & CPLX) && !(types & FLT)) {
        lower_diag(ctx, DIAG_ERR, span, DIAG_CODE_BAD_SPECIFIERS,
            "complex types should be accompanied by a floating-point type",
            "add 'float', 'double' or 'long double'");
        goto end;
    }

    if(types & TYPE_COMPLEX)
        (void) require_feature(ctx, STD_FEATURE_COMPLEX, span);
    else if(types & TYPE_IMAGINARY)
        (void) require_feature(ctx, STD_FEATURE_IMAGINARY, span);

    if(types & TYPE_BOOL)
        require_feature(ctx, STD_FEATURE_BOOL, span);
    if(types & TYPE_LONGLONG)
        require_feature(ctx, STD_FEATURE_LONG_LONG, span);

    /* Deduce the type. */
    mcir_type_kind_t kind = MCIR_TYPE_ERR;
    if(types & TYPE_VOID) { kind = MCIR_TYPE_VOID; goto deduced; }
    if(types & TYPE_BOOL) { kind = MCIR_TYPE_BOOL; goto deduced; }
    if(types & TYPE_FLOAT) {
        kind = (types & TYPE_COMPLEX) ? MCIR_TYPE_CPLX : MCIR_TYPE_FLOAT;
        goto deduced;
    }
    if(types & TYPE_DOUBLE) {
        if(types & TYPE_COMPLEX) {
            kind = (types & TYPE_LONG) ? MCIR_TYPE_LDCPLX :
                MCIR_TYPE_DCPLX;
        } else kind = (types & TYPE_LONG) ? MCIR_TYPE_LDOUBLE :
            MCIR_TYPE_DOUBLE;

        goto deduced;
    }

    bool u = ((types & TYPE_UNSIGNED) != 0);
    if(types & TYPE_CHAR) {
        kind = u ? MCIR_TYPE_UCHAR : ((types & TYPE_SIGNED) ? MCIR_TYPE_SCHAR :
            MCIR_TYPE_CHAR);
        goto deduced;
    }
    if(types & TYPE_SHORT) {
        kind = u ? MCIR_TYPE_USHORT : MCIR_TYPE_SHORT;
        goto deduced;
    }
    if(types & TYPE_LONG) {
        kind = u ? MCIR_TYPE_ULONG : MCIR_TYPE_LONG;
        goto deduced;
    }
    if(types & TYPE_LONGLONG) {
        kind = u ? MCIR_TYPE_ULLONG : MCIR_TYPE_LLONG;
        goto deduced;
    }

    kind = u ? MCIR_TYPE_UINT : MCIR_TYPE_INT;

deduced:
    res = mcir_ctx_basic_type(ctx, kind);

end:
    return res;
}
#undef SIGNS
#undef LONGS
#undef SIZES
#undef CPLX
#undef FLT
#undef NARITH
#undef DATA

/* Qualify a basic type. */
static mcir_type_id_t qualify_type(
    mcir_ctx_t *restrict ctx,
    mcir_type_id_t tid,
    mcir_type_qual_t quals
) {
    mcir_type_id_t res = noid;
    if(tid == noid) goto end;

    /* If no quals found, just return the basic type. */
    if(quals == MCIR_QUAL_NONE) {
        res = tid;
        goto end;
    }

    mcir_type_t type = *MCIR_TYPE(ctx, tid);
    /* Applying qualifiers to function type has undefined behavior. For MCC,
       we ignore function types. (See C99 specs, 6.7.3p8). */
    if(type.kind == MCIR_TYPE_ERR || type.kind == MCIR_TYPE_FUNC) {
        res = tid;
        goto end;
    }

    /* If the specification of an array type includes any type qualifiers, the
       element type is qualified with exact type qualifiers, not the array
       type (C99 specs, 6.7.3p8). */
    if(type.kind == MCIR_TYPE_ARRAY) {
        type.base = qualify_type(ctx, type.base, quals);
        res = mcir_ctx_intern_type(ctx, &type);
        goto end;
    }

    /* Type already qualified. */
    mcir_type_qual_t q = type.quals | quals;
    if(type.quals == q) {
        res = tid;
        goto end;
    }

    /* Qualify type. */
    // TODO: Handle function parameters.
    type.quals = q;
    res = mcir_ctx_intern_type(ctx, &type);

end:
    return res;
}

static mcir_type_id_t lower_tag_spec(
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
    /* Basic type id. The type will be later qualified. */
    mcir_type_id_t type = noid;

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
                "remove the tag specifier or the type");
        }

        type = lower_tag_spec(ctx, &spec->tag_spec);
    }
    else if(spec->tdef_name != NULL) {
        const char *name = mcir_ctx_intern_cstr(ctx, spec->tdef_name);
        mcir_sym_id_t symid = mcir_ctx_lookup_symbol(ctx, NAMESPACE_ORDINARY,
            name);
        /* Get the respecting typedef declaration and use its type. */
        if(symid == noid) goto tdef_err;
        const mcir_syminfo_t *const info = MCIR_SYMINFO(ctx, NAMESPACE_ORDINARY,
            symid);
        /* If the symbol is not typedef, throw error. */
        mcir_decl_t *const decl = MCIR_DECL(ctx, info->id);
        if(decl->kind != MCIR_DECL_TDEF) goto tdef_err;

        /* The typedef declaration has been used. */
        decl->flags |= MCIR_DF_USED;
        type = decl->type;
        goto end;

tdef_err:
        lower_diag(ctx, DIAG_ERR, spec->span, DIAG_CODE_UNKNOWN_TYPE,
            "unknown type name '%s'",
            "did you mean '%s'?", name, "[todo: fuzzy search]");
        type = ctx->bt.err;
    }
    else if(spec->types == TYPE_NONE) {
        bool available = require_feature(ctx, STD_FEATURE_IMPLICIT_INT,
            spec->span);
        if(available) {
            lower_diag(ctx, DIAG_WARN, spec->span, DIAG_CODE_NONE,
                "type defaults to 'int'",
                "if this is unwanted behavior, add a type");
        }

        type = ctx->bt.int_;
    }
    /* Just basic type. */
    else type = lower_basic_type(ctx, spec->types, spec->span);

    /* Qualify the type. */
    if(spec->type_quals & TYPE_QUAL_RESTRICT)
        (void) require_feature(ctx, STD_FEATURE_RESTRICT, spec->span);

end:
    return qualify_type(ctx, type, spec->type_quals);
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
