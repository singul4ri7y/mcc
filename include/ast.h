#ifndef MCC_AST_H
#define MCC_AST_H

#include "utils/buffer.h"
#include <stdint.h>

/* The target is to keep the structures as closely tied as possible. Hence,
   the use of pointer to a structure is very scarce in most of the structures
   to improve cache locality. We have to allocate n amount memory for these
   structures anyway, so it is better to keep them close instead of linked.
   Links/pointers were used in cases where we have either a list or incomplete
   types. */
/* The only exception is the expression structure `expr_t` to reduce
   suffering during pratt parsing. */

/* Forward declaration. */
typedef struct parameter parameter_t;
typedef struct direct_declarator direct_declarator_t;
typedef struct init_item init_item_t;
typedef struct stmt stmt_t;
typedef struct block_item block_item_t;
typedef struct expr expr_t;


/* ---- NODE & DECLARATIONS ---- */

/* AST node kind. */
typedef enum node_kind {
    NODE_KIND_NONE,  /* invalid */
    NODE_KIND_EXPR,  /* expressions */
    NODE_KIND_STMT,  /* statements */
    NODE_KIND_DECL   /* declarations */
} node_kind_t;

typedef enum initializer_kind {
    INIT_KIND_NONE,
    INIT_KIND_LIST,
    INIT_KIND_EXPR
} initializer_kind_t;

typedef enum designator_kind {
    DESIG_KIND_NONE,   /* No designator */
    DESIG_KIND_INDEX,
    DESIG_KIND_FIELD   /* Struct field, e.g. { .some_field = "ckfu" } */
} designator_kind_t;

/* Represents { .x = 10 } or { [0] = 69 } */
typedef struct designator {
    designator_kind_t kind;
    int span;
    struct designator *next;  /* Reveresed linked list */
    union {
        const char *field;
        expr_t *index;
    } as;
} designator_t;

typedef struct designation {
    int span;
    designator_t *designator;
} designation_t;

typedef struct initializer {
    unsigned int span : 30;
    unsigned int kind : 2;
    unsigned int nitems;  /* should have been inside union, using waste space */

    union {
        expr_t *expr;
        init_item_t *items;
    } as;
} initializer_t;

struct init_item {
    int span;
    initializer_t init;
    designation_t *designation;
};

/* Storage class type. */
typedef enum storage_class {
    STORAGE_CLASS_NONE     = 0,
    STORAGE_CLASS_TYPEDEF  = 1 << 0,
    STORAGE_CLASS_STATIC   = 1 << 1,
    STORAGE_CLASS_EXTERN   = 1 << 2,
    STORAGE_CLASS_AUTO     = 1 << 3,
    STORAGE_CLASS_REGISTER = 1 << 4
} storage_class_t;

/* Type qualifiers. */
typedef enum type_quals {
    TYPE_QUAL_NONE     = 0,
    TYPE_QUAL_CONST    = 1 << 0,
    TYPE_QUAL_RESTRICT = 1 << 1,
    TYPE_QUAL_VOLATILE = 1 << 2
} type_quals_t;

/* Function specifier. */
typedef enum func_spec {
    FUNC_SPEC_NONE   = 0,
    FUNC_SPEC_INLINE = 1 << 0
} func_spec_t;

/* Flags to determine types used. */
typedef enum types {
    TYPE_NONE      = 0,    /* if no types are present in the decl. */
    TYPE_VOID      = 1 << 0,
    TYPE_CHAR      = 1 << 1,
    TYPE_SHORT     = 1 << 2,
    TYPE_INT       = 1 << 3,
    TYPE_LONG      = 1 << 4,
    TYPE_LONGLONG  = 1 << 5,
    TYPE_FLOAT     = 1 << 6,
    TYPE_DOUBLE    = 1 << 7,
    TYPE_SIGNED    = 1 << 8,
    TYPE_UNSIGNED  = 1 << 9,
    TYPE_BOOL      = 1 << 10,
    TYPE_COMPLEX   = 1 << 11,
    TYPE_IMAGINARY = 1 << 12
} types_t;

