#ifndef MCC_MCIR_H
#define MCC_MCIR_H

#include <stdio.h>
#include <stdint.h>
#include "utils/arena.h"
#include "utils/buffer.h"
#include "utils/map.h"
#include "mcc.h"
#include "status.h"
#include "std.h"


/* Accessor helper macros. */
#define MCIR_TYPE(ctx, id)    BUFFER_GET(&(ctx)->types, mcir_type_t, (id))
#define MCIR_DECL(ctx, id)    BUFFER_GET(&(ctx)->decls, mcir_decl_t, (id))
/* Symbol accessors. */
#define MCIR_SYMGET(ctx, ns, name)    MAP_GET(&(ctx)->symtab.lookup[(ns)], name)
#define MCIR_SYMINFO(ctx, ns, id)     BUFFER_GET(&(ctx)->symtab.symbols[(ns)], \
    mcir_syminfo_t, (id))


/* 32-bit unsigned IDs for indexing into IR context buffers, such as. types,
   functions, scopes, declarations etc. Every construct in IR is a "construct"
   stored in a buffer with an ID. */
typedef mcc_id_t mcir_id_t;
typedef mcir_id_t mcir_type_id_t;
typedef mcir_id_t mcir_decl_id_t;
typedef mcir_id_t mcir_sym_id_t;  /* symbol id */

/* C uses 4 name resolution namespaces. Labels and members are kept per function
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
    mcir_decl_id_t id;    /* ID of the declaration of the symbol */
} mcir_syminfo_t;

/* Symbol table per scope. Hashmap stores the symbol id, which is an index to
   the symbol info buffer. During shadowing, the symbol id is changed. */
typedef struct mcir_symtab {
    /* Lookup table for symbols. Returns symbol id. */
    map_t lookup[NAMESPACE_COUNT_];
    buffer_t symbols[NAMESPACE_COUNT_];  /* mcir_syminfo_t */
} mcir_symtab_t;

/* Type kind of MCIR types. It is the basic C types but including kinds for
   the struct/union and enum. */
typedef enum mcir_type_kind {
    MCIR_TYPE_ERR = 0,

    MCIR_TYPE_VOID,
    MCIR_TYPE_BOOL,

    /* According to C standard, C char is a different entity. It's not specified
       that whether char is singed by default. */
    MCIR_TYPE_CHAR,
    MCIR_TYPE_UCHAR,
    MCIR_TYPE_SCHAR,

    /* Integer types. */
    MCIR_TYPE_SHORT,
    MCIR_TYPE_USHORT,
    MCIR_TYPE_INT,
    MCIR_TYPE_UINT,
    MCIR_TYPE_LONG,
    MCIR_TYPE_ULONG,
    MCIR_TYPE_LLONG,
    MCIR_TYPE_ULLONG,

    /* Floating point types. */
    MCIR_TYPE_FLOAT,
    MCIR_TYPE_DOUBLE,
    MCIR_TYPE_LDOUBLE,

    /* Complex types. */
    MCIR_TYPE_CPLX,  /* float _Complex */
    MCIR_TYPE_DCPLX,
    MCIR_TYPE_LDCPLX,

    /* Misc. */
    MCIR_TYPE_PTR,
    MCIR_TYPE_ARRAY,
    MCIR_TYPE_FUNC,
    MCIR_TYPE_STRUCT,
    MCIR_TYPE_UNION,
    MCIR_TYPE_ENUM,

    MCIR_TYPE_COUNT_
} mcir_type_kind_t;

/* Analogous to qual_t in AST. */
typedef enum mcir_type_qual {
    MCIR_QUAL_NONE     = 0,
    MCIR_QUAL_CONST    = 1u << 0,
    MCIR_QUAL_RESTRICT = 1u << 1,
    MCIR_QUAL_VOLATILE = 1u << 2
} mcir_type_qual_t;

/* Type for expressions, declarations, tags etc. */
typedef struct mcir_type {
    unsigned int kind : 16;    /* mcir_type_kind_t */
    unsigned int quals : 16;   /* mcir_qual_t */
    mcir_type_id_t base;       /* pointee or array element type */
    union {
        struct {
            uint64_t aux;      /* array length when complete. */
        } array;

        struct {
            mcir_id_t aux;     /* function: param start id, tag: tag id */
            uint32_t nparams;  /* parameter of function type */
        } func_or_tag;
    } as;
} mcir_type_t;

/* Declaration kind, object (variables), functions, typedefs etc. */
typedef enum mcir_decl_kind {
    MCIR_DECL_NONE = 0,
    MCIR_DECL_OBJ,       /* variables */
    MCIR_DECL_FUNC,      /* functions */
    MCIR_DECL_TDEF,      /* typedefs */
    MCIR_DECL_ENUM       /* integer enum constant */
} mcir_decl_kind_t;

/* Declaration storage class. */
typedef enum mcir_decl_storage {
    MCIR_SC_NONE = 0,
    MCIR_SC_REGI,      /* register */
    MCIR_SC_STATIC,    /* static */
    MCIR_SC_EXTERN,    /* external */
    MCIR_SC_AUTO       /* pretty much suseless until C23 and MC27 */
} mcir_decl_storage_t;

/* Declaration flags. */
typedef enum mcir_decl_flags {
    MCIR_DF_NONE = 0,
    MCIR_DF_USED = 1 << 0  /* declared object or type has been used */
} mcir_decl_flags_t;

/* Represents a declaration. */
typedef struct mcir_decl {
    uint32_t kind : 8;
    uint32_t storage : 8;
    uint32_t flags : 16;
    mcir_type_id_t type;
} mcir_decl_t;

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
    buffer_t decls;        /* mcir_decl_t */

    /* Frequently used builtin types. Initialized during context creation. */
    struct {
        mcir_type_id_t int_;
        mcir_type_id_t err;
    } bt;

    uint32_t depth;    /* current scope depth */
    std_t std;
} mcir_ctx_t;

/* The whole Material C Intermediate Representation container. Consider this as
   viewing/dereferencing or frontend of the context structure, which stores
   the original built MCIR and its intermediaries. */
typedef struct mcir {
    mcir_type_t *types;
    mcir_decl_t *decls;
} mcir_t;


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
