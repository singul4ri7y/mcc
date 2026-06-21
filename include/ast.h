#ifndef MCC_AST_H
#define MCC_AST_H

#include "lex.h"

/* Token span of the node, e.g. "x * y + z" expression spans from token x
   to token z. Mostly used for error reporting. */
typedef struct node_span {
    token_t first;
    token_t last;
} node_span_t;

/* Node kind. */
typedef enum node_kind {
    NODE_KIND_EXPR,
    NODE_KIND_STMT
} node_kind_t;

/* Represents a single AST node. */
typedef struct node {
    struct node *next;
    node_span_t span;
    node_kind_t kind;
} node_t;

/* Type of expression. */
typedef enum expr_kind {
    EXPR_KIND_IDENT
} expr_kind_t;

/* Represents an expression node. */
typedef struct epxr {
    node_t node;
    expr_kind_t kind;

    union {
        token_t ident;
    } as;
} expr_t;

#endif  // MCC_AST_H