enum tag_kind {
    TAG_KIND_NONE = 0,
    TAG_KIND_STRUCT,
    TAG_KIND_UNION,
    TAG_KIND_ENUM
};

typedef struct tag_spec {
    int span;
    unsigned int kind : 4;
    unsigned int has_name : 1;
    unsigned int complete : 1;  /* true means not 'struct Foo bar;' */
    unsigned int nitems : 26;
    const char *name;
    void *items;
} tag_spec_t;

/* Declaration specifier. */
typedef struct decl_spec {
    int span;
    unsigned int storage : 5;
    unsigned int type_quals : 3;
    unsigned int func_spec : 2;
    unsigned int types : 13;
    tag_spec_t tag_spec;
    const char *tdef_name;  /* type name if the decl is a typedef. */
} decl_spec_t;

/* Represents a pointer or a series of pointers as linked list. */
typedef struct pointer {
    struct pointer *next;
    int span;
    type_quals_t quals;
} pointer_t;

/* Direct declarator types, including types that might be used in parameters. */
typedef enum direct_declarator_kind {
    DD_KIND_NONE = 0,
    DD_KIND_EMPTY,  /* for direct abstract declarator. */
    DD_KIND_IDENT,
    DD_KIND_PAREN,
    DD_KIND_ARRAY,
    DD_KIND_FUNC
} direct_declarator_kind_t;

typedef struct declarator {
    int span;
    pointer_t *ptr;
    direct_declarator_t *dd;
} declarator_t;

/* Direct declarator (declarator part excluding the pointer). */
struct direct_declarator {
    /* For chaining direct declarators, e.g. int a[10][20] has multiple dd. */
    direct_declarator_t *base;
    direct_declarator_kind_t kind;
    int span;

    union {
        const char *ident;
        declarator_t *paren;

        struct {
            type_quals_t quals;
            unsigned int has_static : 1;
            unsigned int has_vla : 1;  /* denoted using an asterisk '*' */
            expr_t *size;
        } array;

        struct {
            void *params;
            uint64_t nparams : 62;
            uint64_t is_kr : 1;  /* is K&R style declaration */
            uint64_t is_variadic : 1;
        } func;
    } as;
};

typedef enum parameter_kind {
    PARAM_KIND_EMPTY = 0,
    PARAM_KIND_DECL,
    PARAM_KIND_KR_IDENT,
    PARAM_KIND_VARIADIC
} parameter_kind_t;

struct parameter {
    parameter_kind_t kind;
    int span;
    decl_spec_t decl_spec;
    declarator_t *declarator;
    initializer_t *intializer;
    const char *name;
};

/* A single enumeration item. */
typedef struct enum_item {
    int span;
    const char *name;
    expr_t *value;
} enum_item_t;

/* A single struct/union field. */
typedef struct struct_union_field {
    int span;
    decl_spec_t spec;
    declarator_t *declarator;
    expr_t *bit_width;  /* constant expression */
} struct_union_field_t;

/* Initialized declarator, aka declarator = intializer. */
typedef struct init_declarator {
    int span;
    declarator_t *declarator;
    initializer_t init;
} init_declarator_t;

typedef enum decl_kind {
    DECL_KIND_EMPTY,    /* no declaration, e.g. just a semicolon, ; */
    DECL_KIND_TYPE,     /* typedef types or tags */
    DECL_KIND_OBJ,      /* object type declarations, e.g. unsigned x */
    DECL_KIND_FUNC,     /* function declarations */
} decl_kind_t;

/* Represents a single declaration. */
typedef struct decl {
    uint64_t node_kind : 2;
    uint64_t kind : 2;
    uint64_t span : 32;
    uint64_t n : 28;  /* Used for both 'init_decls' and 'old_style_decl' buff */
    decl_spec_t declspec;

    union {
        init_declarator_t *init_decls;

        struct {
            declarator_t *declarator;
            parameter_t *old_style_decl;
            stmt_t *body;
        } func;
    } as;
} decl_t;

/* ---- STATEMENTS ---- */

typedef enum stmt_kind {
    STMT_KIND_INVALID = 0,
    STMT_KIND_EMPTY,  /* statements with just a semicolon */
    STMT_KIND_EXPR,
    STMT_KIND_BLOCK,
    STMT_KIND_LABEL,
    STMT_KIND_CASE,
    STMT_KIND_DEFAULT,
    STMT_KIND_IF,
    STMT_KIND_SWITCH,
    STMT_KIND_WHILE,
    STMT_KIND_DO_WHILE,
    STMT_KIND_FOR,
    STMT_KIND_GOTO,
    STMT_KIND_CONTINUE,
    STMT_KIND_BREAK,
    STMT_KIND_RETURN
} stmt_kind_t;

/* Represents a single statement. */
struct stmt {
    uint64_t span : 32;
    uint64_t node_kind : 8;
    uint64_t kind : 8;

    union {
        expr_t *expr;
        stmt_t *default_stmt;

        struct { block_item_t *blocks; size_t nblocks; } block_stmt;
        struct { expr_t *cond; stmt_t *then; stmt_t *else_then; } if_stmt;
        struct { expr_t *cond; stmt_t *on; } switch_stmt;
        struct { const char *name; stmt_t *stmt; } label;
        struct { expr_t *expr; stmt_t *stmt; } case_stmt;
        struct { expr_t *cond; stmt_t *loop; } while_stmt;
        struct { stmt_t *loop; expr_t *cond; } do_while;
        struct { const char *label; } goto_stmt;
        struct { expr_t *expr; } return_stmt;
    } as;
};

/* We have two kinds of block items, declaration and statement. Used in
   compound/block statement. */
typedef enum block_item_kind {
    BLOCK_ITEM_KIND_DECL,
    BLOCK_ITEM_KIND_STMT
} block_item_kind_t;

struct block_item {
    block_item_kind_t kind;
    union { decl_t decl; stmt_t stmt; } as;
};


/* ---- EXPRESSIONS ---- */

typedef struct type_name {
    int span;
    decl_spec_t spec;
    declarator_t *abstract_declarator;
} type_name_t;

typedef enum literal_kind {
    LITERAL_KIND_NONE = 0,
    LITERAL_KIND_INT,
    LITERAL_KIND_FLOAT,
    LITERAL_KIND_CHAR,
    LITERAL_KIND_STRING
} literal_kind_t;

typedef enum base {
    BASE_HEX     = 16,
    BASE_DECIMAL = 10,
    BASE_OCTAL   = 8,
    BASE_BINARY  = 2,
    BASE_NONE    = 0
} base_t;

typedef enum float_suffix {
    FLOAT_SUFFIX_NONE,
    FLOAT_SUFFIX_F,
    FLOAT_SUFFIX_L
} float_suffix_t;

typedef enum string_ch_prefix {
    STRING_CH_PREFIX_NONE,
    STRING_CH_PREFIX_WIDE
} string_ch_prefix_t;

/* Literally a literal. */
typedef struct literal {
    int span;
    literal_kind_t kind;

    union {
        struct {
            uint64_t value;
            base_t base;
            unsigned is_unsigned : 1;
            unsigned long_rank : 2;
            unsigned overflow : 1;
        } integer;

        struct {
            long double value;
            unsigned is_hex : 1;
            float_suffix_t suffix;
        } real;

        struct {
            uint32_t value;
            unsigned prefix : 8;
            unsigned multi : 1;
            unsigned malformed : 1;
        } ch;

        struct {
            uint8_t *bytes;
            size_t len;
            string_ch_prefix_t prefix;
            unsigned malformed : 1;
        } str;
    } as;
} literal_t;

typedef enum expr_kind {
    EXPR_KIND_NONE = 0,
    EXPR_KIND_IDENT,
    EXPR_KIND_LITERAL,
    EXPR_KIND_GROUP,
    EXPR_KIND_COMPOUND_LITERAL,
    EXPR_KIND_CALL,
    EXPR_KIND_INDEX,
    EXPR_KIND_MEMBER,
    EXPR_KIND_POST_INC,
    EXPR_KIND_POST_DEC,
    EXPR_KIND_UNARY,
    EXPR_KIND_SIZEOF_EXPR,
    EXPR_KIND_SIZEOF_TYPE,
    EXPR_KIND_CAST,
    EXPR_KIND_BINARY,
    EXPR_KIND_COND,
    EXPR_KIND_ASSIGN,
    EXPR_KIND_COMMA
} expr_kind_t;

typedef enum unary_kind {
    UNARY_KIND_NONE,
    UNARY_KIND_ADDR,
    UNARY_KIND_DEREF,
    UNARY_KIND_POS,
    UNARY_KIND_NEG,
    UNARY_KIND_BITNOT,
    UNARY_KIND_LOGNOT,
    UNARY_KIND_PRE_INC,
    UNARY_KIND_PRE_DEC
} unary_kind_t;

typedef enum binary_kind {
    BINARY_KIND_NONE,
    BINARY_KIND_MUL,
    BINARY_KIND_DIV,
    BINARY_KIND_MOD,
    BINARY_KIND_ADD,
    BINARY_KIND_SUB,
    BINARY_KIND_SHL,
    BINARY_KIND_SHR,
    BINARY_KIND_LT,
    BINARY_KIND_LE,
    BINARY_KIND_GT,
    BINARY_KIND_GE,
    BINARY_KIND_EQ,
    BINARY_KIND_NE,
    BINARY_KIND_BITAND,
    BINARY_KIND_BITXOR,
    BINARY_KIND_BITOR,
    BINARY_KIND_LOGAND,
    BINARY_KIND_LOGOR
} binary_kind_t;

typedef enum assign_kind {
    ASSIGN_KIND_NONE,
    ASSIGN_KIND_ASGN,  /* Just '=' */
    ASSIGN_KIND_ADD,
    ASSIGN_KIND_SUB,
    ASSIGN_KIND_MUL,
    ASSIGN_KIND_DIV,
    ASSIGN_KIND_MOD,
    ASSIGN_KIND_SHL,
    ASSIGN_KIND_SHR,
    ASSIGN_KIND_AND,
    ASSIGN_KIND_XOR,
    ASSIGN_KIND_OR
} assign_kind_t;

struct expr {
    uint64_t span : 32;
    uint64_t node_kind : 2;
    uint64_t kind : 5;
    uint64_t n : 25;  /* generally used to store number of items. */

    union {
        const char *ident;
        expr_t *inner;
        literal_t literal;

        /* Prefix. */
        struct { type_name_t type; expr_t *expr; } cast;
        struct { type_name_t type; initializer_t init; } compound;
        struct { expr_t *inner; } grouping;
        struct { type_name_t type; } sizeof_type;
        struct { unary_kind_t kind; expr_t *expr; } unary;

        /* Infix. */
        struct { expr_t *buffer; expr_t *idx; } index;
        /* Notice: for arguments, we are not using 'expr_t **'. */
        struct { expr_t *callee; expr_t *args; } call;
        struct { expr_t *obj; const char *field; unsigned int arrow: 1; } member;
        struct { expr_t *lhs; expr_t *rhs; } comma;
        struct { expr_t *cond; expr_t *then; expr_t *otherwise; } conditional;
        struct { binary_kind_t kind; expr_t *lhs; expr_t *rhs; } binary;
        struct { assign_kind_t kind; expr_t *lhs; expr_t *rhs; } assign;
    } as;
};


/* Prints an entire translation unit AST. */
void ast_dump_mc_translation_unit(
    buffer_t *restrict decls,
    buffer_t *restrict spans
);

#endif  /* MCC_AST_H */
