#include <stdio.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include "diag.h"
#include "lex.h"
#include "mcc.h"
#include "std.h"
#include "status.h"
#include "parser.h"
#include "ast.h"
#include "utils/arena.h"
#include "utils/buffer.h"
#include "utils/map.h"

/* Get the token kind at ith index. TK -> Token Kind, not to be confused with
   'tk' used as parameter/variable names throughout, which means 'token'. */
#define TK(p, i)               ((p)->tk_kind[(int) (i)])
/* Get token information at i'th index. */
#define REST(p, i)             (&(p)->tk_rest[(int) (i)])
/* We might a failed construct, when underlying productions panics. */
#define FAILED_CONSTRUCT(p)    ((p)->panic_mode)


typedef enum prec {
    PREC_NONE = 0,
    PREC_COMMA,      /* , */
    PREC_ASGN,       /* = += -= ... */
    PREC_COND,       /* ?: */
    PREC_LOGOR,      /* || */
    PREC_LOGAND,     /* && */
    PREC_IOR,        /* | (inclusive or) */
    PREC_XOR,        /* ^ */
    PREC_AND,        /* & */
    PREC_EQUAL,      /* == != */
    PREC_RELAT,      /* < <= > >= */
    PREC_SHIFT,      /* << >> */
    PREC_ADD,        /* + - */
    PREC_MUL,        /* * / % */
    PREC_PREFIX,     /* unary */
    PREC_POSTFIX,    /* () [] . -> postfix ++ -- */
    PREC_PRIMARY
} prec_t;

typedef expr_t *(*prefix_fn)(parser_t *restrict p);
typedef expr_t *(*infix_fn)(parser_t *restrict p, expr_t *restrict lhs);

/* Parse rules for precedence parsing. */
typedef struct parse_rule {
    prefix_fn prefix;
    infix_fn infix;
    prec_t prec;
} parse_rule_t;

/* Attaches with typedef name mapping to store scope information. */
typedef struct tdef_symbol {
    const char *name;
    int scope_depth;
    int prev_id;  /* Index of the previous symbol for this name. */
} tdef_symbol_t;

typedef struct scope {
    int depth;
    map_t tdefs;
    buffer_t tdef_symbols;  /* Stack the typedef symbols */
} scope_t;

/* FORWARD DECLARATIONS. */
static bool start_of_decl_spec(parser_t *restrict p, int tk, bool allow_storage,
    bool allow_fn);
static bool parse_decl_spec(parser_t *restrict p, decl_spec_t *restrict spec,
    bool allow_storage, bool allow_fn);
static const char *get_declarator_name(declarator_t *restrict declarator);
static bool start_of_declarator(parser_t *restrict p, int tk, bool dad);
static declarator_t *parse_declarator(parser_t *restrict p, bool is_daddy);
static bool start_of_expression(parser_t *restrict p);
static expr_t *pratt_driver(parser_t *restrict p, prec_t precedence);
static expr_t *parse_expression(parser_t *restrict p);
static expr_t *parse_assignment_expression(parser_t *restrict p);
static expr_t *parse_constant_expression(parser_t *restrict p);
static bool start_of_label_statement(parser_t *restrict p);
static void parse_block_statement(parser_t *restrict p, stmt_t *restrict s,
    bool push_scope);

/* Prefix operators/expressions. */
static expr_t *p_grouping_or_cast(parser_t *restrict p);
static expr_t *p_unary(parser_t *restrict p);
static expr_t *p_sizeof(parser_t *restrict p);
static expr_t *p_lit_num(parser_t *restrict p);
static expr_t *p_lit_str(parser_t *restrict p);
static expr_t *p_lit_char(parser_t *restrict p);
static expr_t *p_lit_ident(parser_t *restrict p);

/* Infix operators/expressions. */
static expr_t *i_call(parser_t *restrict p, expr_t *restrict callee);
static expr_t *i_index(parser_t *restrict p, expr_t *restrict buff);
static expr_t *i_member(parser_t *restrict p, expr_t *restrict obj);
static expr_t *i_comma(parser_t *restrict p, expr_t *restrict lhs);
static expr_t *i_conditional(parser_t *restrict p, expr_t *restrict cond);
static expr_t *i_binary(parser_t *restrict p, expr_t *restrict lhs);
static expr_t *i_postfix(parser_t *restrict p, expr_t *restrict subject);
static expr_t *i_assign(parser_t *restrict p, expr_t *lhs);


/* "p_" -> prefix functions, "i_" -> infix functions. */
static parse_rule_t rules[] = {
    [TOKEN_FOOBAR]     = { NULL,               NULL,          PREC_NONE },

    [TOKEN_LPAREN]     = { p_grouping_or_cast, i_call,        PREC_POSTFIX },
    [TOKEN_RPAREN]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_LBRACE]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_RBRACE]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_LSQUARE]    = { NULL,               i_index,       PREC_POSTFIX },
    [TOKEN_RSQUARE]    = { NULL,               NULL,          PREC_NONE },

    [TOKEN_DOT]        = { NULL,               i_member,      PREC_POSTFIX },
    [TOKEN_ARROW]      = { NULL,               i_member,      PREC_POSTFIX },
    [TOKEN_COMMA]      = { NULL,               i_comma,       PREC_COMMA },
    [TOKEN_COLON]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_SEMICOLON]  = { NULL,               NULL,          PREC_NONE },
    [TOKEN_QUESTION]   = { NULL,               i_conditional, PREC_COND },

    [TOKEN_PLUS]       = { p_unary,            i_binary,      PREC_ADD },
    [TOKEN_MINUS]      = { p_unary,            i_binary,      PREC_ADD },
    [TOKEN_ASTERISK]   = { p_unary,            i_binary,      PREC_MUL },
    [TOKEN_SLASH]      = { NULL,               i_binary,      PREC_MUL },
    [TOKEN_PERCENT]    = { NULL,               i_binary,      PREC_MUL },
    [TOKEN_INC]        = { p_unary,            i_postfix,     PREC_POSTFIX },
    [TOKEN_DEC]        = { p_unary,            i_postfix,     PREC_POSTFIX },

    [TOKEN_ASGN]       = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_ADDASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_SUBASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_MULASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_DIVASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_MODASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_SHLASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_SHRASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_ANDASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_XORASGN]    = { NULL,               i_assign,      PREC_ASGN },
    [TOKEN_ORASGN]     = { NULL,               i_assign,      PREC_ASGN },

    [TOKEN_EQ]         = { NULL,               i_binary,      PREC_EQUAL },
    [TOKEN_NE]         = { NULL,               i_binary,      PREC_EQUAL },
    [TOKEN_LT]         = { NULL,               i_binary,      PREC_RELAT },
    [TOKEN_LE]         = { NULL,               i_binary,      PREC_RELAT },
    [TOKEN_GT]         = { NULL,               i_binary,      PREC_RELAT },
    [TOKEN_GE]         = { NULL,               i_binary,      PREC_RELAT },

    [TOKEN_LOGAND]     = { NULL,               i_binary,      PREC_LOGAND },
    [TOKEN_LOGOR]      = { NULL,               i_binary,      PREC_LOGOR },
    [TOKEN_LOGNOT]     = { p_unary,            NULL,          PREC_NONE },

    [TOKEN_AND]        = { p_unary,            i_binary,      PREC_AND },
    [TOKEN_OR]         = { NULL,               i_binary,      PREC_IOR },
    [TOKEN_XOR]        = { NULL,               i_binary,      PREC_XOR },
    [TOKEN_NOT]        = { p_unary,            NULL,          PREC_NONE },
    [TOKEN_SHL]        = { NULL,               i_binary,      PREC_SHIFT },
    [TOKEN_SHR]        = { NULL,               i_binary,      PREC_SHIFT },

    [TOKEN_NUMBER]     = { p_lit_num,          NULL,          PREC_NONE },
    [TOKEN_STRING]     = { p_lit_str,          NULL,          PREC_NONE },
    [TOKEN_CHAR]       = { p_lit_char,         NULL,          PREC_NONE },
    [TOKEN_IDENT]      = { p_lit_ident,        NULL,          PREC_NONE },

    [TOKEN_AUTO]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_BREAK]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_CASE]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_CHARKW]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_CONST]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_CONTINUE]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN_DEFAULT]    = { NULL,               NULL,          PREC_NONE },
    [TOKEN_DO]         = { NULL,               NULL,          PREC_NONE },
    [TOKEN_DOUBLE]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_ELSE]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_ENUM]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_EXTERN]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_FLOAT]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_FOR]        = { NULL,               NULL,          PREC_NONE },
    [TOKEN_GOTO]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_IF]         = { NULL,               NULL,          PREC_NONE },
    [TOKEN_INLINE]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_INT]        = { NULL,               NULL,          PREC_NONE },
    [TOKEN_LONG]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_REGISTER]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN_RESTRICT]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN_RETURN]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_SHORT]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_SIGNED]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_SIZEOF]     = { p_sizeof,           NULL,          PREC_NONE },
    [TOKEN_STATIC]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_STRUCT]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_SWITCH]     = { NULL,               NULL,          PREC_NONE },
    [TOKEN_TYPEDEF]    = { NULL,               NULL,          PREC_NONE },
    [TOKEN_UNION]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_UNSIGNED]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN_VOID]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_VOLATILE]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN_WHILE]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN__BOOL]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN__COMPLEX]   = { NULL,               NULL,          PREC_NONE },
    [TOKEN__IMAGINARY] = { NULL,               NULL,          PREC_NONE },

    [TOKEN_HASH]       = { NULL,               NULL,          PREC_NONE },
    [TOKEN_HHASH]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_ELLIPSIS]   = { NULL,               NULL,          PREC_NONE },

    [TOKEN_ERROR]      = { NULL,               NULL,          PREC_NONE },
    [TOKEN_EOF]        = { NULL,               NULL,          PREC_NONE },
};

static parse_rule_t none_rule = { NULL, NULL, PREC_NONE };
static parse_rule_t *get_rule(tk_t kind) {
    size_t n = sizeof(rules) / sizeof(rules[0]);

    if ((size_t) kind >= n)
        return &none_rule;

    return &rules[kind];
}

/* Peek nth index excluding error token. Relative indexing is supported. */
static int peek_n(parser_t *restrict p, int n) {
    int idx = p->count - 1;  /* EOF */

    /* Relative index. */
    n += p->pos;

    /* Negative index. */
    if(n < 0) n += p->count;
    /* Index validation. */
    if(n < 0) idx = 0;
    else if(n < p->count) idx = n;

    return idx;
}

/* Helper functions on top of peek_n(). */
static int peek(parser_t *restrict p) { return peek_n(p, 0); }
static int prev(parser_t *restrict p) { return peek_n(p, -1); }
static bool check(parser_t *restrict p, tk_t kind) {
    return TK(p, peek(p)) == kind;
}
static bool is_at_end(parser_t *restrict p) { return check(p, TOKEN_EOF); }

/* Advance by one token. Returns consumed token index. */
static int advance(parser_t *restrict p) {
    int res = peek(p);
    if(!is_at_end(p)) (void) p->pos++;
    return res;
}

/* Consume a token and return true if matches. Return false otherwise. */
static bool match(parser_t *restrict p, tk_t expected) {
    bool res = false;
    if(check(p, expected)) {
        (void) advance(p);
        res = true;
    }

    return res;
}

/* Create a span from a single token. Returns index of span buffer. Returns
   nospan in case of fatal errors. */
static inline span_id_t span_from(parser_t *restrict p, int tk) {
    span_id_t res = nospan;
    if(tk < 0) goto end;

    span_t span = { 0 };
    span.start = span.end = REST(p, tk)->loc;

    /* Not being able to create span should be a fatal error because the AST
       will desynchronize with spans. */
    if(!STATUS_ISOK(buffer_add(p->spans, &span)))
        fatal_error("failed to create span");

    res = p->spans->count - 1;

end:
    return res;
}

/* Combine two spans. */
/* a = span from x -> y, b = span from i -> j, combining these two spans
   should yield x -> j. */
static inline span_id_t span_combine(
    parser_t *restrict p,
    span_id_t a, span_id_t b
) {
    int res = nospan;
    if(a == nospan || b == nospan) {
        res = a != nospan ? a : nospan;
        goto end;
    }

    span_t *x = BUFFER_GET(p->spans, span_t, a);
    span_t *y = BUFFER_GET(p->spans, span_t, b);
    x->end = y->end;
    res = a;

end:
    return res;
}

/* Extend the span to given token. */
static inline span_id_t span_to(
    parser_t *restrict p,
    span_id_t id, int tk
) {
    int res = nospan;
    if(id == nospan || tk < 0) goto end;

    span_t *span = BUFFER_GET(p->spans, span_t, id);
    span->end = REST(p, tk)->loc;
    res = id;

end:
    return res;
}

static inline span_id_t span_dup(parser_t *restrict p, span_id_t id) {
    int res = nospan;
    if(id == nospan) goto end;

    span_t *span = BUFFER_GET(p->spans, span_t, id);
    span_t dup;
    (void) memcpy(&dup, span, sizeof(span_t));

    /* Push to span buffer. */
    if(!STATUS_ISOK(buffer_add(p->spans, &dup)))
        fatal_error("failed to duplicate span");

    res = p->spans->count - 1;

end:
    return res;
}

/* Creates and returns a new span for pointing inside a literal. */
static inline span_id_t span_literal_introspect(
    parser_t *restrict p,
    span_id_t id, int i, int length
) {
    int res = nospan;
    if(id == nospan) goto end;

    res = span_dup(p, id);
    span_t *span = BUFFER_GET(p->spans, span_t, res);

    /* We are inside the literal. */
    span->start.col += i;
    span->start.length = length;
    span->end.col += i;
    span->end.length = length;

end:
    return res;
}

/* Add diagnostics at some token position. Both summary and label strings are
   formatted and uses the same variable argument list. */
static inline void parser_diag(
    parser_t *restrict p,
    diag_kind_t kind, span_id_t span_idx,
    const char *s_fmt, const char *l_fmt, ...
) {
    /* No error reporting if we are panicking. */
    if(p->panic_mode) goto end;
    p->had_error |= (kind == DIAG_ERR);

    va_list va;
    va_start(va, l_fmt);

    (void) diag_add(p->report, p->misc_arena, kind, span_idx, DIAG_CODE_GENERIC,
        s_fmt, l_fmt, va);
    va_end(va);

end:
    return;
}

/* Wrapper diagnostic function for single token spans. */
static inline void parser_diag_tk(
    parser_t *restrict p,
    diag_kind_t kind, int tk,
    const char *s_fmt, const char *l_fmt, ...
) {
    /* No error reporting if we are panicking. */
    if(p->panic_mode) goto end;
    p->had_error |= (kind == DIAG_ERR);

    int span_idx = span_from(p, tk);
    va_list va;
    va_start(va, l_fmt);
    (void) diag_add(p->report, p->misc_arena, kind, span_idx, DIAG_CODE_GENERIC,
        s_fmt, l_fmt, va);
    va_end(va);

end:
    return;
}

/* Adds a follow-up diagnostic to previous diagnostic. */
static inline void parser_diag_followup(
    parser_t *restrict p,
    diag_kind_t kind, span_id_t span_idx,
    const char *s_fmt, const char *l_fmt, ...
) {
    /* No error reporting if we are panicking. */
    if(p->panic_mode) goto end;
    p->had_error |= (kind == DIAG_ERR);

    va_list va;
    va_start(va, l_fmt);

    (void) diag_followup(p->report, p->misc_arena, kind, span_idx, s_fmt, l_fmt,
        va);
    va_end(va);

end:
    return;
}

/* Helper followup diag function for single token span. */
static inline void parser_diag_followup_tk(
    parser_t *restrict p,
    diag_kind_t kind, int tk,
    const char *s_fmt, const char *l_fmt, ...
) {
    /* No error reporting if we are panicking. */
    if(p->panic_mode) goto end;
    p->had_error |= (kind == DIAG_ERR);

    int span_idx = span_from(p, tk);
    va_list va;
    va_start(va, l_fmt);
    (void) diag_followup(p->report, p->misc_arena, kind, span_idx, s_fmt, l_fmt,
        va);
    va_end(va);

end:
    return;
}

/* Helper for diagnostics on scenarios where a certain token is expected. */
static inline void expect_diag(
    parser_t *restrict p,
    const char *what, const char *after
) {
    int tk = peek(p);
    const token_rest_t *rest = REST(p, tk);
    parser_diag_tk(p, DIAG_ERR, tk,
        "expected %s %s, got '%.*s' instead",
        "required %s here",
        what, after, rest->loc.length, rest->start, what);
}

/* Return token index if matches, otherwise raise an error. */
static inline int expect(
    parser_t *restrict p,
    tk_t kind,
    const char *what, const char *after
) {
    int res = p->count - 1;
    if(check(p, kind)) {
        res = advance(p);
        goto out;
    }

    /* Not what we expected. */
    expect_diag(p, what, after);
    res = peek(p);

out:
    return res;
}

/* Enters panic mode, when we have a fatal error in any construct. */
static inline void panic(parser_t *restrict p) {
    p->panic_mode = true;
}

/* Little helper function for braces stat counting used in the synchronizers. */
static inline void bounds_state_update(
    tk_t kind,
    int *restrict paren,
    int *restrict brace,
    int *restrict square
) {
    switch(kind) {
    case TOKEN_LPAREN:
        if(paren != NULL) (*paren)++;
        break;

    case TOKEN_RPAREN:
        if(paren != NULL)
            *paren -= (*paren > 0);
        break;

    case TOKEN_LBRACE:
        if(brace != NULL) (*brace)++;
        break;

    case TOKEN_RBRACE:
        if(brace != NULL)
            *brace -= (*brace > 0);
        break;

    case TOKEN_LSQUARE:
        if(square != NULL) (*square)++;
        break;

    case TOKEN_RSQUARE:
        if(square != NULL)
            *square -= (*square > 0);
        break;

    default: break;
    }
}

/* Synchronize until we hit given tokens. token_type_t buffer should be null/0
   terminated. */
static void synchronize_until(
    parser_t *restrict p,
    bool sync_to_semi,
    tk_t *types
) {
    if(!p->panic_mode) goto resolved;

    /* Balance (), {} and []. */
    int paren_depth, brace_depth, square_depth;
    paren_depth = brace_depth = square_depth = 0;  /* never goes below 0 */

    while(!is_at_end(p)) {
        tk_t kind = TK(p, peek(p));

        if(paren_depth == 0 && brace_depth == 0 && square_depth == 0) {
            /* Consume ';' if requested. */
            if (sync_to_semi && kind == TOKEN_SEMICOLON) {
                (void) advance(p);
                goto resolved;
            }

            for(int i = 0; types[i] != (tk_t) 0x00  /* NULL */; i++) {
                if(types[i] == kind)
                    goto resolved;
            }
        }

        bounds_state_update(kind, &paren_depth, &brace_depth, &square_depth);
        (void) advance(p);
    }

resolved:
    /* Get out of the panic mode if we are not at EOF. */
    if(!is_at_end(p))
        p->panic_mode = false;
}

/* Same as synchronize_until() but skips tokens even when the parser is not
   panicking. Parser generally panics when we have invalid constructs, but this
   function is useful when we are dealing with very mini-constructs for which
   we just don't need a routine. */
static void skip_until(
    parser_t *restrict p,
    bool stop_at_semi,
    tk_t *types
) {
    panic(p);
    synchronize_until(p, stop_at_semi, types);
}

/* Synchronizes a declaration. Leaves function body which can (or should)
   be parsed separately. */
static void synchronize_declaration(parser_t *restrict p) {
    if(!p->panic_mode) goto resolved;

    /* Values will never go below 0. */
    int paren_depth, brace_depth, square_depth;
    paren_depth = brace_depth = square_depth = 0;

    while(!is_at_end(p)) {
        tk_t kind = TK(p, peek(p));

        if(paren_depth == 0 && brace_depth == 0 && square_depth == 0) {
            switch(kind) {
            case TOKEN_SEMICOLON:
            case TOKEN_LBRACE:
                goto resolved;

            default: break;
            }
        }

        bounds_state_update(kind, &paren_depth, &brace_depth, &square_depth);
        (void) advance(p);
    }

resolved:
    if(!is_at_end(p))
        p->panic_mode = false;
}

/* Synchronize to next external declaration, consumes everything in between. */
static void synchronize_external_declaration(parser_t *restrict p) {
    if(!p->panic_mode) goto end;
    while(!is_at_end(p)) {
        if(match(p, TOKEN_SEMICOLON) || match(p, TOKEN_RBRACE)) goto end;
        if(start_of_decl_spec(p, peek(p), true, true)) goto end;

        (void) advance(p);
    }

end:
    if(!is_at_end(p))
        p->panic_mode = false;
}

/* Synchronize to next statement and/or declaration if we are panicking. */
static void synchronize_statement(
    parser_t *restrict p,
    /* Current statement we just parsed, for heuristics on whether to consume
       '{ ... }' or stop at '{'. */
    stmt_t *fresh
) {
    if(!p->panic_mode) goto done;

    bool is_expression_statement = (fresh == NULL) ? false :
        (fresh->kind == STMT_KIND_EXPR);
    int paren_depth, brace_depth;
    paren_depth = brace_depth = 0;  /* values never go below 0 */

    while(!is_at_end(p)) {
        int tk = peek(p);
        tk_t kind = TK(p, tk);

        /* If we are not inside of any bracket bounds, e.g. {; int x }. */
        if(paren_depth == 0 && brace_depth == 0) {
            /* Consume ';'. We are done. */
            if(kind == TOKEN_SEMICOLON) {
                (void) advance(p);
                goto done;
            }

            /* For expression statements, there are changes that we might
               encounter something like (struct yy) { initializer-list }.
               Consume past this kinds of constructs. Otherwise, stop. */
            if(kind == TOKEN_LBRACE && !is_expression_statement) goto done;

            /* Start of a declaration. */
            if(start_of_decl_spec(p, tk, true, true)) goto done;

            /* Start of a label statement. */
            if(start_of_label_statement(p)) goto done;

            /* Finally, if we encounter expressions. */
            if(start_of_expression(p)) goto done;
        }

        switch(kind) {
        case TOKEN_IF:
        case TOKEN_FOR:
        case TOKEN_WHILE:
        case TOKEN_DO:
        case TOKEN_SWITCH:
        case TOKEN_RETURN:
        case TOKEN_CASE:
        case TOKEN_DEFAULT:
        case TOKEN_BREAK:
        case TOKEN_CONTINUE:
        case TOKEN_GOTO:
            if(paren_depth == 0 && brace_depth == 0) goto done;
            break;

        default: break;
        }

        bounds_state_update(kind, &paren_depth, &brace_depth, NULL);
        (void) advance(p);
    }

done:
    if(!is_at_end(p))
        p->panic_mode = false;
}

/* Synchronizes a header expression, '(' expression ')'. We are trying to
   synchronize past the closing ')', because if we have a case where the inner
   expression had some kind error and closing ')' is nowhere to be found, we
   need to stop somewhere instead of consuming till EOF. */
static void synchronize_header_expression(parser_t *restrict p) {
    if(!p->panic_mode) goto resolved;

    /* Values below will never go below 0. */
    int paren_depth, brace_depth, square_depth;
    paren_depth = brace_depth = square_depth = 0;

    while(!is_at_end(p)) {
        int tk = peek(p);
        tk_t kind = TK(p, tk);

        if(paren_depth == 0 && brace_depth == 0 && square_depth == 0) {
            /* In block statement, we have declarations as well. So, we might
               encounter a declaration during synchronizing. */
            if(start_of_decl_spec(p, tk, true, true))
                goto resolved;

            switch(kind) {
            /* Possible outer boundaries. */
            case TOKEN_SEMICOLON:
            case TOKEN_RPAREN:
            case TOKEN_LBRACE:
                goto resolved;

            /* Statement starting keywords. The reason we are not using
               start_of_statement() here is because expressions are counted as a
               valid start of expression. We cannot afford that as we are
               synchronizing an expression. */
            case TOKEN_IF:
            case TOKEN_FOR:
            case TOKEN_WHILE:
            case TOKEN_DO:
            case TOKEN_SWITCH:
            case TOKEN_RETURN:
            case TOKEN_CASE:
            case TOKEN_DEFAULT:
            case TOKEN_BREAK:
            case TOKEN_CONTINUE:
            case TOKEN_GOTO:
                goto resolved;

            default: break;
            }
        }

        bounds_state_update(kind, &paren_depth, &brace_depth, &square_depth);
        (void) advance(p);
    }

resolved:
    if(!is_at_end(p))
        p->panic_mode = false;
}

/* Enter a nested scope. */
static void scope_push(parser_t *restrict p) {
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    if(scope == NULL)
        parser_fatal_error("could not enter scope: scope storage is missing");
    scope->depth++;
}

/* Pop out a scope. Returns true on pop success. Generally when we leave
   a compound statement, pop should be called. */
static bool scope_pop(parser_t *restrict p) {
    bool res = false;
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    if(scope == NULL)
        parser_fatal_error("could not leave scope: scope storage is missing");
    if(scope->depth == 0) goto end;

    buffer_t *tdef_symbols = &scope->tdef_symbols;
    while(tdef_symbols->count > 0) {
        tdef_symbol_t *last_sym = BUFFER_BACK(tdef_symbols, tdef_symbol_t);
        /* Leave symbols from outer scopes on the stack. */
        if(last_sym->scope_depth != scope->depth) break;

        map_t *tdefs = &scope->tdefs;
        /* Last removable symbol should to be f**ked off from map */
        if(last_sym->prev_id == -1) goto remove_symbol;

        /* Restore the symbol hidden by this scope. */
        status_t stat = MAP_SET(tdefs, last_sym->name, &last_sym->prev_id);
        if(!STATUS_ISOK(stat))
            parser_fatal_error("could not restore typedef symbol");
        goto release_symbol;

remove_symbol:
        /* No outer symbol left, so the name is no longer visible. */
        if(!map_fuckoff(tdefs, last_sym->name, strlen(last_sym->name)))
            parser_fatal_error("could not remove typedef symbol");

release_symbol:
        (void) buffer_pop(tdef_symbols);
    }
    scope->depth--;
    res = true;
end:
    return res;
}

/* Add a name to scope (typedefs or a variable). Name should be arena
   allocated. */
static int add_name(parser_t *restrict p, const char *name) {
    int res = STATUS_OK;
    if(name == NULL) {
        res = STATUS_INVARG;
        goto end;
    }
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    if(scope == NULL)
        parser_fatal_error("could not register typedef: "
                           "scope storage is missing");

    if(scope->depth == 0) { res = STATUS_NOSCOPE; goto end; }
    map_t *tdefs = &scope->tdefs;
    buffer_t *tdef_symbols = &scope->tdef_symbols;
    int *latest_id = MAP_GET(tdefs, name);

    tdef_symbol_t new_symbol = { 0 };
    new_symbol.name = name;
    new_symbol.scope_depth = scope->depth;
    new_symbol.prev_id = -1;

    /* If the name already exists in the map. */
    if(latest_id != NULL)
        new_symbol.prev_id = *latest_id;

    int new_id = (int) tdef_symbols->count;

    res = buffer_add(tdef_symbols, &new_symbol);
    if(!STATUS_ISOK(res)) goto end;
    res = MAP_SET(tdefs, name, &new_id);
    if(!STATUS_ISOK(res)) {
        (void) buffer_pop(tdef_symbols);
    }
end:
    return res;
}

/* Register a typedef name to current scope. */
static void register_typedef_name(parser_t *restrict p, const char *name) {
    if(name == NULL) goto out;

    status_t stat = add_name(p, name);
    if(!STATUS_ISOK(stat)) goto fatal;
    goto out;

fatal:
    fatal_error("could not register typedef name");
    /* unreachable. */

out:
    return;
}

/* Register all the declaration identifier names to current scope. */
static void register_typedef_names(
    parser_t *restrict p,
    buffer_t *restrict init_decls
) {
    BUFFER_FOREACH(init_decls, init_declarator_t, i) {
        const char *name = get_declarator_name(i->declarator);
        /* Abstract declarators. */
        if(name == NULL) continue;
        register_typedef_name(p, name);
    }
}

/* Returns true if the identifier is a currently visible typedef name. */
static bool is_typedef_name(parser_t *restrict p, int name) {
    bool res = false;
    if(TK(p, name) != TOKEN_IDENT) goto end;

    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    const token_rest_t *rest = REST(p, name);
    int *latest_id = map_get(&scope->tdefs,
        rest->start, rest->loc.length);
    if(latest_id != NULL) /* the name exists in the map */
        res = true;

end:
    return res;
}

/* Returns true if the given token kind is of any storage type. */
#define NO_OF_STORAGE_TYPES    5
static tk_t storage_class_list[NO_OF_STORAGE_TYPES] = {
    TOKEN_TYPEDEF, TOKEN_STATIC, TOKEN_EXTERN, TOKEN_AUTO, TOKEN_REGISTER
};
static bool is_storage_class(tk_t kind) {
    bool res = false;
    for(int i = 0; i < NO_OF_STORAGE_TYPES; i++) {
        if(kind == storage_class_list[i]) {
            res = true;
            goto out;
        }
    }

out:
    return res;
}

/* Returns the appropriate storage bit. */
static storage_class_t storage_class_bit(tk_t kind) {
    storage_class_t res;
    switch(kind) {
    case TOKEN_TYPEDEF: res = STORAGE_CLASS_TYPEDEF; goto end;
    case TOKEN_EXTERN: res = STORAGE_CLASS_EXTERN; goto end;
    case TOKEN_STATIC: res = STORAGE_CLASS_STATIC; goto end;
    case TOKEN_AUTO: res = STORAGE_CLASS_AUTO; goto end;
    case TOKEN_REGISTER: res = STORAGE_CLASS_REGISTER; goto end;
    default: res = STORAGE_CLASS_NONE; goto end;
    }

end:
    return res;
}


/* Returns true if the given token is a type qualifier. */
#define NO_OF_TYPE_QUALS    3
static tk_t type_qual_list[NO_OF_TYPE_QUALS] = {
    TOKEN_CONST, TOKEN_RESTRICT, TOKEN_VOLATILE
};
static bool is_type_qual(tk_t kind) {
    bool res = false;
    for(int i = 0; i < NO_OF_TYPE_QUALS; i++) {
        if(kind == type_qual_list[i]) {
            res = true;
            goto out;
        }
    }

out:
    return res;
}

/* Returns appropriate type qual bit. */
static type_quals_t type_qual_bit(tk_t kind) {
    type_quals_t res;
    switch(kind) {
    case TOKEN_CONST: res = TYPE_QUAL_CONST; goto end;
    case TOKEN_VOLATILE: res = TYPE_QUAL_VOLATILE; goto end;
    case TOKEN_RESTRICT: res = TYPE_QUAL_RESTRICT; goto end;
    default: res = TYPE_QUAL_NONE; goto end;
    }

end:
    return res;
}

/* Only parses type quals. */
static unsigned parse_type_quals(parser_t *restrict p) {
    type_quals_t res = TYPE_QUAL_NONE;
    while(is_type_qual(TK(p, peek(p)))) {
        int qual = advance(p);
        type_quals_t bit = type_qual_bit(TK(p, qual));
        if(res & bit) {
            const token_rest_t *rest = REST(p, qual);
            parser_diag_tk(p, DIAG_ERR, qual,
                "redundant type qualifier '%.*s'",
                "remove duplicate '%.*s' here",
                rest->loc.length, rest->start, rest->loc.length, rest->start);
        }

        res |= bit;
    }

    return res;
}

/* Return true if the given token kind is a function specifier. */
static bool is_func_spec(tk_t kind) { return kind == TOKEN_INLINE; }

/* Returns function specifier bit. */
static func_spec_t func_spec_bit(tk_t kind) {
    func_spec_t res = FUNC_SPEC_NONE;
    switch(kind) {
    case TOKEN_INLINE: res = FUNC_SPEC_INLINE; goto end;
    default: res = FUNC_SPEC_NONE; goto end;
    }

end:
    return res;
}

/* Returns true if the token kind is builtin type keyword. */
#define NO_OF_BUILTIN_TYPES    12
static tk_t builtin_type_list[NO_OF_BUILTIN_TYPES] = {
    TOKEN_VOID, TOKEN_CHARKW, TOKEN_SHORT, TOKEN_INT, TOKEN_LONG, TOKEN_FLOAT,
    TOKEN_DOUBLE, TOKEN_SIGNED, TOKEN_UNSIGNED, TOKEN__BOOL, TOKEN__COMPLEX,
    TOKEN__IMAGINARY
};
static bool is_builtin_type(tk_t kind) {
    bool res = false;
    for(int i = 0; i < NO_OF_BUILTIN_TYPES; i++) {
        if(kind == builtin_type_list[i]) {
            res = true;
            goto out;
        }
    }

out:
    return res;
}

/* Returns the builtin type flag bit (for builtin types). */
static types_t types_bit(tk_t kind) {
    types_t res;
    switch(kind) {
    case TOKEN_VOID: res = TYPE_VOID; goto end;
    case TOKEN_CHARKW: res = TYPE_CHAR; goto end;
    case TOKEN_SHORT: res = TYPE_SHORT; goto end;
    case TOKEN_INT: res = TYPE_INT; goto end;
    case TOKEN_LONG: res = TYPE_LONG; goto end;
    case TOKEN_FLOAT: res = TYPE_FLOAT; goto end;
    case TOKEN_DOUBLE: res = TYPE_DOUBLE; goto end;
    case TOKEN_SIGNED: res = TYPE_SIGNED; goto end;
    case TOKEN_UNSIGNED: res = TYPE_UNSIGNED; goto end;
    case TOKEN__BOOL: res = TYPE_BOOL; goto end;
    case TOKEN__COMPLEX: res = TYPE_COMPLEX; goto end;
    case TOKEN__IMAGINARY: res = TYPE_IMAGINARY; goto end;
    default: res = TYPE_NONE; goto end;
    }

end:
    return res;
}

/* Is the current token indicates start of a declaration specifier? */
static bool start_of_decl_spec(
    parser_t *restrict p, int tk,
    bool allow_storage, bool allow_fn
) {
    bool res = true;
    tk_t kind = TK(p, tk);
    if(allow_storage && is_storage_class(kind)) goto end;
    if(allow_fn && is_func_spec(kind)) goto end;
    if(
        kind == TOKEN_STRUCT ||
        kind == TOKEN_UNION ||
        kind == TOKEN_ENUM
    ) goto end;
    if(is_type_qual(kind) || is_builtin_type(kind)) goto end;
    if(is_typedef_name(p, tk)) goto end;

    res = false;

end:
    return res;
}

/* Is the token a type name? Builtin types and/or typedef types? */
static bool start_of_type_name(parser_t *restrict p, int tk) {
    return start_of_decl_spec(p, tk, false, false);
}

/* Parses type names. Used in type casting. */
static void parse_type_name(parser_t *restrict p, type_name_t *restrict type) {
    memset(type, 0, sizeof(*type));
    bool any_spec = parse_decl_spec(p, &type->spec, false, false);

    if(!any_spec) {
        parser_diag_tk(p, DIAG_ERR, peek(p),
            "expected a type name", "not a type name");
    }
    type->span = span_dup(p, type->spec.span);

    declarator_t *declarator = NULL;
    switch (TK(p, peek(p))) {
    case TOKEN_ASTERISK:
    case TOKEN_LPAREN:
    case TOKEN_LSQUARE:
        declarator = parse_declarator(p, true);
        if(declarator != NULL)
            type->span = span_combine(p, type->span, declarator->span);
        type->abstract_declarator = declarator;
        break;

    default:
        /* Do nothing. */
        break;
    }
}

/* Extracts and constructs arena allocated source string name from token. */
static inline const char *extract_src(parser_t *restrict p, int tk) {
    const token_rest_t *rest = REST(p, tk);
    return arena_strndup(p->ast_arena, rest->start, rest->loc.length);
}



/* Returns true if current token indicates start of an expression. */
static inline bool start_of_expression(parser_t *restrict p) {
    return get_rule(TK(p, peek(p)))->prefix != NULL;
}

/* Lends a helping hand based on heuristics of current token. */
static void expected_expression_help(parser_t *restrict p, int tk) {
    switch(TK(p, tk)) {
    case TOKEN_LBRACE:
        parser_diag_followup_tk(p, DIAG_HELP, tk,
            "maybe you intented to write a compound expression?",
            "e.g. (some_type) { initializer-list }");
        break;
    }
}

/* Helper for "required an expression for bla bla" error. */
static inline void require_expression_diag(
    parser_t *restrict p,
    /* Required a prefix ' ' in both of the strings. */
    const char *type, const char *what_for
) {
    int tk = peek(p);
    const token_rest_t *rest = REST(p, tk);
    parser_diag_tk(p, DIAG_ERR, tk,
        "expected a%s expression%s, '%.*s' does not start a valid "
        "expression",
        "required a%s expression here",
        type, what_for,
        rest->loc.length, rest->start,
        type);
    /* Help on current token heuristics. */
    expected_expression_help(p, tk);
}

/* Creates expr_t in arena and initializes it. */
static expr_t *create_expr(
    parser_t *restrict p,
    expr_kind_t kind,
    int span
) {
    expr_t *ex = ARENA_NEW(p->ast_arena, expr_t);
    if(ex == NULL)
        fatal_error("failed to create expr structure");

    memset(ex, 0, sizeof(*ex));
    ex->span = span;
    ex->kind = kind;

    return ex;
}

/* Returns a synthetic expression node of 1 (or true). */
static inline expr_t *synthetic_one(parser_t *restrict p) {
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, nospan);
    res->as.literal = (literal_t) {
        .kind = LITERAL_KIND_INT,
        .as.integer = {
            .base = 10,
            .is_unsigned = true,
            .long_rank = 0,
            .overflow = false,
            .value = 1ULL
        },
        .span = nospan
    };
    return res;
}

/* Parse a header like expression -> '(' expression ')', also rigorously
   synchronize for expression errors. */
static inline expr_t *parse_expression_header(
    parser_t *restrict p,
    /* Used when no expression is provided between the braces. */
    const char *missing_summary, const char *missing_label,
    /* Should include a prefix space in both of the messages below. Used when
       no valid expression is found. */
    const char *expr_type, const char *expr_what_for,
    /* Used when ')' is missing. */
    const char *expect_what, const char *expect_after,
    /* Opening '(' note message. */
    const char *note
) {
    expr_t *res = NULL;
    int lparen = prev(p);

    int cur = peek(p);
    if(TK(p, cur) == TOKEN_RPAREN) {
        parser_diag_tk(p, DIAG_ERR, cur, missing_summary, missing_label);
        panic(p);
        goto end;
    }
    if(!start_of_expression(p)) {
        require_expression_diag(p, expr_type, expr_what_for);
        goto end;
    }

    res = parse_expression(p);
    if(FAILED_CONSTRUCT(p)) {
        /* Expressions are used as headers in a lot of scenarios. They are used
           in statements conditions, (multi-stage) grouping etc. So, we need to
           syncrhonize keeping all the ending boundary possibilities in mind. */
        /* ')' is matched here. */
        synchronize_header_expression(p);
        goto end;
    }

    if(match(p, TOKEN_RPAREN)) goto end;

    /* We couldn't consume a left parentheses to begin with. */
    if(TK(p, lparen) != TOKEN_LPAREN) goto end;
    expect_diag(p, expect_what, expect_after);
    parser_diag_followup_tk(p, DIAG_NOTE, lparen,
        note, "missing closing ')' here");

end:
    return res;
}

/* Parses a single designator. */
static void parse_single_designator(
    parser_t *restrict p, designator_t *restrict desig
) {
    desig->span = span_from(p, peek(p));
    if(match(p, TOKEN_DOT)) {
        desig->kind = DESIG_KIND_FIELD;

        if(match(p, TOKEN_IDENT)) {
            int last = prev(p);
            desig->as.field = extract_src(p, last);
            desig->span = span_to(p, desig->span, last);
        } else {
            expect_diag(p, "a field name", "after '.'");
            panic(p);
        }

        goto end;
    }

    int lsquare = advance(p);  /* consume '[' */
    desig->kind = DESIG_KIND_INDEX;

    if(!start_of_expression(p)) {
        require_expression_diag(p, " constant", " as designator");
        panic(p);
        goto end;
    }

    desig->as.index = parse_constant_expression(p);
    /* Say, if we have remaining expression in case of some error. */
    if(FAILED_CONSTRUCT(p)) goto end;
    desig->span = span_combine(p, desig->span, desig->as.index->span);

    if(match(p, TOKEN_RSQUARE)) {
        desig->span = span_to(p, desig->span, prev(p));
        goto end;
    }

    expect_diag(p, "a closing ']'", "at the end of designator");
    /* Followup note for '[' starting location. */
    parser_diag_followup_tk(p, DIAG_NOTE, lsquare,
        "for the starting '[' of the designator",
        "missing closing ']'");

    /* Now we can have 4 possible scenarios. */
    tk_t kind = TK(p, peek(p));
    tk_t kind_next = TK(p, peek_n(p, 1));
    /* Missing token, we're fine. */
    if(kind == TOKEN_ASGN) goto end;
    /* A single stray token in between, but we got the desired token, ']'. */
    else if(kind_next == TOKEN_RSQUARE) {
        (void) advance(p);
        (void) advance(p);
    }
    /* Stray token in-between + missing ']', just silently consume the stray. */
    else if(kind_next == TOKEN_ASGN)
        (void) advance(p);
    /* Multiple of stray tokens. Bad. Panic and get out. */
    else panic(p);

end:
    return;
}

/* Parses a designation. */
static void parse_designation(
    parser_t *restrict p, designation_t *restrict designation
) {
    memset(designation, 0, sizeof(*designation));
    designation->span = span_from(p, peek(p));

    designator_t *designator = NULL;
    /* Designation is a list of designators. */
    while(check(p, TOKEN_DOT) || check(p, TOKEN_LSQUARE)) {
        designator_t *d = ARENA_NEW(p->ast_arena, designator_t);
        if(!d)
            fatal_error("failed to allocate memory to store designator");

        parse_single_designator(p, d);
        if(FAILED_CONSTRUCT(p)) {
            /* Discard designator (sub-construct) and locally synchronize to '.'
               or '[', upto '=' for next designator parse. */
            synchronize_until(p, false, (tk_t []) { TOKEN_DOT, TOKEN_LSQUARE,
                TOKEN_ASGN, (tk_t) 0x00  /* NULL */ });
            continue;
        }
        d->next = designator;
        designator = d;
        designation->span = span_combine(p, designation->span, d->span);
    }

    if(match(p, TOKEN_ASGN)) {
        designation->span = span_to(p, designation->span, prev(p));
        goto end;
    }

    expect_diag(p, "'='", "after designation");

    tk_t kind_next = TK(p, peek_n(p, 1));
    /* Just missing '=', we're fine. */
    if(start_of_expression(p)) goto end;
    /* A single stray character in between, but we got '=' after. */
    else if(kind_next == TOKEN_ASGN) {
        (void) advance(p);
        (void) advance(p);
    }
    /* Stray tokens in between + missing '=', everything else Ok. */
    else if(get_rule(kind_next)->prefix != NULL)
        (void) advance(p);
    /* Loads of stray tokens, bad. Panic. */
    else panic(p);

end:
    designation->designator = designator;
}

/* Parses an initializer and/or initializer list. */
static void parse_initializer(
    parser_t *restrict p, initializer_t *restrict init
) {
    memset(init, 0, sizeof(*init));
    init->span = span_from(p, peek(p));

    if(start_of_expression(p)) {
        init->kind = INIT_KIND_EXPR;
        init->as.expr = parse_assignment_expression(p);
        /* Synchronization for failed construct should be handled by the parent
           construct. */
        if(init->as.expr != NULL)
            init->span = span_combine(p, init->span, init->as.expr->span);
        goto end;
    }
    else if(!match(p, TOKEN_LBRACE)) {
        int tk = peek(p);
        const token_rest_t *rest = REST(p, tk);
        parser_diag_tk(p, DIAG_ERR, tk,
            "expected an intializer, got '%.*s' instead",
            "add an expression or an { initializer list } here",
            rest->loc.length, rest->start);
        goto end;
    }

    /* "{" initializer-list "}" */
    int lbrace = prev(p);
    init->kind = INIT_KIND_LIST;
    init->span = span_from(p, lbrace);

    buffer_t items = { 0 };
    status_t stat = BUFFER_CREATE(&items, init_item_t);
    if(!STATUS_ISOK(stat)) {
        fatal_error("failed to create buffer to store initializer list "
            "items");
    }

    while(!check(p, TOKEN_RBRACE) && !is_at_end(p)) {
        init_item_t item = { 0 };
        status_t stat = STATUS_OK;
        item.span = span_from(p, peek(p));
        /* Parse designation for the initializer list. */
        if(check(p, TOKEN_LSQUARE) || check(p, TOKEN_DOT)) {
            item.designation = ARENA_NEW(p->ast_arena, designation_t);
            if(item.designation == NULL) {
                fatal_error("failed to allocate memory to store "
                    "designation");
            }

            parse_designation(p, item.designation);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_COMMA,
                    TOKEN_DOT, TOKEN_LSQUARE, TOKEN_RBRACE,
                    (tk_t) 0x00 /* NULL */ });
                /* Consume if it's ',', leave other matches. We're doing this
                   because we are supposed to consume ',' at the end of this
                   loop. */
                if(TK(p, peek(p)) == TOKEN_COMMA) (void) advance(p);

                continue;
            }
            item.span = span_combine(p, item.span, item.designation->span);
        }

        parse_initializer(p, &item.init);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_RBRACE,
                0x00  /* NULL */});
        } else item.span = span_combine(p, item.span, item.init.span);

        stat = buffer_add(&items, &item);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to push initializer list item "
                               "to buffer");
        }

        bool comma = match(p, TOKEN_COMMA);
        if(comma) item.span = span_to(p, item.span, prev(p));
        init->span = span_combine(p, init->span, item.span);

        bool rbrace = check(p, TOKEN_RBRACE);
        if(comma && rbrace) break;
        else if(!comma) break;
    }

    if(match(p, TOKEN_RBRACE))
        init->span = span_to(p, init->span, prev(p));
    else {
        expect_diag(p, "closing '}'", "after initializer list");
        parser_diag_followup_tk(p, DIAG_NOTE, lbrace,
            "for starting '{' of initializer list",
            "missing closing '}' here");
    }

    stat = buffer_arena_migrate(&items, p->ast_arena);
    if(!STATUS_ISOK(stat)) {
        fatal_error("failed to migrate initializer list arena "
                           "to buffer");
    }

    size_t count = 0;
    init->as.items = buffer_retrieve(&items, &count);
    init->nitems = (unsigned int) count;

    // TODO: Add C23 support here (later).
    if(p->std != STD_MC27) {
        parser_diag(p, DIAG_ERR, init->span,
            "empty initializer is strict MC27 and C23 feature",
            "use emtpy intializer e.g. { 0 } instead if intended");
    }

end:
    return;
}

/* Parses grouping/casting expressions. */
static expr_t *p_grouping_or_cast(parser_t *restrict p) {
    expr_t *res = NULL;
    int lparen = prev(p);
    /* Should be PREC_POSTFIX. */
    prec_t current_prec = get_rule(TK(p, prev(p)))->prec;

    /* If we are dealing with a cast and/or compound literal. */
    if(start_of_type_name(p, peek(p))) {
        type_name_t type = { 0 };
        parse_type_name(p, &type);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_until(p, false, (tk_t []) { TOKEN_RPAREN,
                TOKEN_SEMICOLON, TOKEN_LBRACE, 0x00  /* NULL */ });
        }
        int rparen = expect(p, TOKEN_RPAREN, "a ')'", "after cast");
        if(TK(p, rparen) != TOKEN_RPAREN) {
            parser_diag_followup_tk(p, DIAG_NOTE, lparen,
                "for the starting '(' of type cast",
                "missing closing ')' here");
        }

        /* Typename span duplicate. */
        int type_dup_span = span_dup(p, type.span);
        /* Compound expression. */
        if(check(p, TOKEN_LBRACE)) {
            res = create_expr(p, EXPR_KIND_COMPOUND_LITERAL, type_dup_span);
            res->as.compound.type = type;

            parse_initializer(p, &res->as.compound.init);
            res->span = span_combine(p, res->span, res->as.compound.init.span);

            goto end;
        }

        /* (cast) cast-expression */
        res = create_expr(p, EXPR_KIND_CAST, type_dup_span);
        res->as.cast.type = type;

        /* We can tolerate more unary expressions or successive casting.
            Hence, we need PREC_PREFIX (unary) precedence right now as
            there are not many infix operators that can be used during
            casting. */
        if(!start_of_expression(p)) {
            require_expression_diag(p, " castee", " to cast");
            goto end;
        }
        expr_t *cast = pratt_driver(p, current_prec - 1);
        res->span = span_combine(p, res->span, cast->span);

        res->as.cast.expr = cast;
        goto end;
    }

    /* Standard grouping expression. */
    res = create_expr(p, EXPR_KIND_GROUP, span_from(p, lparen));
    expr_t *inner = parse_expression_header(p,
        /* Missing expression errors. */
        "no grouping expression provided", "required an expression here",
        /* Invalid expression error. */
        " group inner", "",
        /* Missing ')' error. */
        "a ')'", "at the end of grouping",
        /* Followup note. */
        "for the starting '(' of grouping expression");
    if(inner != NULL)
        res->span = span_combine(p, res->span, inner->span);

    int closing = prev(p);
    if(TK(p, closing) == TOKEN_RPAREN)
        res->span = span_to(p, res->span, closing);

    res->as.inner = inner;

end:
    return res;
}

/* Parse unary operation. */
static expr_t *p_unary(parser_t *restrict p) {
    int sym = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_UNARY, span_from(p, sym));
    switch(TK(p, sym)) {
    case TOKEN_PLUS: res->as.unary.kind = UNARY_KIND_POS; break;
    case TOKEN_MINUS: res->as.unary.kind = UNARY_KIND_NEG; break;
    case TOKEN_INC: res->as.unary.kind = UNARY_KIND_PRE_INC; break;
    case TOKEN_DEC: res->as.unary.kind = UNARY_KIND_PRE_DEC; break;
    case TOKEN_AND: res->as.unary.kind = UNARY_KIND_ADDR; break;
    case TOKEN_ASTERISK: res->as.unary.kind = UNARY_KIND_DEREF; break;
    case TOKEN_NOT: res->as.unary.kind = UNARY_KIND_BITNOT; break;
    case TOKEN_LOGNOT: res->as.unary.kind = UNARY_KIND_LOGNOT; break;
    default: res->as.unary.kind = UNARY_KIND_NONE; break;
    }

    /* Parse unary expression. */
    if(!start_of_expression(p)) {
        char msg[48];
        const token_rest_t *rest = REST(p, sym);
        snprintf(msg, 48, " after unary operator '%.*s'",
            rest->loc.length, rest->start);
        require_expression_diag(p, " followup expression", msg);
        goto end;
    }

    expr_t *unary = pratt_driver(p, PREC_PREFIX);
    /* Failed construct should be handled by the parent construct. */
    if(unary != NULL)
        res->span = span_combine(p, res->span, unary->span);

    res->as.unary.expr = unary;

end:
    return res;
}

/* Parse sizeof. */
static expr_t *p_sizeof(parser_t *restrict p) {
    expr_t *res = create_expr(p, EXPR_KIND_SIZEOF_TYPE, span_from(p, prev(p)));
    /* sizeof (type-name) */
    if(check(p, TOKEN_LPAREN) && start_of_type_name(p, peek_n(p, 1))) {
        int lparen = advance(p);
        parse_type_name(p, &res->as.sizeof_type.type);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_until(p, false, (tk_t []) { TOKEN_RPAREN,
                TOKEN_SEMICOLON, TOKEN_RBRACE, TOKEN_COMMA,
                0x00  /* NULL */ });
            /* Consume closing ')' if found. */
            if(TK(p, prev(p)) == TOKEN_RPAREN) (void) advance(p);

            res = NULL;
            goto end;
        }
        res->span = span_combine(p, res->span, res->as.sizeof_type.type.span);

        if(match(p, TOKEN_RPAREN)) {
            res->span = span_to(p, res->span, prev(p));
            goto end;
        }

        expect_diag(p, "closing ')'", "after sizeof type");
        parser_diag_followup_tk(p, DIAG_NOTE, lparen,
            "for starting '(' of sizeof (type)",
            "missing closing ')'");
        goto end;
    }

    res->kind = EXPR_KIND_SIZEOF_EXPR;
    /* sizeof unary-expression */
    if(!start_of_expression(p)) {
        require_expression_diag(p, "n unary", " after 'sizeof'");
        goto end;
    }
    expr_t *inner = pratt_driver(p, PREC_PREFIX);
    res->span = span_combine(p, res->span, inner->span);

    res->as.inner = inner;

end:
    return res;
}

/* Returns the base of a number token. */
static base_t number_base(const token_rest_t *restrict num) {
    base_t res = 0;

    const char *src = num->start;
    int length = num->loc.length;
    /* Just '0' is decimal. */
    if(src[0] != '0' && length == 1) {
        res = BASE_DECIMAL;
        goto end;
    }

    /* No '0' prefix, decimal. */
    if(src[0] != '0') {
        res = BASE_DECIMAL;
        goto end;
    }

    switch(src[1]) {
    case 'x':
    case 'X':
        res = BASE_HEX; goto end;

    case 'b':
    case 'B':
        res = BASE_BINARY; goto end;

    default: break;
    }

    /* Floating-point constants beginning with 0 are decimal. */
    char ch = '\0';
    for(int i = 0; i < length; i++) {
        ch = src[i];
        if(ch == '.' || ch == 'e' || ch == 'E') {
            res = BASE_DECIMAL;
            goto end;
        }
    }

    res = BASE_OCTAL;

end:
    return res;
}

/* Parse binary number. */
static uint64_t number_from_binary(const char *str, int size) {
    uint64_t value = 0;
    for (int i = 0; i < size; ++i)
        value = (value << 1) | (uint64_t) (str[i] - '0');

    return value;
}

/* Returns true if given character is hex digit. */
static inline bool is_hex(char ch) {
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

/* Self explanatory, returns true if given character is octal digit. */
static inline bool is_oct(char ch) {
    return ch >= '0' && ch <= '7';
}

/* Check for  */
static inline bool valid_digit_of_base(base_t base, char ch) {
    bool res = false;
    switch(base) {
    case BASE_HEX:
        res = is_hex(ch); break;

    case BASE_DECIMAL:
        res = ch >= '0' && ch <= '9'; break;

    case BASE_OCTAL:
        res = is_oct(ch); break;

    case BASE_BINARY:
        res = ch == '0' || ch == '1'; break;

    default: break;
    }

    return res;
}

/* Parse number litaral. */
/* In C99 a number can only have atmost 3 suffixes (ull or ULL). */
#define MAX_NUMBER_SUFFIX_LENGTH    3
static expr_t *p_lit_num(parser_t *restrict p) {
    int num = prev(p);
    int span_num = span_from(p, num);
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_num);

    const token_rest_t *rest = REST(p, num);
    res->as.literal.span = span_dup(p, span_num);

    const char *const src = rest->start;
    int length = rest->loc.length;

    base_t base = number_base(rest);
    const char *base_str = (base == BASE_HEX) ? "hexadecimal" :
        (base == BASE_OCTAL) ? "octal" :
            (base == BASE_BINARY) ? "binary" : "";
    bool got_dot = false;
    bool got_exp = false;
    int digits_after_exp = 0;

    /* To store non-digit separated number. */
    int count = 0;
    char *non_digit_separated_num = ARENA_NEW_N(p->ast_arena, char, length + 1);
    if(non_digit_separated_num == NULL)
        fatal_error("failed to allocate memory for number buffer");

    /* Greater than this means we might be in suffix land of number. */
    int suffix_zone_length = length - MAX_NUMBER_SUFFIX_LENGTH;
    char ch = '\0';
    int i = 0;
    i += (base == BASE_OCTAL);
    i += (base == BASE_HEX) || (base == BASE_BINARY) ? 2 : 0;

    /* Copy prefix. */
    (void) memmove(non_digit_separated_num, src, i * sizeof(char));
    count += i;

    for(; i < length; i++) {
        ch = src[i];

        /* Digit separator. */
        if(ch == '\'') {
            // TODO: Add C23 support here (later).
            if(p->std != STD_MC27) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "digit separators are only supported in C23 and MC27 "
                    "standards",
                    "remove this separator or use C23 or MC27 as standard");
                goto followup;
            }
            else if((i - 1 > 0) && (src[i - 1] == '\'')) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "got adjacent digit separators \"''\"",
                    "remove one separator \"'\"");
                goto followup;
            }

            continue;
        }

        /* Decimal point. */
        if(ch == '.') {
            if(base == BASE_OCTAL || base == BASE_BINARY) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "%s constants should only be integers",
                    "remove decimal point '.' here or use a different base",
                    base_str);
                goto followup;
            }

            if(got_dot) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "too many decimal points '.' in a single %sfloating-point "
                    "constant",
                    "remove extra decimal point",
                    base_str);
                goto followup;
            }

            got_dot = true;
        }

        /* Exponent for decimals. */
        else if(ch == 'e' || ch == 'E') {
            if(base == BASE_OCTAL || base == BASE_BINARY) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "%s constants should only be integers",
                    "remove '%c' or use a different base",
                    base_str, ch);
                goto followup;
            }

            if(got_exp) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "too many exponents in a single floating-point constant",
                    "remove extra '%c' from the constant here", ch);
                goto followup;
            }

            got_exp = true;
        }

        /* Hexadecimal exponent. */
        else if(ch == 'p' || ch == 'P') {
            if(base == BASE_DECIMAL) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "invalid exponent '%c' in decimal floating-point constant",
                    "did you mean to use '%c' instead?",
                    ch, ch == 'p' ? 'e' : 'E');
                goto followup;
            }
            else if(base == BASE_OCTAL || base == BASE_BINARY) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "%s constants should only be integers",
                    "remove '%c' or use a different base",
                    base_str, ch);
                goto followup;
            }

            if(got_exp) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "too many exponents in a single hexadecimal floating-point"
                    "constant",
                    "remove extra '%c' constants from here");
                goto followup;
            }

            got_exp = true;
        }

        /* The character might be '+'/'-'. */
        else if(ch == '+' || ch == '-') {
            if(!got_exp) {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, i, 1),
                    "invalid sign '%c' before exponent in %s%sconstant",
                    "remove or add after the exponent maybe?",
                    ch, base_str, (base != BASE_DECIMAL) ? " " : "");

                goto followup;
            }
        }

        /* Digit validation. */
        else if(!valid_digit_of_base(base, ch)) {
            /* The invalid digit/character might be part of suffix. */
            if(i + 1 >= suffix_zone_length) break;

            parser_diag(p, DIAG_ERR,
                span_literal_introspect(p, span_num, i, 1),
                "stray digit in %s%sconstant",
                "invalid digit '%c' here",
                base_str, (base != BASE_DECIMAL) ? " " : "", ch);

            goto followup;
        }
        else if(got_exp && (ch < '0' || ch > '9')) {
            parser_diag(p, DIAG_ERR,
                span_literal_introspect(p, span_num, i, 1),
                "digits after exponent must be base 10",
                "use decimal exponent digits");
            goto followup;
        }
        else if(base == BASE_HEX || base == BASE_DECIMAL)
            digits_after_exp += got_exp;

        /* Insert digit. */
        non_digit_separated_num[count++] = ch;
    }

    /* Terminate. */
    non_digit_separated_num[count] = '\0';

    if(got_exp && digits_after_exp == 0) {
        ch = (base == BASE_HEX) ? 'p' : 'e';
        parser_diag_tk(p, DIAG_ERR, num,
            "at least a single digit should follow after exponent in "
            "%sfloating-point constant",
            "add a digit after '%c' or '%c'",
            base == BASE_HEX ? "hexadecimal " : "", ch);
        goto end;
    }

    if(base == BASE_HEX && got_dot && !got_exp) {
        parser_diag_tk(p, DIAG_ERR, num,
            "hexadecimal floating-point constants mandates exponent",
            "add 'p' or 'P' followed by digits to add an exponent");
        goto end;
    }

    int suffix_start_index = i;
    int suffix_length = length - suffix_start_index;

    /* If the number is floating point. */
    char *endptr = NULL;
    if(got_exp || got_dot) {
        res->as.literal.kind = LITERAL_KIND_FLOAT;
        float_suffix_t suffix = FLOAT_SUFFIX_NONE;

        if(suffix_length != 0) {
            ch = src[length - 1];

            /* Single precision. */
            if(ch == 'f' || ch == 'F')
                suffix = FLOAT_SUFFIX_F;
            /* Long double precision. */
            else if(ch == 'l' || ch == 'L')
                suffix = FLOAT_SUFFIX_L;
            else {
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_num, length - 1, 1),
                    "invalid suffix '%.*s' for floating-point constant",
                    "use a valid suffix, e.g. 'L/l' or 'F/f'",
                    suffix_length, src + suffix_start_index);
                goto end;
            }
        }

        errno = 0;
        res->as.literal.as.real.value = strtold(non_digit_separated_num,
            &endptr);
        res->as.literal.as.real.is_hex = (base == BASE_HEX);
        res->as.literal.as.real.suffix = suffix;

        if(errno == ERANGE) {
            parser_diag_tk(p, DIAG_ERR, num,
                "floating-point constant is too %s",
                "converging to '%s'",
                res->as.literal.as.real.value == 0.0L ? "small" : "big",
                isinf(res->as.literal.as.real.value) ?
                    "infinity and beyond" : "0.0");
            goto end;
        }

        if(*endptr != '\0') {
            parser_diag_tk(p, DIAG_ERR, num,
                "malformed floating-point constant",
                "use a valid floating-point constant");
            goto end;
        }

        goto end;
    }

    /* Integer. */
    res->as.literal.kind = LITERAL_KIND_INT;
    res->as.literal.as.integer.base = base;
    res->as.literal.as.integer.long_rank = 0;

    /* If we haven't gotten any suffixes, just jump to process. */
    if(suffix_length == 0) goto process_int;

    /* Validate integer suffix set. */
    static const char *valid_integer_suffixes[] = { "u", "l", "ul", "ll",
        "ull" };
    static int valid_integer_suffixes_length[] = { 1, 1, 2, 2,
        MAX_NUMBER_SUFFIX_LENGTH };
    int possible_integer_suffixes = sizeof(valid_integer_suffixes) /
        sizeof(valid_integer_suffixes[0]);

    const char *src_suff = src + suffix_start_index;
    const char *suff = NULL;
    bool suffix_match = false;
    for(i = 0; i < possible_integer_suffixes; i++) {
        if(suffix_length != valid_integer_suffixes_length[i]) continue;

        suff = valid_integer_suffixes[i];
        int j = 0;
        bool match = true;
        while(j < suffix_length) {
            ch = suff[j];
            if(src_suff[j] != ch && src_suff[j] != (ch ^ ' ')) {
                match = false;
                break;
            }
            (void) j++;
        }

        if(match) { suffix_match = match; break; }
    }

    if(!suffix_match) {
        parser_diag(p, DIAG_ERR,
            span_literal_introspect(p, span_num, suffix_start_index,
                suffix_length),
            "invalid suffix '%.*s' for integer constant",
            "use valid integer constant suffixes, e.g. 'ULL', 'L' etc.",
            suffix_length, src + suffix_start_index);
        goto followup;
    }

    for(i = suffix_start_index; i < length; i++) {
        ch = src[i];
        if(ch == 'u' || ch == 'U')
            res->as.literal.as.integer.is_unsigned = true;
        else if(ch == 'l' || ch == 'L')
            res->as.literal.as.integer.long_rank++;
    }

process_int:
    res->as.literal.as.integer.value = (base == BASE_BINARY) ?
        number_from_binary(non_digit_separated_num + 2, count - 2) :
        strtoull(non_digit_separated_num, &endptr, (int) base);
    if(errno == ERANGE) {
        parser_diag_tk(p, DIAG_ERR, num,
            "integer constant out of range",
            "use an integer constant within limits"
        );
        parser_diag_followup(p, DIAG_HELP, nospan,
            "take a peek at numerical limits in <limits.h> for desired "
            "integer width", NULL);
        goto end;
    }
    if(*endptr != '\0') {
        parser_diag_tk(p, DIAG_ERR, num,
            "malformed integer constant",
            "use a valid integer constant");
    }

    goto end;

followup:
parser_diag_followup_tk(p, DIAG_NOTE, num, "part of the number", NULL);

end:
    return res;
}

/* Returns literal prefix while populating 'start' and 'end' string pointer. */
static string_ch_prefix_t string_ch_literal_bounds(
    parser_t *restrict p,
    const token_rest_t *rest,
    const char **start, const char **end,
    char quote
) {
    string_ch_prefix_t prefix = STRING_CH_PREFIX_NONE;
    const char *s = rest->start;
    const char *e = rest->start + rest->loc.length;

    if(s < e && *s == 'L') { prefix = STRING_CH_PREFIX_WIDE; s++; }
    /* Starting quotation. */
    if(s < e && *s == quote) s++;  /* no need to throw error otherwise. */
    if(e > s && e[-1] == quote) e--;
    else {
        int tk = prev(p);
        tk_t kind = TK(p, tk);
        parser_diag_tk(p, DIAG_ERR, tk,
            "expected terminating quote '%c' of %s literal",
            "missing '%c' at the end",
            quote, kind == TOKEN_STRING ? "string" : "character", quote);
    }

    *start = s, *end = e;
    return prefix;
}

/* Gets hex numeric value. */
static uint32_t hex_val(char ch) {
    uint32_t res = 0;
    if(ch >= '0' && ch <= '9')
        res = (uint32_t) (unsigned char) (ch - '0');
    else if(ch >= 'a' && ch <= 'f')
        res = (uint32_t) (unsigned char) (ch - 'a') + 10;
    else if(ch >= 'A' && ch <= 'F')
        res = (uint32_t) (unsigned char) (ch - 'A') + 10;

    return res;
}

/* Decodes an escape sequence character. */
static uint32_t decode_escape(
    parser_t *restrict p, int lit,
    const char **start, const char *end, bool *bad,
    string_ch_prefix_t prefix
) {
    uint32_t res = 0;
    const char *prefix_type = (prefix == STRING_CH_PREFIX_WIDE) ? "wide " : "";
    const char *literal_type = (TK(p, lit) == TOKEN_STRING) ? "string" :
        "character";
    const token_rest_t *rest = REST(p, lit);

    const char *s = *start;
    /* Consider case like this L'\' -> missing escape sequence. */
    if(s == end) {
        parser_diag_tk(p, DIAG_ERR, lit,
            "end of %s%s constant after escape sequence '\\'",
            "missing escape sequence",
            prefix_type, literal_type);
        *bad = true;
        goto end;
    }

    int count = 0;
    int stride = 0;
    const char *cursor_start = NULL;
    switch(*s) {
    case '\'': res = (uint32_t) (unsigned char) '\''; (void) s++; goto end;
    case '"' : res = (uint32_t) (unsigned char) '"';  (void) s++; goto end;
    case '?' : res = (uint32_t) (unsigned char) '?';  (void) s++; goto end;
    case '\\': res = (uint32_t) (unsigned char) '\\'; (void) s++; goto end;
    case 'a' : res = (uint32_t) (unsigned char) '\a'; (void) s++; goto end;
    case 'b' : res = (uint32_t) (unsigned char) '\b'; (void) s++; goto end;
    case 'f' : res = (uint32_t) (unsigned char) '\f'; (void) s++; goto end;
    case 'n' : res = (uint32_t) (unsigned char) '\n'; (void) s++; goto end;
    case 'r' : res = (uint32_t) (unsigned char) '\r'; (void) s++; goto end;
    case 't' : res = (uint32_t) (unsigned char) '\t'; (void) s++; goto end;
    case 'v' : res = (uint32_t) (unsigned char) '\v'; (void) s++; goto end;

    /* \xFFFFFFF... consume all hex digits after it. */
    case 'x':
        (void) s++;

        count = 0;
        while(s < end && is_hex(*s)) {
            res = (res << 0x04) | (hex_val(*s) & 0x0F);
            (void) s++;
            (void) count++;
        }

        /* 2 hex for 1 byte and 8 hex for 4 byte. */
        if(
            (prefix == STRING_CH_PREFIX_NONE && count > 2) ||
            (prefix == STRING_CH_PREFIX_WIDE && count > 8)
        ) {
            stride = (int) (s - rest->start);
            parser_diag(p, DIAG_WARN,
                span_literal_introspect(p, span_from(p, lit), stride, 1),
                "hex escape sequence is out of range in %s%s constant",
                "can tolerate upto %d hex",
                prefix_type, literal_type,
                prefix == STRING_CH_PREFIX_NONE ? 2 : 4);
            goto followup;
        }

        goto end;

    /* 16-bit UCN-4. */
    case 'u':
        (void) s++;

        count = 0;
        cursor_start = s - 2;  /* include '\' */
        while(s < end) {
            if(count == 4) break;

            if(!is_hex(*s)) {
                *bad = true;
                stride = (int) (s - rest->start);
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_from(p, lit), stride, 1),
                    "invalid UCN-4 code character in %s%s constant",
                    "invalid UCN-4 code '%c'",
                    prefix_type, literal_type, *s);
                goto followup;
            }

            res = (res << 0x04) | (hex_val(*s) & 0x0F);
            (void) s++;
            (void) count++;
        }

        stride = (int) (cursor_start - rest->start);
        if(count != 4) {
            *bad = true;
            parser_diag(p, DIAG_ERR,
                span_literal_introspect(p, span_from(p, lit), stride,
                    count + 2 /* include '\u' */),
                "UCN-4 is not complete in %s%s literal",
                "incomplete UCN-4 code '%.*s'",
                prefix_type, literal_type,
                count + 2, cursor_start);
            goto followup;
        }

        if(prefix == STRING_CH_PREFIX_NONE) {
            parser_diag(p, DIAG_WARN,
                span_literal_introspect(p, span_from(p, lit), stride,
                    count + 2),
                "UCN-4 code exceeds 1-byte char width",
                "maybe try using 2-digit hex instead? (e.g. \\xF0)");
            goto followup;
        }

        goto end;

    /* 32-bit UCN-8. */
    case 'U':
        (void) s++;

        count = 0;
        cursor_start = s - 2;  /* include '\' */
        while(s < end) {
            if(count == 8) break;

            if(!is_hex(*s)) {
                *bad = true;
                stride = (int) (s - rest->start);
                parser_diag(p, DIAG_ERR,
                    span_literal_introspect(p, span_from(p, lit), stride, 1),
                    "invalid UCN-8 code character in %s%s constant",
                    "invalid UCN-8 code '%c'",
                    prefix_type, literal_type, *s);
                goto followup;
            }

            res = (res << 0x04) | (hex_val(*s) & 0x0F);
            (void) s++;
            (void) count++;
        }

        stride = (int) (cursor_start - rest->start);
        if(count != 8) {
            *bad = true;
            parser_diag(p, DIAG_ERR,
                span_literal_introspect(p, span_from(p, lit), stride,
                    count + 2 /* include '\u' */),
                "UCN-8 is not complete in %s%s literal",
                "incomplete UCN-8 code '%.*s'",
                prefix_type, literal_type,
                count + 2, cursor_start);
            goto followup;
        }

        if(prefix == STRING_CH_PREFIX_NONE) {
            parser_diag(p, DIAG_WARN,
                span_literal_introspect(p, span_from(p, lit), stride,
                    count + 2),
                "UCN-8 code exceeds 1-byte char width",
                "maybe try using 2-digit hex instead? (e.g. \\xF0)");
            goto followup;
        }

        goto end;

    default: break;
    }

    /* Last thing the escape sequence might be is octal. */
    if(!is_oct(*s)) {
        stride = (int) ((s - 1) - rest->start);  /* include '\' */
        parser_diag(p, DIAG_WARN,
            span_literal_introspect(p, span_from(p, lit), stride, 2),
            "escape sequence ignored",
            "invaild escape sequence '\\%c'", *s);
        res = (uint32_t) (unsigned char) *s;
        goto followup;
    }

    for(int i = 0; i < 3; i++, s++) {
        if(is_oct(*s))
            res = (res << 0x03) | ((uint32_t) (*s - '0') & 0x07);
        else break;
    }

    goto end;

followup:
    parser_diag_followup_tk(p, DIAG_NOTE, lit,
        "part of the %s%s constant", NULL,
        prefix_type, literal_type);

end:
    *start = s;
    return res;
}

/* Parses a string. */
static expr_t *p_lit_str(parser_t *restrict p) {
    int tk = prev(p);
    const token_rest_t *rest = REST(p, tk);
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_from(p, tk));

    /* "Hello " L"World" should produce L"Hello World". */
    string_ch_prefix_t prefix = STRING_CH_PREFIX_NONE;
    int n = 0;
    size_t total_length = 1;  /* with termination character */
    do {
        /* Two '"' character (-2). */
        total_length += rest->loc.length - 2;
        if(rest->start[0] == 'L') {
            prefix = STRING_CH_PREFIX_WIDE;
            total_length--;  /* reduce length for 'L' */
        }

        tk = peek_n(p, n++);
        rest = REST(p, tk);
    } while(TK(p, tk) == TOKEN_STRING);

    /* Allocate memory to store string. */
    int elem_size = (prefix == STRING_CH_PREFIX_WIDE) ?
        sizeof(uint32_t) :
        sizeof(char);
    uint8_t *bytes = arena_calloc(p->ast_arena, total_length, elem_size, 8);
    if(bytes == NULL)
        fatal_error("failed to allocate string buffer in arena");

    /* Now process the string(s). */
    int count = 0;
    bool malformed = false;
    n = 0;
    tk = prev(p);
    rest = REST(p, tk);
    do {
        const char *start, *end;
        string_ch_prefix_t local_prefix =
            string_ch_literal_bounds(p, rest, &start, &end, '"');

        bool bad = false;
        while(start < end) {
            char ch = *start++;
            uint32_t value = (ch == '\\') ?
                decode_escape(p, tk, &start, end, &bad, local_prefix) :
                (uint32_t) (unsigned char) ch;

            if(prefix == STRING_CH_PREFIX_WIDE)
                ((uint32_t *) bytes)[count] = value;
            else
                ((char *) bytes)[count] = (char) (unsigned char) value;

            (void) count++;
        }
        res->span = span_to(p, res->span, tk);

        if(bad) { malformed = true; }

        tk = peek_n(p, n++);
        rest = REST(p, tk);
    } while(TK(p, tk) == TOKEN_STRING);

    /* Consume the string(s). */
    while(--n) (void) advance(p);

    /* Add termination character. */
    if(prefix == STRING_CH_PREFIX_WIDE)
        ((uint32_t *) bytes)[count] = '\0';
    else ((char *) bytes)[count] = '\0';

    res->as.literal.kind = LITERAL_KIND_STRING;
    res->as.literal.span = span_dup(p, res->span);
    res->as.literal.as.str.bytes = bytes;
    res->as.literal.as.str.len = count;
    res->as.literal.as.str.prefix = prefix;
    res->as.literal.as.str.malformed = malformed;
    return res;
}

/* Parses a character. */
static expr_t *p_lit_char(parser_t *restrict p) {
    int chr = prev(p);
    const token_rest_t *rest = REST(p, chr);
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_from(p, chr));

    const char *start, *end;
    string_ch_prefix_t prefix = string_ch_literal_bounds(p, rest, &start,
        &end, '\'');
    res->as.literal.as.ch.prefix = prefix;

    int count = 0;
    bool bad = false;
    uint32_t value = 0;
    while(start < end) {
        char ch = *start++;
        uint32_t walk_with_me_crimson_day = (ch == '\\') ?
            decode_escape(p, chr, &start, end, &bad, prefix) :
            (uint32_t) (unsigned char) ch;

        if(prefix == STRING_CH_PREFIX_NONE)
            value = (value << 0x08) | (walk_with_me_crimson_day & 0xFF);
        else
            value = walk_with_me_crimson_day;

        (void) count++;
    }

    if(count == 0){
        const char *ch_type = (prefix == STRING_CH_PREFIX_WIDE) ? "wide " : "";
        parser_diag_tk(p, DIAG_ERR, chr,
            "%scharacter literal contains no character",
            "emtpy %scharacter constant",
            ch_type, ch_type);
        goto end;
    }


    if(count > 4 && prefix == STRING_CH_PREFIX_NONE) {
        parser_diag_tk(p, DIAG_ERR, chr,
            "multi-character constant literal exceeds 'unsigned int' threshold",
            "char constant with %d characters", count);
        goto end;
    }
    else if(count > 1 && prefix == STRING_CH_PREFIX_NONE) {
        parser_diag_tk(p, DIAG_WARN, chr,
            "multi-character char constant",
            "did you mean to use a string instead?");
    }

    if(count > 1 && prefix == STRING_CH_PREFIX_WIDE) {
        parser_diag_tk(p, DIAG_ERR, chr,
            "wide character constants should not contain multiple characters",
            "maybe use a wide string instead?");
        goto end;
    }

    if(bad) {
        parser_diag_tk(p, DIAG_ERR, chr,
            "character constant has an invalid format or syntax",
            "malformed character constant");
        goto end;
    }

    res->as.literal.kind = LITERAL_KIND_CHAR;
    res->as.literal.span = span_dup(p, res->span);
    res->as.literal.as.ch.malformed = (count == 0) || bad;
    res->as.literal.as.ch.multi = count > 1;
    res->as.literal.as.ch.value = value;

end:
    return res;
}

/* Parses identifier literal. */
static expr_t *p_lit_ident(parser_t *restrict p) {
    int name = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_IDENT, span_from(p, name));
    res->as.ident = extract_src(p, name);
    return res;
}

/* Function call. */
static expr_t *i_call(parser_t *restrict p, expr_t *restrict callee) {
    int lparen = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_CALL, span_dup(p, callee->span));
    res->span = span_to(p, res->span, lparen);
    res->as.call.callee = callee;
    if(match(p, TOKEN_RPAREN)) goto end;

    /* Parse arguments. */
    buffer_t args;
    status_t stat = BUFFER_CREATE(&args, expr_t);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to create buffer for call arguments");

    do {
        if(!start_of_expression(p)) {
            require_expression_diag(p, " call argument", " in function call");
            continue;
        }

        expr_t *arg = parse_assignment_expression(p);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_RPAREN,
                TOKEN_SEMICOLON, (tk_t) 0x00  /* NULL */ });

            continue;
        }

        /* Note: we will be pushing the entire expr_t data instead of just
           'expr_t *'. */
        stat = buffer_add(&args, arg);
        if(!STATUS_ISOK(stat))
            fatal_error("failed to push call arguments to buffer");

        res->span = span_combine(p, res->span, arg->span);
    } while(match(p, TOKEN_COMMA));

    stat = buffer_arena_migrate(&args, p->ast_arena);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to migrate call argument buffer to arena");

    size_t count = 0;
    res->as.call.args = (expr_t *) buffer_retrieve(&args, &count);
    res->n = (int) count;

    if(match(p, TOKEN_RPAREN)) {
        res->span = span_to(p, res->span, prev(p));
        goto end;
    }

    expect_diag(p, "a ')'", "at the end of call expression");
    parser_diag_followup_tk(p, DIAG_NOTE, lparen,
        "for the starting '(' of call expression",
        "missing closing ')'");

end:
    return res;
}

/* Buffer/array index. */
static expr_t *i_index(parser_t *restrict p, expr_t *restrict buff) {
    int lsquare = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_INDEX, span_dup(p, buff->span));
    res->span = span_to(p, res->span, lsquare);
    res->as.index.buffer = buff;

    if(start_of_expression(p)) {
        res->as.index.idx = parse_expression(p);
        res->span = span_to(p, res->span, res->as.index.idx->span);
    } else require_expression_diag(p, "n", " as indicies");

    if(match(p, TOKEN_RSQUARE)) {
        res->span = span_to(p, res->span, prev(p));
        goto end;
    }

    expect_diag(p, "closing ']'", "at the end of index");
    parser_diag_followup_tk(p, DIAG_NOTE, lsquare,
        "for the starting '[' of index",
        "missing closing ']'");

end:
    return res;
}

/* Get a member from a object (and/or object pointer). */
static expr_t *i_member(parser_t *restrict p, expr_t *restrict obj) {
    expr_t *res = create_expr(p, EXPR_KIND_MEMBER, span_dup(p, obj->span));
    int access_tk = prev(p);
    res->as.member.arrow = (TK(p, access_tk) == TOKEN_ARROW);
    res->span = span_to(p, res->span, access_tk);
    res->as.member.obj = obj;

    int ident = expect(p, TOKEN_IDENT, "field name", "for member access");
    if(TK(p, ident) == TOKEN_IDENT) {
        res->as.member.field = extract_src(p, ident);
        res->span = span_to(p, res->span, ident);
    }
    return res;
}

/* Parses comma expression. */
static expr_t *i_comma(parser_t *restrict p, expr_t *restrict lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_COMMA, span_dup(p, lhs->span));
    int comma = prev(p);
    res->span = span_to(p, res->span, comma);
    res->as.comma.lhs = lhs;

    if(start_of_expression(p)) {
        expr_t *rhs = pratt_driver(p, get_rule(TK(p, comma))->prec + 1);
        res->span = span_combine(p, res->span, rhs->span);
        res->as.comma.rhs = rhs;
        goto end;
    }

    require_expression_diag(p, "n", " after ',' operator");

end:
    return res;
}

/* Parses ternary conditional ? : operator. */
static expr_t *i_conditional(parser_t *restrict p, expr_t *restrict cond) {
    expr_t *res = create_expr(p, EXPR_KIND_COND, span_dup(p, cond->span));
    int question = prev(p);
    res->span = span_to(p, res->span, question);
    res->as.conditional.cond = cond;

    /* Expression after '?'. */
    if(!start_of_expression(p)) {
        require_expression_diag(p, "n", " after '?'");
        goto end;
    }
    expr_t *then = parse_expression(p);
    res->span = span_combine(p, res->span, then->span);

    (void) expect(p, TOKEN_COLON, "':'", "in conditional expression");
    /* C grammar strictly requires this to be a conditional expression. */
    if(!start_of_expression(p)) {
        require_expression_diag(p, " conditional", " after ':'");
        goto end;
    }
    expr_t *otherwise = pratt_driver(p, PREC_COND);
    res->span = span_combine(p, res->span, otherwise->span);

    res->as.conditional.then = then;
    res->as.conditional.otherwise = otherwise;

end:
    return res;
}

/* Parse binary operator. */
static expr_t *i_binary(parser_t *restrict p, expr_t *restrict lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_BINARY, span_dup(p, lhs->span));
    int op = prev(p);
    res->span = span_to(p, res->span, op);
    res->as.binary.lhs = lhs;

    tk_t op_type = TK(p, op);
    switch(op_type) {
    case TOKEN_PLUS:     res->as.binary.kind = BINARY_KIND_ADD; break;
    case TOKEN_MINUS:    res->as.binary.kind = BINARY_KIND_SUB; break;
    case TOKEN_PERCENT:  res->as.binary.kind = BINARY_KIND_MOD; break;
    case TOKEN_SHL:      res->as.binary.kind = BINARY_KIND_SHL; break;
    case TOKEN_SLASH:    res->as.binary.kind = BINARY_KIND_DIV; break;
    case TOKEN_ASTERISK: res->as.binary.kind = BINARY_KIND_MUL; break;
    case TOKEN_SHR:      res->as.binary.kind = BINARY_KIND_SHR; break;
    case TOKEN_LT:       res->as.binary.kind = BINARY_KIND_LT; break;
    case TOKEN_GT:       res->as.binary.kind = BINARY_KIND_GT; break;
    case TOKEN_LE:       res->as.binary.kind = BINARY_KIND_LE; break;
    case TOKEN_GE:       res->as.binary.kind = BINARY_KIND_GE; break;
    case TOKEN_EQ:       res->as.binary.kind = BINARY_KIND_EQ; break;
    case TOKEN_NE:       res->as.binary.kind = BINARY_KIND_NE; break;
    case TOKEN_AND:      res->as.binary.kind = BINARY_KIND_BITAND; break;
    case TOKEN_OR:       res->as.binary.kind = BINARY_KIND_BITOR; break;
    case TOKEN_XOR:      res->as.binary.kind = BINARY_KIND_BITXOR; break;
    case TOKEN_LOGAND:   res->as.binary.kind = BINARY_KIND_LOGAND; break;
    case TOKEN_LOGOR:    res->as.binary.kind = BINARY_KIND_LOGOR; break;
    default: break;
    }

    if(start_of_expression(p)) {
        expr_t *rhs = pratt_driver(p, get_rule(op_type)->prec + 1);
        res->span = span_combine(p, res->span, rhs->span);
        res->as.binary.rhs = rhs;
        goto end;
    }

    const token_rest_t *rest = REST(p, op);
    char message[32];  /* 32 should be more than enough. */
    snprintf(message, 32, " after binary operator '%.*s'",
        rest->loc.length, rest->start);
    require_expression_diag(p, " RHS", message);

end:
    return res;
}

/* Parse postfix operation (++, --). */
static expr_t *i_postfix(parser_t *restrict p, expr_t *restrict subject) {
    expr_t *res = create_expr(p, EXPR_KIND_POST_INC,
        span_dup(p, subject->span));
    res->as.inner = subject;

    int postfix = prev(p);
    switch(TK(p, postfix)) {
    case TOKEN_INC: res->kind = EXPR_KIND_POST_INC; break;
    case TOKEN_DEC: res->kind = EXPR_KIND_POST_DEC; break;
    default: res->kind = EXPR_KIND_NONE; break;
    }
    res->span = span_to(p, res->span, postfix);
    return res;
}

/* Parse assignment expressions. */
static expr_t *i_assign(parser_t *restrict p, expr_t *lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_ASSIGN, span_dup(p, lhs->span));
    int op = prev(p);
    res->span = span_to(p, res->span, op);
    res->as.assign.lhs = lhs;

    tk_t op_type = TK(p, prev(p));
    switch(op_type) {
    case TOKEN_ASGN:    res->as.assign.kind = ASSIGN_KIND_ASGN; break;
    case TOKEN_ADDASGN: res->as.assign.kind = ASSIGN_KIND_ADD; break;
    case TOKEN_SUBASGN: res->as.assign.kind = ASSIGN_KIND_SUB; break;
    case TOKEN_MULASGN: res->as.assign.kind = ASSIGN_KIND_MUL; break;
    case TOKEN_DIVASGN: res->as.assign.kind = ASSIGN_KIND_DIV; break;
    case TOKEN_MODASGN: res->as.assign.kind = ASSIGN_KIND_MOD; break;
    case TOKEN_SHLASGN: res->as.assign.kind = ASSIGN_KIND_SHL; break;
    case TOKEN_SHRASGN: res->as.assign.kind = ASSIGN_KIND_SHR; break;
    case TOKEN_ANDASGN: res->as.assign.kind = ASSIGN_KIND_AND; break;
    case TOKEN_XORASGN: res->as.assign.kind = ASSIGN_KIND_XOR; break;
    case TOKEN_ORASGN:  res->as.assign.kind = ASSIGN_KIND_OR; break;
    default: res->as.assign.kind = ASSIGN_KIND_NONE; break;
    }

    /* Assignment expressions should have right-hand associativity. E.g.
       a = b = c = d should be
       (a = (b = (c = d))).
       precedence + 1 -> left hand side associativity.
       same or lower precedence -> right hand side associativity. */
    /* No need to go lower precedence here. There shouldn't be any comma
       expression. */
    if(!start_of_expression(p)) {
        const token_rest_t *rest = REST(p, op);
        char msg[16];  /* 16 bytes should be enough */
        snprintf(msg, 16, " after '%.*s'", rest->loc.length, rest->start);
        require_expression_diag(p, "n assignment", msg);
        goto end;
    }

    expr_t *rhs = pratt_driver(p, get_rule(op_type)->prec);
    if(rhs == NULL) goto end;
    res->span = span_combine(p, res->span, rhs->span);
    res->as.assign.rhs = rhs;

end:
    return res;
}

/* The Vaughan Pratt parsing driver. Parses a portion of expression based on
   the precedence. */
static expr_t *pratt_driver(parser_t *restrict p, prec_t precedence) {
    expr_t *lhs = NULL;

    int tk = peek(p);
    prefix_fn prefix = get_rule(TK(p, tk))->prefix;
    if(!prefix) {
        const token_rest_t *rest = REST(p, tk);
        parser_diag_tk(p, DIAG_ERR, tk,
            "'%.*s' is not a start of a valid expression",
            "expected an expression here",
            rest->loc.length, rest->start);
        /* Help based on current token heuristics. */
        expected_expression_help(p, tk);

        /* There might be unparsed expression later on, panic to let the caller
           know. */
        panic(p);
        goto out;
    }

    (void) advance(p);  /* Consume the token which starts the expression. */
    lhs = prefix(p);
    /* Parse infix operators. */
    parse_rule_t *rule;
    while(precedence <= (rule = get_rule(TK(p, peek(p))))->prec) {
        tk = advance(p);

        infix_fn infix = rule->infix;
        if(!infix) {
            fatal_error("invalid infix precedence or callback, otherwise"
                               "this wasn't supposed to happen, abort.");
        }
        lhs = infix(p, lhs);
    }

out:
    return lhs;
}

/* Parses an expression. */
static expr_t *parse_expression(parser_t *restrict p) {
    return pratt_driver(p, PREC_COMMA);
}

/* Parses expression with assignment precedence. */
static expr_t *parse_assignment_expression(parser_t *restrict p) {
    return pratt_driver(p, PREC_ASGN);
}

/* Parses expression with conditional precedence. */
static expr_t *parse_constant_expression(parser_t *restrict p) {
    return pratt_driver(p, PREC_COND);
}



/* Parse parameters of a standard function declaration. Buffer is not
   migrated to arena. */
static void parse_parameter_declarations(
    parser_t *restrict p, buffer_t *restrict param_buff
) {
    bool got_variadic = false;
    bool any_type_specifier = false;  /* atleast one type specifier */
    bool cur_param_type_specifier = false;  /* type spec. for current param */
    int prev_variadic_param_tk = -1;
    int params_after_var_span = -1;
    int no_of_params_after_variadic = 0;
    decl_spec_t spec = { 0 };
    parameter_t param = { 0 };
    status_t stat = STATUS_OK;

    /* No parameters. */
    if(check(p, TOKEN_RPAREN) || is_at_end(p)) goto end;

parse_single_param:  /* equivalent of do {} while(!check(p, TOKEN_RPAREN)); */
    param = (parameter_t) { 0 };
    cur_param_type_specifier = false;

    /* If we encounter a variadic (...) parameter. */
    if(match(p, TOKEN_ELLIPSIS)) {
        if(param_buff->count == 0) {
            parser_diag_tk(p, DIAG_ERR, prev(p),
                "variable arguments must be preceded by at least one named "
                "parameter",
                "enter a named parameter here instead");

            goto comma;  /* continue */
        }

        if(got_variadic) {
            parser_diag_tk(p, DIAG_ERR, prev(p),
                "attempt to use multiple variadic parameters in one "
                "function",
                "remove this variadic parameter");

            parser_diag_followup_tk(p, DIAG_NOTE, prev_variadic_param_tk,
                "previous declaration of variadic parameter",
                "declared here");

            goto comma;  /* continue */
        }

        /* The final parameter in a fn is variadic. */
        got_variadic = true;
        prev_variadic_param_tk = prev(p);
        param.kind = PARAM_KIND_VARIADIC;
        param.span = span_from(p, prev_variadic_param_tk);

        stat = buffer_add(param_buff, &param);
        if(!STATUS_ISOK(stat))
            fatal_error("failed to push variadic parameter to buffer");

        goto comma;  /* continue */
    }

    /* Ordinary parameters. */
    param.kind = PARAM_KIND_DECL;
    int tk = peek(p);
    /* Parse new decl spec. */
    if(start_of_type_name(p, tk)) {
        parse_decl_spec(p, &spec, false, false);
        param.span = span_dup(p, spec.span);
        any_type_specifier = true;
        cur_param_type_specifier = true;
    }
    /* Material C supports multi-parameter declaration under single type
       specifier. E.g. int some_func(int a, b, c) {}. */
    else if(p->std != STD_MC27 || !any_type_specifier) {
        parser_diag_tk(p, DIAG_ERR, tk,
            "no type specifier in parameter declaration",
            "expected %sa parameter type specifier here",
            p->std == STD_MC27 ? "at least " : "");

        /* Discard this parameter. Move on. */
        panic(p);
        goto sync_and_continue;
    }
    /* Otherwise use previous type spec. */
    else param.span = span_from(p, tk);

    param.decl_spec = spec;
    /* In MatC, direct declarators cannot be abstract if no type specifier
       provided for the parameter. */
    bool need_parameter_name = (p->std == STD_MC27 &&
        !cur_param_type_specifier);
    param.declarator = parse_declarator(p, !need_parameter_name);
    param.name = get_declarator_name(param.declarator);
    if(need_parameter_name && param.name == NULL) {
        int tk = peek(p);
        const token_rest_t *const rest = REST(p, tk);
        parser_diag_tk(p, DIAG_ERR, tk,
            "expected a parameter name (or declarator with identifier), "
            "got '%.*s' instead",
            "add a parameter name (or declarator) here",
            rest->loc.length, rest->start);
    }
    else if(param.declarator->span > 0)
        param.span = span_combine(p, param.span, param.declarator->span);

    if(p->std == STD_MC27 && match(p, TOKEN_ASGN)) {
        if(!check(p, TOKEN_LBRACE) && !start_of_expression(p)) {
            int tk = peek(p);
            const token_rest_t *const rest = REST(p, tk);
            parser_diag_tk(p, DIAG_ERR, tk,
                "expected a parameter initializer after '=', got '%s' instead",
                "required a an expression or an { initializer-list } here",
                rest->loc.length, rest->start);

            /* NO need to discard the parameter, the parameter declaration
               was successful. */
            skip_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_RPAREN,
                TOKEN_SEMICOLON, (tk_t) 0x00  /* NULL */});
            goto push;
        }

        initializer_t *init = ARENA_NEW(p->ast_arena, initializer_t);
        if(init == NULL) {
            fatal_error("failed to allocate initializer structure for"
                               "parameter intializer");
        }
        parse_initializer(p, init);
        if(FAILED_CONSTRUCT(p)) goto sync_and_continue;

        param.intializer = init;
        param.span = span_combine(p, param.span, init->span);
    }

push:
    /* If we already parsed a variadic parameter before. */
    if(got_variadic) {
        params_after_var_span = (params_after_var_span < 0) ?
            span_dup(p, param.span) :
            span_combine(p, params_after_var_span, param.span);

        no_of_params_after_variadic++;
        goto comma;  /* continue */
    }

    /* Push parameter to the list. */
    stat = buffer_add(param_buff, &param);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to push parameter to buffer");

    goto comma;

sync_and_continue:
    /* Synchronize in-case of mis-constructs. */
    synchronize_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_RPAREN,
        TOKEN_SEMICOLON, (tk_t) 0x00  /* NULL */});

comma:
    bool comma = match(p, TOKEN_COMMA);
    bool rparen = check(p, TOKEN_RPAREN);

    if(comma && rparen) {
        parser_diag_tk(p, p->std == STD_MC27 ? DIAG_WARN : DIAG_ERR, prev(p),
            "extra ',' at the end of parameter declaration",
            "remove ',' or add another parameter");
    }
    else if(comma && !rparen) goto parse_single_param;

end:
    if(no_of_params_after_variadic > 0) {
        parser_diag(p, DIAG_WARN, params_after_var_span,
            "%s after variadic parameter will be ignored",
            "maybe declare %s before the variadic parameter?",
            no_of_params_after_variadic == 1 ?
                "the parameter" :
                "these parameters",
                no_of_params_after_variadic > 1 ? "them" : "it");
        /* Followup for variadic parameter location. */
        parser_diag_followup_tk(p, DIAG_NOTE, prev_variadic_param_tk,
            "location of variadic parameter declaration",
            "declared here");
    }
}

/* Parse K&R style parameter declaration. */
static void parse_kr_parameter_declarations(
    parser_t *restrict p,
    buffer_t *restrict old_style_buff
) {
    decl_spec_t spec = { 0 };
    while(!check(p, TOKEN_LBRACE)) {
        bool use_decl_spec_span = parse_decl_spec(p, &spec, false, false);
        if(!use_decl_spec_span) {
            parser_diag_tk(p, DIAG_ERR, peek(p),
                "no type specifier in parameter declaration",
                "expected at least a type specifier here");
        }

        do {
            parameter_t param = { .kind = PARAM_KIND_DECL };
            if(!start_of_declarator(p, peek(p), false))
                expect_diag(p, "a declarator", "in K&R parameter declaration");
            else param.declarator = parse_declarator(p, false);

            if(use_decl_spec_span) {
                param.span = span_combine(p, spec.span, param.declarator->span);
                use_decl_spec_span = false;
            } else param.span = span_dup(p, param.declarator->span);

            param.decl_spec = spec;
            param.name = get_declarator_name(param.declarator);

            /* Push parameter to the list. */
            status_t stat = buffer_add(old_style_buff, &param);
            if(!STATUS_ISOK(stat)) {
                fatal_error("failed to push K&R parameter declaration "
                                   "to buffer");
            }
        } while(match(p, TOKEN_COMMA));

        /* We expect a semicolon. */
        if(!match(p, TOKEN_SEMICOLON)) {
            parser_diag_tk(p, DIAG_ERR, peek(p),
                "expected a ';' at the end of K&R parameter declaration",
                "required a ';'");
        }
    }
}

/* Parse K&R function parameter identifiers, e.g. int foo(ident1, ident2); */
static void parse_kr_parameter_identifiers(
    parser_t *restrict p,
    buffer_t *restrict param_buff
) {
    do {
        if(!check(p, TOKEN_IDENT)) {
            parser_diag_tk(p, DIAG_ERR, peek(p),
                "expected a parameter name in K&R function definition",
                "required an identifier here");

            /* Synchronize to next parameter name. */
            skip_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_RPAREN,
                TOKEN_SEMICOLON, 0x00  /* NULL */ });
            continue;
        }

        int name_tk = advance(p);
        parameter_t param = {
            .kind = PARAM_KIND_KR_IDENT,
            .name = extract_src(p, name_tk),
            .span = span_from(p, name_tk)
        };

        status_t stat = buffer_add(param_buff, &param);
        if(!STATUS_ISOK(stat))
            fatal_error("could not push K&R parameter name to buffer");
    } while(match(p, TOKEN_COMMA) && !check(p, TOKEN_RPAREN));
}

/* Parses an enum tag. */
static void parse_enum_spec(parser_t *restrict p, tag_spec_t *restrict tag) {
    tag->kind = TAG_KIND_ENUM;
    tag->span = span_from(p, advance(p));  /* 'enum' keyword */

    if(check(p, TOKEN_IDENT)) {
        int tok_idx = advance(p);
        tag->name = extract_src(p, tok_idx);
        tag->has_name = true;
        tag->span = span_to(p, tag->span, tok_idx);
    }

    if(!match(p, TOKEN_LBRACE)) {
        if(!tag->has_name) {
            parser_diag_tk(p, DIAG_ERR, peek(p),
                "anonymous enum must have members",
                "start adding members here, e.g. { ENUM_MEMBERS }");
        }

        goto end;
    }

    buffer_t items = { 0 };
    status_t stat = BUFFER_CREATE(&items, enum_item_t);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to create buffer to store enumerators");

    while(!check(p, TOKEN_RBRACE) && !is_at_end(p)) {
        enum_item_t item = { 0 };
        if(match(p, TOKEN_IDENT)) {
            int ident = prev(p);
            item.name = extract_src(p, ident);
            item.span = span_from(p, ident);
        } else {
            expect_diag(p, "an identifier", "as enumaration constant");

            /* Skip to next identifier. */
            skip_until(p, false, (tk_t []) { TOKEN_IDENT, TOKEN_RBRACE,
                0x00  /* NULL */ });
            continue;
        }

        bool asgn = match(p, TOKEN_ASGN);
        /* Override parse_constant_expression() "expected expression" error. */
        if(asgn && !start_of_expression(p)) {
            require_expression_diag(p, " constant",
                " for enumerator assignemnt");
        }
        else if(asgn) {
            item.value = parse_constant_expression(p);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_IDENT,
                    TOKEN_RBRACE, 0x00  /* NULL */ });
                continue;
            } else item.span = span_combine(p, item.span, item.value->span);
        }

        stat = buffer_add(&items, &item);
        if(!STATUS_ISOK(stat))
            fatal_error("failed to push enumerator to buffer");

        /* Final comma at the end is perfectly valid syntax. */
        if(!match(p, TOKEN_COMMA) && !check(p, TOKEN_RBRACE)) {
            expect_diag(p, "','", "after an enumerator");
            parser_diag_followup(p, DIAG_NOTE, item.span,
                "for this enumeration",
                "notice missing ','");
            break;
        }
    }

    int last = expect(p, TOKEN_RBRACE, "'}'", "at the end of enum");
    if(TK(p, last) == TOKEN_RBRACE)
        tag->span = span_to(p, tag->span, last);

    /* Migrate to arena. */
    stat = buffer_arena_migrate(&items, p->ast_arena);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to migrate enumerator buffer to arena");

    size_t count = 0;
    tag->items = buffer_retrieve(&items, &count);
    tag->nitems = (unsigned int) count;
    tag->complete = true;

    if(items.count == 0) {
        parser_diag(p, DIAG_ERR, tag->span,
            "empty enumerators are invalid",
            "start adding members here, e.g. { ENUM_MEMBERS }");
    }

end:
    return;
}

/* Parses a structure or union. */
static void parse_struct_or_union_spec(
    parser_t *restrict p, tag_spec_t *restrict tag
) {
    int key = advance(p);  /* 'struct'/'union' keyword */
    tag->kind = (TK(p, key) == TOKEN_STRUCT) ? TAG_KIND_STRUCT : TAG_KIND_UNION;
    const char *kind = (TK(p, key) == TOKEN_STRUCT ? "struct" : "union");
    tag->span = span_from(p, key);

    if(match(p, TOKEN_IDENT)) {
        int ident = prev(p);
        tag->name = extract_src(p, ident);
        tag->has_name = true;
        tag->span = span_to(p, tag->span, ident);
    }

    if(!match(p, TOKEN_LBRACE)) {
        if(!tag->has_name) {
            int tk = peek(p);
            const token_rest_t *rest = REST(p, tk);
            parser_diag_tk(p, DIAG_ERR, tk,
                "anonymous %s must have members/fields",
                "expected '{' after '%.*s'",
                kind, rest->loc.length, rest->start);
        }

        goto end;
    }

    buffer_t items = { 0 };
    status_t stat = BUFFER_CREATE(&items, struct_union_field_t);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to create buffer to store %s members", kind);

    bool semi = false;
    while(!check(p, TOKEN_RBRACE) && !is_at_end(p)) {
        decl_spec_t spec = { 0 };
        bool any_spec_found = parse_decl_spec(p, &spec, false, false);
        if(
            !any_spec_found &&
            !check(p, TOKEN_SEMICOLON) &&
            !check(p, TOKEN_RBRACE)
        ) {
            int cur = peek(p);
            const token_rest_t *rest = REST(p, cur);
            parser_diag_tk(p, DIAG_ERR, cur,
                "expected start of a member declaration, got '%.*s' instead",
                "add declaration specifier followed by declarator here",
                rest->loc.length, rest->start);

            /* Skip to next member declaration. */
            goto field_skip;
        }

        if(match(p, TOKEN_SEMICOLON)) {
            if(any_spec_found) {
                parser_diag_tk(p, DIAG_WARN, prev(p),
                    "%s member declaration does not declare anything",
                    "add a declarator, e.g. identifiers or pointers maybe?",
                    kind);
            } else {
                parser_diag_tk(p, DIAG_WARN, prev(p),
                    "%s has extra ';'", "extra ';' here", kind);
            }

            /* No need to push the declaration. */
            continue;
        }

        while(!check(p, TOKEN_SEMICOLON) && !is_at_end(p)) {
            struct_union_field_t field = { 0 };
            field.spec = spec;
            field.span = span_dup(p, spec.span);

            if(!check(p, TOKEN_COLON)) {
                field.declarator = parse_declarator(p, false);
                if(field.declarator != NULL) {
                    field.span = span_combine(p, field.span,
                        field.declarator->span);
                }
            }

            bool colon = match(p, TOKEN_COLON);
            /* Override "expected expression" error from
               parse_constant_expression() call. */
            if(colon && !start_of_expression(p)) {
                require_expression_diag(p, " constant",
                    " for struct member bit-width");
            }
            else if(colon) {
                field.bit_width = parse_constant_expression(p);
                if(FAILED_CONSTRUCT(p)) goto field_skip;
                if(field.bit_width) {
                    field.span = span_combine(p, field.span,
                        field.bit_width->span);
                }
            }

            stat = buffer_add(&items, &field);
            if(!STATUS_ISOK(stat)) {
                fatal_error("failed to push %s field item to buffer",
                    kind);
            }

            bool comma = match(p, TOKEN_COMMA);
            semi = check(p, TOKEN_SEMICOLON);
            if(comma && semi) {
                parser_diag_tk(p, DIAG_ERR, peek(p),
                    "expected a declarator before ';'",
                    "need declarator here");
            }
            else if(!comma) break;
        }

        semi = match(p, TOKEN_SEMICOLON);
        bool rbrace = check(p, TOKEN_RBRACE);
        if(!semi && !rbrace) {
            char msg[24];  /* 24 should be enough */
            snprintf(msg, 24, "after %s field", kind);
            expect_diag(p, "a ';'", msg);
        }
        else if(!semi && rbrace && items.count > 0) {
            parser_diag_tk(p, DIAG_WARN, peek(p),
                "it is nice to have a ';' at the end of %s final member "
                "declaration",
                "insert a ';' here",
                kind);
            parser_diag_followup(p, DIAG_NOTE,
                BUFFER_BACK(&items, struct_union_field_t)->span,
                "%s final member is declared here",
                "notice missing ';'", kind);
        }
        else if(semi) tag->span = span_to(p, tag->span, prev(p));

        continue;

field_skip:
        /* Skips to next declaration specifier. */
        skip_until(p, false, (tk_t []) { TOKEN_SEMICOLON, TOKEN_RBRACE,
            0x00  /* NULL */ });
    }

    int last = expect(p, TOKEN_RBRACE, "'}'",
        (tag->kind == TAG_KIND_STRUCT) ?
        "at the end of struct" :
        "at the end of union");
    tag->span = span_to(p, tag->span, last);
    /* Now the struct/union is complete. */
    tag->complete = true;

    /* Migrate to arena. */
    stat = buffer_arena_migrate(&items, p->ast_arena);
    if(!STATUS_ISOK(stat)) {
        fatal_error("failed to migrate %s member buffer to arena",
            kind);
    }

    size_t count = 0;
    tag->items = buffer_retrieve(&items, &count);
    tag->nitems = (unsigned int) count;

    if(tag->complete && items.count == 0) {
        parser_diag(p, DIAG_ERR, tag->span,
            "empty %s with no members is invalid",
            "memberless %s", kind, kind);
    }

end:
    return;
}

/* Parse declaration specifiers. */
/* Returns true if we parsed atleast one specifier.*/
static char *tag_names[] = { "struct", "union", "enum" };
static bool parse_decl_spec(
    parser_t *restrict p, decl_spec_t *restrict spec,
    bool allow_storage, bool allow_fn
) {
    bool any = false;

    /* Init. */
    memset(spec, 0, sizeof(*spec));
    spec->span = span_from(p, peek(p));

    int tok = 0;
    tk_t kind = TOKEN_FOOBAR;
    const token_rest_t *rest = NULL;

spec_loop:  /* while(!is_at_end(p)) { <body> } */
    if(is_at_end(p)) goto end;

    tok = peek(p);
    kind = TK(p, tok);
    rest = REST(p, tok);

    /* For storage types such as static, extern etc. */
    if(allow_storage && is_storage_class(kind)) {
        tok = advance(p);
        storage_class_t bit = storage_class_bit(kind);
        if(!(spec->storage & bit)) {
            spec->storage |= bit;
            spec->span = span_to(p, spec->span, tok);
            goto spec_loop;  /* continue */
        }

        parser_diag_tk(p, DIAG_ERR, tok,
            "redundant storage class '%.*s'",
            "duplicate storage class here, remove this",
            rest->loc.length, rest->start);
    }

    /* Function specifiers such as inline. */
    else if(allow_fn && is_func_spec(kind)) {
        tok = advance(p);
        func_spec_t bit = func_spec_bit(kind);
        if(!(spec->func_spec & bit)) {
            spec->func_spec |= bit;
            spec->span = span_to(p, spec->span, tok);
            goto spec_loop;  /* continue */
        }

        parser_diag_tk(p, DIAG_ERR, tok,
            "redundant function specifier '%.*s'",
            "duplicate specifier here, remove this",
            rest->loc.length, rest->start);
    }

    /* Type qualifers such as const, volatile etc. */
    else if(is_type_qual(kind)) {
        tok = advance(p);
        type_quals_t bit = type_qual_bit(kind);
        if(!(spec->type_quals & bit)) {
            spec->type_quals |= bit;
            spec->span = span_to(p, spec->span, tok);
            goto spec_loop;  /* continue */
        }

        parser_diag_tk(p, DIAG_ERR, tok,
            "redundant type qualifier '%.*s'",
            "duplicate qualifier here, remove this",
            rest->loc.length, rest->start);
    }

    /* Builtin types: int, char, short etc. */
    else if(is_builtin_type(kind)) {
        tok = advance(p);
        types_t bit = types_bit(kind);
        if(kind == TOKEN_LONG && spec->types & TYPE_LONGLONG) {
            parser_diag_tk(p, DIAG_ERR, tok,
                "'long long long' is too long for Material C",
                "remove extra 'long'");
            goto spec_loop;  /* continue */
        }

        if(kind != TOKEN_LONG && spec->types & bit) {
            parser_diag_tk(p, DIAG_ERR, tok,
                "redundant built-in type specifier '%.*s'",
                "duplicate built-in type here, remove this",
                rest->loc.length, rest->start);
            goto spec_loop;  /* continue */
        }

        if(kind == TOKEN_LONG && spec->types & TYPE_LONG) {
            spec->types &= ~TYPE_LONG;
            spec->types |= TYPE_LONGLONG;
        }
        else spec->types |= bit;

        spec->span = span_to(p, spec->span, tok);
    }

    /* Tags. */
    else if(
        kind == TOKEN_UNION ||
        kind == TOKEN_STRUCT ||
        kind == TOKEN_ENUM
    ) {
        tag_spec_t dummy_tag_spec = { 0 };
        tag_spec_t *tspec = &spec->tag_spec;

        /* We already got a tag type, can't have more. */
        if(spec->tag_spec.kind != TAG_KIND_NONE) {
            parser_diag_tk(p, DIAG_ERR, tok,
                "multiple tags in a single declaration specifier",
                "redundant tag '%.*s' here",
                rest->loc.length, rest->start);

            /* note: previous tag */
            const char *tag_name = spec->tag_spec.name;
            parser_diag_followup(p, DIAG_NOTE, spec->tag_spec.span,
                "tag '%s %s' is previously specified",
                "specified here",
                tag_names[spec->tag_spec.kind - 1],
                tag_name != NULL ? tag_name : "<anonymous>");

            tspec = &dummy_tag_spec;

            /* No continue, consume the tag spec as dummy. */
        }

        if(kind == TOKEN_ENUM) parse_enum_spec(p, tspec);
        else parse_struct_or_union_spec(p, tspec);

        /* Update span only when we parsed a new spec. */
        if(tspec == &spec->tag_spec)
            spec->span = span_combine(p, spec->span, spec->tag_spec.span);
    }

    /* <typedef-ident> x; */
    else if(is_typedef_name(p, tok)) {
        tok = advance(p);
        if(spec->tdef_name != NULL) {
            parser_diag_tk(p, DIAG_ERR, tok,
                "redundant type specifier '%.*s', previously used '%s'",
                "duplicate type here, remove this",
                rest->loc.length, rest->start, spec->tdef_name);
            goto spec_loop;  /* continue */
        }

        spec->tdef_name = extract_src(p, tok);
        spec->span = span_to(p, spec->span, tok);
    } else goto end;

    any = true;
    goto spec_loop;

end:
    return any;
}

/* Parse pointers in a declarator with type qualifiers. */
static pointer_t *parse_pointer(parser_t *restrict p) {
    pointer_t *head = NULL, *tail = NULL;
    while(match(p, TOKEN_ASTERISK)) {
        pointer_t *ptr = ARENA_NEW(p->ast_arena, pointer_t);
        if (!ptr) {
            fatal_error("could not create pointer_t struct, failed to "
                               "parse pointers");
        }

        ptr->span = span_from(p, prev(p));
        /* Pointers can have type qualifiers. */
        int tk = peek(p);
        tk_t kind = TK(p, tk);
        while(is_type_qual(kind)) {
            type_quals_t bit = type_qual_bit(kind);
            if(ptr->quals & bit) {
                const token_rest_t *rest = REST(p, tk);
                parser_diag_tk(p, DIAG_ERR, tk,
                    "redundant pointer type qualifier '%.*s'",
                    "duplicate qualifier here, remove this",
                    rest->loc.length, rest->start);

                advance(p);
                continue;
            }

            ptr->quals |= type_qual_bit(kind);
            ptr->span = span_to(p, ptr->span, advance(p));
            kind = TK(p, peek(p));
        }

        if(tail) { tail->next = ptr; tail = ptr; }
        /* Initialize linked list. */
        else { head = ptr, tail = ptr; }
    }

    return head;
}

/* Wrapper to construct a reversed linked list of direct declarators. */
static direct_declarator_t *wrap_direct_declarator(
    parser_t *restrict p, direct_declarator_t *restrict base,
    direct_declarator_kind_t kind,
    int first
) {
    direct_declarator_t *dd = ARENA_NEW(p->ast_arena, direct_declarator_t);
    if(dd == NULL) {
        fatal_error("could not create direct_declarator_t struct, "
                           "failed to parse direct declarator");
    }

    memset(dd, 0, sizeof(*dd));
    dd->kind = kind;
    dd->base = base;
    dd->span = (first < 0) ? nospan : span_from(p, first);
    return dd;
}

/* Parse direct (abstract) declarator. */
static direct_declarator_t *parse_direct_declarator(
    parser_t *restrict p,
    bool is_daddy  /* parse DD as Direct Abstract Declarator (DAD :3) */
) {
    direct_declarator_t *res = NULL;

    /* Just a single identifier, e.g. int x; */
    if(check(p, TOKEN_IDENT)) {
        int ident = advance(p);
        res = wrap_direct_declarator(p, NULL, DD_KIND_IDENT, ident);
        res->as.ident = extract_src(p, ident);
    }
    /* DD like int (*x)(int, int) or float (*x)[10]. */
    else if(match(p, TOKEN_LPAREN)) {
        int lparen = prev(p);
        res = wrap_direct_declarator(p, NULL, DD_KIND_PAREN, lparen);
        if(!start_of_declarator(p, peek(p), is_daddy)) {
            expect_diag(p, "a declarator",
                is_daddy ?
                "after '(' in direct abstract declarator" :
                "after '(' in direct declarator");
        }
        else res->as.paren = parse_declarator(p, is_daddy);

        int right = expect(p, TOKEN_RPAREN, "closing ')'",
            is_daddy ?
            "in direct abstract declarator" :
            "in direct declarator");
        /* Location followup. */
        if(TK(p, right) != TOKEN_RPAREN) {
            parser_diag_followup_tk(p, DIAG_NOTE, lparen,
                "for the starting '(' of direct %sdeclarator",
                "missing closing ')'",
                is_daddy ? "abstract " : "");
        }

        res->span = span_to(p, res->span, right);
    }
    /* Parameter types might not have any direct declarator at all, e.g.
       int some_func(int *); aka direct abstract declarator. */
    else if(is_daddy)
        res = wrap_direct_declarator(p, NULL, DD_KIND_EMPTY, -1);
    else goto end;

    /* DD can be chained. E.g. int (*fp)[10][const *] has three DDs, 1st one
       (*fp), second one [10] and finally [const *] being the third one. */
    /* DD is chained in a reversed linked list. */
dd_loop:  /* while(true) {  }, but much cleaner with gotos. */
    /* Arrays. */
    if(match(p, TOKEN_LSQUARE)) {
        int left = prev(p);
        res = wrap_direct_declarator(p, res, DD_KIND_ARRAY, left);

        /* Pre static. */
        if(match(p, TOKEN_STATIC)) res->as.array.has_static = true;
        /* Parse type qualifiers. */
        res->as.array.quals = parse_type_quals(p);
        /* Post static. */
        if(match(p, TOKEN_STATIC)) {
            if(!res->as.array.has_static)
                res->as.array.has_static = true;
            else {
                parser_diag_tk(p, DIAG_ERR, prev(p),
                    "redundant 'static' in array size",
                    "remove duplicate 'static' here");
            }
        }
        /* Match asterisk denoting VLA.  */
        if(match(p, TOKEN_ASTERISK)) res->as.array.has_vla = true;
        /* Or, it's a size expression. */
        else if(!check(p, TOKEN_RSQUARE)) {
            expr_t *expr = parse_assignment_expression(p);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_RSQUARE,
                    TOKEN_SEMICOLON, 0x00  /* NULL */ });
            } else {
                res->as.array.size = expr;
                res->span = span_combine(p, res->span, expr->span);
            }
        }

        int right = expect(p, TOKEN_RSQUARE, "closing ']'",
            is_daddy ?
            "at the end of direct abstract declarator" :
            "at the end of direct declarator");
        if(TK(p, right) != TOKEN_RSQUARE) {
            parser_diag_followup_tk(p, DIAG_NOTE, left,
                "for the starting '[' of direct %sdeclarator",
                "missing closing ')'",
                is_daddy ? "abstract " : "");
        }
        else res->span = span_to(p, res->span, right);
    }
    /* Function. */
    else if(match(p, TOKEN_LPAREN)) {
        int left = prev(p);
        res = wrap_direct_declarator(p, res, DD_KIND_FUNC, left);

        /* Initialize parameter list. */
        buffer_t params = { 0 };
        status_t stat = BUFFER_CREATE(&params, parameter_t);
        if(!STATUS_ISOK(stat)) {
            fatal_error("could not create buffer to store "
                "parameters");
        }

        /* Standard C fn declaration. */
        tk_t ahead_type = TK(p, peek_n(p, 1));
        if(
            start_of_type_name(p, peek(p)) ||
            (ahead_type != TOKEN_COMMA && ahead_type != TOKEN_RPAREN)
        ) {
            res->as.func.is_kr = false;
            parse_parameter_declarations(p, &params);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_RPAREN,
                    TOKEN_SEMICOLON, (tk_t) 0x00 /* NULL */ });
            }
        }
        /* Kernighan & Ritchie C fn definition. */
        else if(check(p, TOKEN_IDENT)) {
            res->as.func.is_kr = true;
            parse_kr_parameter_identifiers(p, &params);
        }

        int right = expect(p, TOKEN_RPAREN, "closing ')'",
            "at the end of function declaration");
        if(TK(p, right) != TOKEN_RPAREN) {
            parser_diag_followup_tk(p, DIAG_NOTE, left,
                "for the starting ')' of function declaration",
                "missing closing ')'");
        } else res->span = span_to(p, res->span, right);

        /* Arena migrate parameter buffer. */
        stat = buffer_arena_migrate(&params, p->ast_arena);
        if(!STATUS_ISOK(stat))
            fatal_error("could not migrate parameter buffer to arena");

        size_t count = 0;
        res->as.func.params = buffer_retrieve(&params, &count);
        res->as.func.nparams = (uint64_t) count;
    } else goto end;
    goto dd_loop;

end:
    return res;
}

/* Extract name from direct declarator. Returns NULL if the declarator is
   abstract. */
static const char *extract_name_from_direct_declarator(
    direct_declarator_t *restrict dd
) {
    const char *res = NULL;
    if(dd == NULL) goto out;

    switch(dd->kind) {
    case DD_KIND_ARRAY:
    case DD_KIND_FUNC:
        res = extract_name_from_direct_declarator(dd->base);  /* dd chain */
        goto out;

    case DD_KIND_PAREN:
        res = get_declarator_name(dd->as.paren);
        goto out;

    case DD_KIND_IDENT:
        res = dd->as.ident;
        goto out;

    case DD_KIND_EMPTY:
    default: goto out;
    }

out:
    return res;
}

/* Get declarator name. Get TOKEN_FOOBAR type token if none found. */
static const char *get_declarator_name(declarator_t *restrict declarator) {
    const char *res = NULL;
    if(declarator == NULL) goto end;
    res = extract_name_from_direct_declarator(declarator->dd);

end:
    return res;
}

/* Returns true if given token is a valid start of a declarator. */
static bool start_of_declarator(parser_t *restrict p, int tk, bool dad) {
    bool res = false;
    if(dad) { res = true; goto end; }

    /* Not direct declarator. */
    tk_t kind = TK(p, tk);
    if(kind == TOKEN_ASTERISK || kind == TOKEN_IDENT || kind == TOKEN_LPAREN)
        res = true;

end:
    return res;
}

/* Parse declarator in the declaration. Returns true on successful parse. */
static declarator_t *parse_declarator(parser_t *restrict p, bool is_daddy) {
    /* Declarators consists of <pointers> <direct-declarator>. */
    /* Parse pointer. */
    pointer_t *ptr = parse_pointer(p);
    direct_declarator_t *dd = parse_direct_declarator(p, is_daddy);
    if(!is_daddy && dd == NULL) {
        int tk = peek(p);
        const token_rest_t *rest = REST(p, tk);
        parser_diag_tk(p, DIAG_ERR, tk,
            "expected a valid direct declarator, got '%.*s' instead",
            "add an identifier or '(' here",
            rest->loc.length, rest->start);
    }

    declarator_t *res = NULL;
    if(ptr != NULL || dd != NULL) {
        res = ARENA_NEW(p->ast_arena, declarator_t);
        if(res == NULL)
            fatal_error("could not allocate memory to store declarator");

        res->span = (ptr != NULL) ? span_dup(p, ptr->span) : nospan;
        if(dd != NULL) {
            res->span = (res->span == nospan) ?
                span_dup(p, dd->span) :
                span_combine(p, res->span, dd->span);
        }

        res->ptr = ptr;
        res->dd = dd;
    }

    return res;
}

/* Creates a new decl structure. */
static void init_declaration(
    decl_t *restrict d,
    decl_kind_t kind, span_id_t span
) {
    memset(d, 0, sizeof(*d));
    /* Node specific fields. */
    d->span = span;
    d->kind = kind;
}

/* Check if the external declaration is function candidate. If it is, transform
   the declaration. Returns candidacy status: <0 -> some error happened, 0 ->
   not a function candidate, >0 -> function candidate. */
static int function_declaration_candidate(
    parser_t *restrict p,
    decl_t *restrict d,
    int last_comma, int last_asgn  /* for error reporting */
) {
    int res = -1;
    if(d->n == 0) { res = 0; goto end; }

    init_declarator_t *final_init_decl = NULL;
    final_init_decl = d->as.init_decls + (d->n - 1);
    /* Update declaration span. */

    /* Function candidacy check + diagnostics. */
    bool got_semi = (TK(p, prev(p)) == TOKEN_SEMICOLON);
    if(check(p, TOKEN_LBRACE)) {
        /* Consider --- int some_func(void *ptr); {}; */
        int curtok = peek(p);
        if(got_semi) {
            parser_diag_tk(p, DIAG_ERR, curtok,
                "unexpected '{' in translation unit",
                "expected an external declaration");
            panic(p);
            goto end;
        }

        /* We can't have something like this: int x {}. */
        const direct_declarator_t *dd = (final_init_decl->declarator != NULL) ?
            final_init_decl->declarator->dd : NULL;
        if(dd == NULL) {
            panic(p);
            goto end;
        }
        else if(final_init_decl->declarator->dd->kind != DD_KIND_FUNC) {
            parser_diag(p, DIAG_ERR, final_init_decl->declarator->span,
                "attempt to define a function with non-function type "
                "declarator",
                "required a function declarator here");
            panic(p);
            goto end;
        }

        /* For function definition, we should only have a single init
            declarator. E.g. int x, y, some_func(void *ptr) { <body> } is
            invalid. But inside a function scope e.g. 'int x, y,
            some_func(void *ptr);' is however perfectly valid. */
        if(d->n != 1) {
            /* Prepare span of all the init decls prior for diagnostics. */
            int span = span_dup(p, d->as.init_decls->span);
            for(int i = 0; i < d->n - 1; i++)
                span = span_combine(p, span, d->as.init_decls[i].span);
            span = span_to(p, span, last_comma);

            parser_diag(p, DIAG_ERR, span,
                "function definition should only have a single init declarator",
                "remove these init declarators");
            panic(p);
            goto end;
        }

        /* For int some_func(void *ptr) = 123 {} */
        if(final_init_decl->init.kind != INIT_KIND_NONE) {
            /* Span for reporting.  */
            int span = span_from(p, last_asgn);
            span = span_combine(p, span, final_init_decl->init.span);
            parser_diag(p, DIAG_ERR, span,
                "function initialized like a variable",
                "remove the initializer");
            panic(p);
            goto end;
        }

        d->as.func.declarator = final_init_decl->declarator;
        d->kind = DECL_KIND_FUNC;
        res = 1;
        goto end;
    }
    /* K&R style function definition. */
    else if(
        !got_semi && start_of_type_name(p, peek(p)) &&
        final_init_decl->declarator != NULL &&
        final_init_decl->declarator->dd->kind == DD_KIND_FUNC &&
        final_init_decl->declarator->dd->as.func.is_kr
    ) {
        /* Similar diagnostics as before, but for K&R style definitions. */
        if(final_init_decl->init.kind != INIT_KIND_NONE) {
            int span = span_from(p, last_asgn);
            span = span_combine(p, span, final_init_decl->init.span);
            parser_diag(p, DIAG_ERR, span,
                "K&R function initialized like a variable",
                "remove the initializer");
            panic(p);
            goto end;
        }

        if(d->n != 1) {
            int span = span_dup(p, d->as.init_decls->span);
            for(int i = 0; i < d->n - 1; i++)
                span = span_combine(p, span, d->as.init_decls[i].span);
            span = span_to(p, span, last_comma);

            parser_diag(p, DIAG_ERR, span,
                "K&R function definition should only have a single declarator",
                "remove these init declarators");
            panic(p);
            goto end;
        }

        d->as.func.declarator = final_init_decl->declarator;
        d->kind = DECL_KIND_FUNC;
        res = 1;
        goto end;
    }

    res = 0;

end:
    return res;
}

/* Parse a single declaration, variable, typedef or fn. Returns true on
   successful parse. */
static void parse_declaration(
    parser_t *restrict p, decl_t *restrict d,
    bool is_external  /* is global declaration */
) {
    /* No of tokens consumed by declaration specifier. */
    int decl_spec_consumed = peek(p);
    /* Try parsing the declaration specifiers. */
    decl_spec_t spec = { 0 };
    bool any_spec = parse_decl_spec(p, &spec, true, true);
    if(!any_spec) {
        expect_diag(p,
            is_external ? "an external declaration" : "declaration",
            is_external ? "in translation unit" : "");
        panic(p);

        init_declaration(d, DECL_KIND_EMPTY, span_from(p, decl_spec_consumed));
        goto out;
    }
    decl_spec_consumed = peek(p) - decl_spec_consumed;

    /* We got declspec. Now it's a variable or typedef declaration. */
    init_declaration(d, DECL_KIND_OBJ, span_dup(p, spec.span));
    d->declspec = spec;

    /* To store initialized declarators. */
    buffer_t init_decls = { 0 };

    /* Declarations w/o declarators are considered empty declarations. */
    if(check(p, TOKEN_SEMICOLON)) {
        d->kind = DECL_KIND_EMPTY;

        /* Warn about empty declaration decl specs except tags. Report if we
           qualifiers alongside with a tag. */
        if(
            spec.tag_spec.kind != TAG_KIND_NONE &&
            spec.storage == 0 && spec.types == 0 &&
            spec.type_quals == 0 && spec.tdef_name == NULL
        ) goto type_decl_candidacy;

        const char *plural = decl_spec_consumed > 0 ? "s" : "";
        parser_diag(p, DIAG_WARN, spec.span,
            "declaration specifier%s in empty declaration have no effect",
            "useless declaration specifier%s", plural, plural);
        parser_diag_followup_tk(p, DIAG_NOTE, peek(p),
            "add a declarator to declare an identifier and make the "
            "specifier%s take effect",
            "insert a declarator here", plural);

        goto type_decl_candidacy;
    }

    status_t stat = BUFFER_CREATE(&init_decls, init_declarator_t);
    if(!STATUS_ISOK(stat))
        fatal_error("could not create buffer to store init declarators");

    /* Check whether we got start of any declarators. */
    if(!start_of_declarator(p, peek(p), false)) {
        if(spec.tag_spec.kind == TAG_KIND_NONE) {
            int tk = peek(p);
            const token_rest_t *rest = REST(p, tk);
            parser_diag_tk(p, DIAG_ERR, peek(p),
                "expected a declarator here, got '%.*s' instead",
                "add a declarator, with or without initializer",
                rest->loc.length, rest->start);

            buffer_release(&init_decls);
            panic(p);
            goto out;
        }

        goto migrate_and_extract;
    }

    /* We successfully parsed declaration specifiers. Now we parse init
       declarators. */
    int last_comma = -1;  /* last comma needed later for error diagnostics */
    int last_asgn = -1;   /* last assigntment token for similar reasons */
    do {
        init_declarator_t init_decl = { 0 };
        if(start_of_declarator(p, peek(p), false)) {
            init_decl.declarator = parse_declarator(p, false);
            if(init_decl.declarator != NULL)
                init_decl.span = span_dup(p, init_decl.declarator->span);
        } else {
            expect_diag(p, "a declarator",
                is_external ?
                "after ',' in external declaration" :
                "after ',' in declaration");

            skip_until(p, false, (tk_t []) { TOKEN_COMMA, TOKEN_SEMICOLON,
                0x00  /* NULL */ });
            continue;
        }

        /* Parse initializer. */
        if(check(p, TOKEN_ASGN)) {
            last_asgn = advance(p);
            parse_initializer(p, &init_decl.init);
            /* Skip current declarator construct. */
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_COMMA,
                    TOKEN_SEMICOLON, 0x00  /* NULL */ });
                continue;
            }

            init_decl.span = span_combine(p, init_decl.span,
                init_decl.init.span);
        }

        /* Push. */
        stat = buffer_add(&init_decls, &init_decl);
        if(!STATUS_ISOK(stat))
            fatal_error("could not push init declarator to buffer");

        d->span = span_combine(p, d->span, init_decl.span);
        if(check(p, TOKEN_COMMA)) last_comma = peek(p);
    } while(match(p, TOKEN_COMMA));

migrate_and_extract:
    /* Migrate buffer to arena. */
    stat = buffer_arena_migrate(&init_decls, p->ast_arena);
    if(!STATUS_ISOK(stat))
        fatal_error("could not migrate init declarator buffer to arena");

    /* Now that our buffer is almost constant, retrieve the raw pointer. */
    size_t count = 0;
    d->as.init_decls = (init_declarator_t *) buffer_retrieve(&init_decls,
        &count);
    d->n = (uint64_t) count;

type_decl_candidacy:
    if(
        (d->n == 0 && spec.tag_spec.kind != TAG_KIND_NONE) ||
        (d->n == 1 && (spec.storage & STORAGE_CLASS_TYPEDEF) != 0)
    ) {
        d->kind = DECL_KIND_TYPE;
    }

    /* Check if there is a semicolon to end declaration, or a left curly brace
       to indicate a definition of a function (only if in external). */
    bool got_semi = false;
    int function_candidacy_status = 0;
    if(check(p, TOKEN_SEMICOLON)) {
        got_semi = true;
        d->span = span_to(p, d->span, advance(p));
    }
    else if(is_external) {
        function_candidacy_status =
            function_declaration_candidate(p, d, last_comma, last_asgn);
    }

    /* Some error happened during testing function candidacy, we should
       abort. */
    if(function_candidacy_status < 0) goto out;

    if(!got_semi && !function_candidacy_status) {
        int tk = peek(p);
        const token_rest_t *rest = REST(p, tk);
        const char *ext = is_external ? "external " : "";
        parser_diag_tk(p, DIAG_ERR, tk,
            "expected a ';' at the end of %sdeclaration, got '%.*s' "
            "instead",
            "use ';' to end the %sdeclaration",
            ext, rest->loc.length, rest->start, ext);

        /* Add a followup note diagnostic denoting where the declaration is. */
        parser_diag_followup(p, DIAG_NOTE, d->span,
            "for this %sdeclaration", "';' missing here",
            ext);
        goto out;
    }

    /* Register typedef declarations. Typedefs can't have any other storage
       classes. */
    bool is_valid_typedef = (spec.storage & (spec.storage - 1)) &&
        spec.storage == STORAGE_CLASS_TYPEDEF;
    if(d->kind != DECL_KIND_FUNC && is_valid_typedef)
        register_typedef_names(p, &init_decls);

out:
    return;
}

/* Returns true if current token(s) indicate start of a statement. */
static bool start_of_statement(parser_t *restrict p) {
    bool res = false;

    /* Keywords that start a statement. */
    static tk_t stmt_keywd[] = {
        TOKEN_BREAK, TOKEN_CASE, TOKEN_CONTINUE, TOKEN_DEFAULT, TOKEN_DO,
        TOKEN_FOR, TOKEN_GOTO, TOKEN_IF, TOKEN_RETURN, TOKEN_SWITCH,
        TOKEN_WHILE, TOKEN_LBRACE, TOKEN_SEMICOLON
    };
    size_t keywd_size = sizeof(stmt_keywd) / sizeof(tk_t);

    tk_t kind = TK(p, peek(p));
    /* Label statement. */
    if(kind == TOKEN_IDENT && TK(p, peek_n(p, 1)) == TOKEN_COLON) {
        res = true;
        goto end;
    }

    /* Keyword test. */
    for(size_t i = 0; i < keywd_size; i++) {
        if(kind == stmt_keywd[i]) {
            res = true;
            goto end;
        }
    }

    res = start_of_expression(p);

end:
    return res;
}

/* Helper function to create a stmt_t structure in arena. */
static stmt_t *create_stmt(parser_t *restrict p) {
    stmt_t *s = ARENA_NEW(p->ast_arena, stmt_t);
    if(s == NULL)
        fatal_error("failed to allocate stmt_t struct");
    return s;
}

/* Initialize a statement structure. */
static void init_stmt(stmt_t *restrict s, stmt_kind_t kind, span_id_t span) {
    memset(s, 0, sizeof(*s));
    /* Node fields. */
    s->span = span;
    s->kind = kind;
}

/* Helper function for showing missing statement diagnostics. */
static inline void require_statement_diag(
    parser_t *restrict p, const char *after
) {
    int tk = peek(p);
    const token_rest_t *rest = REST(p, tk);
    parser_diag_tk(p, DIAG_ERR, tk,
        "expected a statement after %s, got '%.*s' instead, which is not a "
        "start of a valid statement",
        "insert a statement here",
        after, rest->loc.length, rest->start);
}

/* Are next two tokens indicating the start of a label statement? */
static bool start_of_label_statement(parser_t *restrict p) {
    return TK(p, peek(p)) == TOKEN_IDENT && TK(p, peek_n(p, 1)) == TOKEN_COLON;
}

/* Helper functions to create a new block item for block statement. */
static void push_block_item_decl(buffer_t *restrict b, decl_t *restrict d) {
    block_item_t block;
    block.kind = BLOCK_ITEM_KIND_DECL;
    block.as.decl = *d;

    status_t stat = buffer_add(b, &block);
    if(!STATUS_ISOK(stat)) {
        fatal_error("could not push declaration to block buffer in "
            "block statement");
    }
}

static void push_block_item_stmt(buffer_t *restrict b, stmt_t *restrict st) {
    block_item_t block;
    block.kind = BLOCK_ITEM_KIND_STMT;
    block.as.stmt = *st;

    status_t stat = buffer_add(b, &block);
    if(!STATUS_ISOK(stat)) {
        fatal_error("could not push statement to block buffer in block "
            "statement");
    }
}

/* It's time to make a statement. */
static void parse_statement(parser_t *restrict p, stmt_t *restrict s) {
    int cur = peek(p);
    tk_t kind = TK(p, cur);

    /* Empty statement. */
    if(kind == TOKEN_SEMICOLON) {
        init_stmt(s, STMT_KIND_EMPTY, span_from(p, advance(p)));
        goto out;
    }

    /* Label statement. */
    if(start_of_label_statement(p)) {
        (void) advance(p);
        (void) advance(p);

        init_stmt(s, STMT_KIND_LABEL, span_to(p, span_from(p, cur), prev(p)));
        s->as.label.name = extract_src(p, cur);

        /* We must require a statement. */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "label");
            panic(p);
            goto out;
        }

        stmt_t *stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_statement(p, stmt);
            goto out;
        }
        s->as.label.stmt = stmt;
        s->span = span_combine(p, s->span, stmt->span);

        goto out;
    }

    int tk = 0;
    int left_paren = 0;
    expr_t *expr = NULL;
    stmt_t *stmt = NULL;

    /* Used in for loop desugaring. */
    status_t stat = STATUS_OK;
    buffer_t outer_items = { 0 };
    buffer_t inner_items = { 0 };
    stmt_t step = { 0 };
    stmt_t body = { 0 };
    stmt_t while_stmt = { 0 };

    switch(kind) {
    case TOKEN_LBRACE:
        parse_block_statement(p, s, true);
        goto out;

    case TOKEN_IF:
        (void) advance(p);

        /* Parse if(cond) */
        left_paren = expect(p, TOKEN_LPAREN, "'('", "after 'if'");;
        init_stmt(s, STMT_KIND_IF, span_to(p, span_from(p, cur), left_paren));

        expr = parse_expression_header(p,
            /* Missing expression errors. */
            "no branch condition provided in 'if' statement",
            "required a conditional expression here",
            /* Invalid expression error. */
            " branch", " in 'if' statement",
            /* Missing ')' error. */
            "a closing ')'", "after 'if' statement condition",
            /* Follwup note. */
            "for the 'if' statement '(' opening");
        if(!FAILED_CONSTRUCT(p)) {
            s->as.if_stmt.cond = expr;
            s->span = span_combine(p, s->span, expr->span);
        } else goto out;

        /* Update span for ')'. */
        tk = prev(p);
        if(TK(p, tk) == TOKEN_RPAREN)
            s->span = span_to(p, s->span, tk);

        /* Parse statement after if(cond) */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "if(condition)");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(!FAILED_CONSTRUCT(p)) {
            s->as.if_stmt.then = stmt;
            s->span = span_combine(p, s->span, stmt->span);
        } else synchronize_statement(p, stmt);

        /* Parse else if(there is any) */
        if(match(p, TOKEN_ELSE)) {
            if(!start_of_statement(p)) {
                require_statement_diag(p, "'else'");
                /* No need to discard current construct, just pretend there is
                   no else statement. */
                goto out;
            }

            stmt = create_stmt(p);
            parse_statement(p, stmt);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_statement(p, stmt);
                goto out;
            }
            s->as.if_stmt.else_then = stmt;
            s->span = span_combine(p, s->span, s->as.if_stmt.else_then->span);
        }

        goto out;

    case TOKEN_SWITCH:
        (void) advance(p);

        /* Parse switch(expr) */
        left_paren = expect(p, TOKEN_LPAREN, "'('", "after 'switch'");
        init_stmt(s, STMT_KIND_SWITCH, span_to(p, span_from(p, cur),
            left_paren));

        expr = parse_expression_header(p,
            /* Missing expression errors. */
            "no condition provided in 'switch' statement",
            "required a control expression for dispatch here",
            /* Invalid expression error. */
            " control", " for dispatch in 'switch' statement",
            /* Missing ')' error. */
            "a closing ')'", "after 'switch' statement control expression",
            /* Follwup note. */
            "for the 'switch' statement '(' opening");
        if(!FAILED_CONSTRUCT(p)) {
            s->as.switch_stmt.cond = expr;
            s->span = span_combine(p, s->span, expr->span);
        } else goto out;

        /* Update span for ')'. */
        tk = prev(p);
        if(TK(p, tk) == TOKEN_RPAREN)
            s->span = span_to(p, s->span, tk);

        /* Parse statement after switch(expr) */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "switch(ctrl_expr)");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_statement(p, stmt);
            goto out;
        }
        s->span = span_combine(p, s->span, stmt->span);
        s->as.switch_stmt.on = stmt;

        goto out;

    case TOKEN_CASE:
        (void) advance(p);

        init_stmt(s, STMT_KIND_CASE, span_from(p, prev(p)));

        /* "expected expression" error override from
           parse_constant_expression(). */
        if(match(p, TOKEN_COLON)) {
            s->span = span_to(p, s->span, prev(p));
            parser_diag(p, DIAG_ERR, s->span,
                "empty 'case' is invalid",
                "expected a constant expression here");
            panic(p);
            goto out;
        }

        expr = parse_constant_expression(p);
        /* Leave synchronization to parent construct. */
        if(expr != NULL) {
            s->span = span_combine(p, s->span, expr->span);
            s->as.case_stmt.expr = expr;
        }

        s->span = span_to(p, s->span, expect(p, TOKEN_COLON, "a ':'",
            "after constant expression of 'case'"));

        /* Case needs atleast one statement. Consecutive cases are chained. */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "'case <constant_expression>:'");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_statement(p, stmt);
            goto out;
        }
        s->span = span_combine(p, s->span, stmt->span);
        s->as.case_stmt.stmt = stmt;

        goto out;

    case TOKEN_DEFAULT:
        (void) advance(p);

        tk = expect(p, TOKEN_COLON, "':'", "after 'default'");  /* colon */
        init_stmt(s, STMT_KIND_DEFAULT, span_to(p, span_from(p, prev(p)), tk));

        if(!start_of_statement(p)) {
            require_statement_diag(p, "'default:'");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_statement(p, stmt);
            goto out;
        }
        s->span = span_combine(p, s->span, stmt->span);
        s->as.default_stmt = stmt;

        goto out;

    case TOKEN_WHILE:
        (void) advance(p);

        /* Parse while(cond) */
        left_paren = expect(p, TOKEN_LPAREN, "'('", "after 'while'");
        init_stmt(s, STMT_KIND_WHILE, span_to(p, span_from(p, cur),
            left_paren));

        expr = parse_expression_header(p,
            /* Missing expression errors. */
            "no loop condition provided in 'while' loop",
            "required a conditional expression here",
            /* Invalid expression error. */
            " conditional", " in 'while' loop",
            /* Missing ')' error. */
            "a closing ')'", "after 'while' loop conditinal expression",
            /* Follwup note. */
            "for the 'while' loop '(' opening");
        if(!FAILED_CONSTRUCT(p)) {
            s->as.while_stmt.cond = expr;
            s->span = span_combine(p, s->span, expr->span);
        } else goto out;

        /* Update span for ')'. */
        tk = prev(p);
        if(TK(p, tk) == TOKEN_RPAREN)
            s->span = span_to(p, s->span, tk);

        /* Parse statement after while(cond) */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "while(loop_condition)");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_statement(p, stmt);
            goto out;
        }
        s->span = span_combine(p, s->span, stmt->span);
        s->as.while_stmt.loop = stmt;

        goto out;

    case TOKEN_DO:
        (void) advance(p);

        init_stmt(s, STMT_KIND_DO_WHILE, span_from(p, cur));

        /* Parse statement after 'do'. */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "do-while loop");
            panic(p);
            goto out;
        }

        stmt = create_stmt(p);
        parse_statement(p, stmt);
        if(FAILED_CONSTRUCT(p)) synchronize_statement(p, stmt);
        else {
            s->span = span_combine(p, s->span, stmt->span);
            s->as.do_while.loop = stmt;
        }

        if(!match(p, TOKEN_WHILE)) {
            expect_diag(p, "'while'", "after do-while loop statement");
            panic(p);
        }

        expect(p, TOKEN_LPAREN, "'('", "after while");
        expr = parse_expression_header(p,
            /* Missing expression errors. */
            "no loop condition provided in do-while loop",
            "required a conditional expression here",
            /* Invalid expression error. */
            " conditional", " in do-while loop",
            /* Missing ')' error. */
            "a closing ')'", "after do-while loop conditinal expression",
            /* Follwup note. */
            "for the '(' opening after 'while' in do-while loop");
        if(!FAILED_CONSTRUCT(p)) {
            s->as.do_while.cond = expr;
            s->span = span_combine(p, s->span, expr->span);
        } else goto out;

        /* Update span for ')'. */
        tk = prev(p);
        if(TK(p, tk) == TOKEN_RPAREN)
            s->span = span_to(p, s->span, tk);

        tk = expect(p, TOKEN_SEMICOLON, "a ';'",
            "at the end of do-while loop after while(condition)");
        s->span = span_to(p, s->span, tk);

        goto out;

    case TOKEN_FOR:
        /* Syntactic desugaring of
        for(<decl_and_or_expr>; <cond_expr>; <inc_expr>) <stmt> to

        {  <- [outer block]
            <decl_and_or_expr>
            while(<cond_expr>) {  <- [inner block]
                <stmt>
                <inc_expr>
            }
        } */
        (void) advance(p);

        init_stmt(s, STMT_KIND_FOR, span_to(p, span_from(p, cur),
            expect(p, TOKEN_LPAREN, "'('", "after 'for'")));

        /* The syntactic desuraged 'for' uses the "block statement" part of
           AST. So, this will be used as outer block where we store declaration
           (or expression) and the while loop. */
        stat = BUFFER_CREATE(&outer_items, block_item_t);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to create buffer for outer block in "
                               "'for' loop syntactic desugaring");
        }

        /* We use two block statements for the desugaring, but we shall use a
           single scope for 'for' loop should have only one scope. */
        scope_push(p);

        /* Parse the initializer. */
        tk = peek(p);
        if(start_of_decl_spec(p, tk, true, false)) {
            decl_t decl = { 0 };
            parse_declaration(p, &decl, false);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_SEMICOLON,
                    TOKEN_RPAREN, (tk_t) 0x00  /* NULL */ });
            }
            push_block_item_decl(&outer_items, &decl);
        }
        else if(start_of_expression(p)) {
            /* Has to be expression statement. */
            stmt_t expr_stmt = { 0 };
            init_stmt(&expr_stmt, STMT_KIND_EXPR, span_from(p, tk));
            expr_stmt.as.expr = parse_expression(p);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_SEMICOLON,
                    TOKEN_RPAREN, (tk_t) 0x00  /* NULL */ });
            }

            expr_stmt.span = span_to(p, expr_stmt.span,
                expect(p, TOKEN_SEMICOLON, "a ';'",
                    "after 'for' loop initializer expression"));

            push_block_item_stmt(&outer_items, &expr_stmt);
        }
        else if(TK(p, tk) != TOKEN_SEMICOLON) {
            const token_rest_t *rest = REST(p, tk);
            parser_diag_tk(p, DIAG_ERR, tk,
                "expected start of an initialization (declaration or "
                "expression) in 'for' loop initializer, got '%.*s' instead",
                "add a proper initialization here",
                rest->loc.length, rest->start);

            /* Synchronize locally instead of panicking. */
            synchronize_until(p, false, (tk_t []) { TOKEN_SEMICOLON,
                TOKEN_RPAREN, (tk_t) 0x00  /* NULL */ });
        }
        else (void) advance(p);  /* consume ';' */

        /* Parse loop condition. */
        if(check(p, TOKEN_SEMICOLON)) expr = synthetic_one(p);  /* 'true' */
        else {
            if(start_of_expression(p)) expr = parse_expression(p);
            else require_expression_diag(p, "n", " for 'for' loop condition");

            /* Synchronize locally for failed construct or error. */
            synchronize_until(p, false, (tk_t []) { TOKEN_SEMICOLON,
                TOKEN_RPAREN, (tk_t) 0x00  /* NULL */ });
        }

        (void) expect(p, TOKEN_SEMICOLON, "a ';'",
            "after for loop condition expression");

        /* Parse "step" as expression statement. */
        if(start_of_expression(p)) {
            init_stmt(&step, STMT_KIND_EXPR, span_from(p, peek(p)));

            step.as.expr = parse_expression(p);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_until(p, false, (tk_t []) { TOKEN_RPAREN,
                    (tk_t) 0x00  /* NULL */ });
            }
            else step.span = span_dup(p, step.as.expr->span);
        }
        else if(!check(p, TOKEN_RPAREN))
            require_expression_diag(p, "n update", " in 'for' loop header");

        tk = expect(p, TOKEN_RPAREN, "a closing ')'", "after 'for' clauses");
        if(TK(p, left_paren) == TOKEN_LPAREN && TK(p, tk) != TOKEN_RPAREN) {
            parser_diag_followup_tk(p, DIAG_NOTE, left_paren,
                "for the 'for' loop '(' opening",
                "missing closing ')'");
        }

        /* Parse body. */
        if(!start_of_statement(p)) {
            require_statement_diag(p, "'for' loop header");
            panic(p);
            goto out;
        }

        parse_statement(p, &body);
        if(FAILED_CONSTRUCT(p)) synchronize_statement(p, &body);
        else s->span = span_combine(p, s->span, body.span);
        (void) scope_pop(p);

        /* Desugaring. */
        /* Inner block and items for while loop. */
        stmt_t *inner_block = create_stmt(p);
        init_stmt(inner_block, STMT_KIND_BLOCK, nospan);

        stat = BUFFER_CREATE(&inner_items, block_item_t);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to create buffer for inner block in "
                               "'for' loop syntactic desugaring");
        }

        push_block_item_stmt(&inner_items, &body);  /* loop body */
        push_block_item_stmt(&inner_items, &step);  /* step */

        /* Migrate and retrieve while loop block. */
        stat = buffer_arena_migrate(&inner_items, p->ast_arena);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to migrate inner block items buffer "
                               "during 'for' loop syntactic desugaring");
        }
        inner_block->as.block_stmt.blocks = (block_item_t *) buffer_retrieve(
            &inner_items, &inner_block->as.block_stmt.nblocks);

        /* Prepare inner while loop. */
        init_stmt(&while_stmt, STMT_KIND_WHILE, nospan);
        while_stmt.as.while_stmt.cond = expr;
        while_stmt.as.while_stmt.loop = inner_block;

        push_block_item_stmt(&outer_items, &while_stmt);
        /* Migrate and retrieve outer block. */
        stat = buffer_arena_migrate(&outer_items, p->ast_arena);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to migrate inner block items buffer "
                               "during 'for' loop syntactic desugaring");
        }
        /* Use the block statement data-structure to store the desugared
           loop. */
        s->as.block_stmt.blocks = (block_item_t *) buffer_retrieve(&outer_items,
            &s->as.block_stmt.nblocks);
        s->span = span_combine(p, s->span, body.span);

        goto out;

    case TOKEN_GOTO:
        (void) advance(p);

        init_stmt(s, STMT_KIND_GOTO, span_from(p, cur));

        if(!match(p, TOKEN_IDENT)) {
            panic(p);
            goto out;
        }

        s->as.goto_stmt.label = extract_src(p, prev(p));
        s->span = span_to(p, s->span, expect(p, TOKEN_SEMICOLON, "a ';'",
            "at the end of goto"));

        goto out;

    case TOKEN_CONTINUE:
        (void) advance(p);

        init_stmt(s, STMT_KIND_CONTINUE, span_to(p, span_from(p, cur),
            expect(p, TOKEN_SEMICOLON, "a ';'", "after continue")));
        goto out;

    case TOKEN_BREAK:
        (void) advance(p);

        init_stmt(s, STMT_KIND_BREAK, span_to(p, span_from(p, cur),
            expect(p, TOKEN_SEMICOLON, "a ';'", "after break")));
        goto out;

    case TOKEN_RETURN:
        (void) advance(p);

        init_stmt(s, STMT_KIND_RETURN, span_from(p, cur));

        /* Just 'return;'. */
        if(TK(p, peek(p)) == TOKEN_SEMICOLON) {
            s->span = span_to(p, s->span, advance(p));
            goto out;
        }
        else if(!start_of_expression(p)) {
            require_expression_diag(p, "n", "after 'return'");
            panic(p);
            goto out;
        }

        expr = parse_expression(p);
        /* Leave synchronization to parent construct. */
        if(!FAILED_CONSTRUCT(p)) {
            s->span = span_to(p, s->span, expect(p, TOKEN_SEMICOLON, "a ';'",
                "at the end of return"));
            s->as.return_stmt.expr = expr;
        }

        goto out;

    default: break;
    }

    /* Expression statement. */
    init_stmt(s, STMT_KIND_EXPR, span_from(p, cur));
    expr = parse_expression(p);
    if(expr != NULL)
        s->span = span_combine(p, s->span, expr->span);

    int right = expect(p, TOKEN_SEMICOLON, "a ';'", "at the end of expression");
    if(TK(p, right) != TOKEN_SEMICOLON) {
        /* Followup to show the expression. */
        parser_diag_followup(p, DIAG_NOTE, s->span,
            "for the expression statement here",
            "missing ';' to end statement");
        goto out;
    }

    s->span = span_to(p, s->span, right);
    s->as.expr = expr;

out:
    return;
}

/* Parses a compound/block statement. */
static void parse_block_statement(
    parser_t *restrict p, stmt_t *restrict s,
    bool manage_scope  /* are we in charge or managing scope? */
) {
    int left = expect(p, TOKEN_LBRACE, "'{'",
        "at the start of block statement");
    init_stmt(s, STMT_KIND_BLOCK, span_from(p, left));

    buffer_t blocks;
    status_t stat = BUFFER_CREATE(&blocks, block_item_t);
    if(!STATUS_ISOK(stat))
        fatal_error("could not create buffer for block statement");

    if(manage_scope) scope_push(p);

    while(!check(p, TOKEN_RBRACE) && !is_at_end(p)) {
        if(start_of_decl_spec(p, peek(p), true, true)) {
            decl_t d = { 0 };
            parse_declaration(p, &d, false);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_statement(p, NULL);
                continue;
            }

            s->span = span_combine(p, s->span, d.span);
            push_block_item_decl(&blocks, &d);
        }
        /* A statement otherwise. */
        else {
            stmt_t st = { 0 };
            parse_statement(p, &st);
            if(FAILED_CONSTRUCT(p)) {
                synchronize_statement(p, &st);
                continue;
            }

            s->span = span_combine(p, s->span, st.span);
            push_block_item_stmt(&blocks, &st);
        }
    }

    int right = expect(p, TOKEN_RBRACE, "a closing '}'",
        "at the end of block statement");
    /* Add a followup on where the block statement began if closing '}' is not
       found. */
    if(TK(p, left) == TOKEN_LBRACE && TK(p, right) != TOKEN_RBRACE) {
        parser_diag_followup_tk(p, DIAG_NOTE, left,
            "for start of this block statement '{' opening",
            "missing closing '}'");
    }
    s->span = span_to(p, s->span, right);
    if(manage_scope) scope_pop(p);

    stat = buffer_arena_migrate(&blocks, p->ast_arena);
    if(!STATUS_ISOK(stat))
        fatal_error("failed to migrate block statement buffer to arena");

    s->as.block_stmt.blocks = (block_item_t *) buffer_retrieve(&blocks,
        &s->as.block_stmt.nblocks);
}

/* A Material C translation unit is consisted of external declarations, e.g.
   global variables, typedefs, functions etc. */
static void parse_external_declaration(
    parser_t *restrict p, decl_t *restrict d
) {
    bool had_declaration_failure = false;

    /* Empty declaration. */
    if(match(p, TOKEN_SEMICOLON)) {
        init_declaration(d, DECL_KIND_EMPTY, span_from(p, prev(p)));
        goto end;
    }

    parse_declaration(p, d, true);
    had_declaration_failure = FAILED_CONSTRUCT(p);
    if(had_declaration_failure)
        synchronize_declaration(p);

    /* K&R style functions. */
    int tk = peek(p);
    if(d->kind == DECL_KIND_FUNC && start_of_type_name(p, tk)) {
        if(!d->as.func.declarator->dd->as.func.is_kr) {
            parser_diag_tk(p, DIAG_ERR, tk,
                "attempt to define parameter of a non-K&R function",
                "maybe a separate declaration was intended?");

            parser_diag_followup(p, DIAG_NOTE, d->span,
                "parameter definition against this function",
                "which is not K&R style declaration");
        }

        buffer_t old_style_param_buff;
        status_t stat = BUFFER_CREATE(&old_style_param_buff, parameter_t);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to create buffer to store K&R style"
                               "parameter declarations");
        }

        parse_kr_parameter_declarations(p, &old_style_param_buff);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_until(p, true, (tk_t []) { TOKEN_LBRACE,
                (tk_t) 0x00  /* NULL */ });
        }

        stat = buffer_arena_migrate(&old_style_param_buff, p->ast_arena);
        if(!STATUS_ISOK(stat)) {
            fatal_error("failed to migrate K&R parameter declaration "
                               "buffer to arena");
        }

        size_t count = 0;
        d->as.func.old_style_decl = (parameter_t *) buffer_retrieve(
            &old_style_param_buff, &count);
        d->n = (uint64_t) count;
    }

    /* '{' after declaration. */
    if(check(p, TOKEN_LBRACE)) {
        scope_push(p);

        stmt_t stmt = { 0 };  /* do nothing with it */
        stmt_t *body = NULL;
        if(d->kind == DECL_KIND_FUNC) {
            body = ARENA_NEW(p->ast_arena, stmt_t);
            if(body == NULL) {
                fatal_error("failed to allocate memory to store "
                                   "function body");
            }

            d->as.func.body = body;
        } else body = &stmt;

        parse_block_statement(p, body, false);
        (void) scope_pop(p);
    }

end:
    if(had_declaration_failure) panic(p);
}



/* Initialize/create the parser. */
status_t parser_create(
    parser_t *restrict p,
    compile_ctx_t *restrict cctx,
    arena_t *restrict ast_arena,
    arena_t *restrict misc_arena
) {
    status_t res = STATUS_OK;
    if(p == NULL) { res = STATUS_INVARG; goto out; }

    memset(p, 0, sizeof(*p));
    p->ast_arena = ast_arena;
    p->misc_arena = misc_arena;
    p->std = cctx->flags.std;

    /* Initialize scopes. */
    scope_t init_scope = { 0 };
    res = BUFFER_CREATE(&p->scopes, scope_t);
    if(!STATUS_ISOK(res))
        parser_fatal_error("could not allocate buffer to store scope");

    res = BUFFER_CREATE(&init_scope.tdef_symbols, tdef_symbol_t);
    if(!STATUS_ISOK(res))
        parser_fatal_error("could not allocate buffer to store tdef symbols");

    res = MAP_CREATE(&init_scope.tdefs, int);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error("could not create map to store tdef indices");
    }

    res = buffer_add(&p->scopes, &init_scope);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error("could not add scope to buffer");
    }

out:
    return res;
}

/* (Re)loads the parser with source tokens, error report buff and new scope
   buffer. */
status_t parser_reload(
    parser_t *restrict p,
    buffer_t *restrict report, buffer_t *restrict spans,
    const char *source
) {
    status_t res = STATUS_OK;
    if(p == NULL || report == NULL || spans == NULL || source == NULL) {
        res = STATUS_INVARG;
        goto end;
    }
    p->report = report;
    p->spans = spans;

    if(p->tk_kind) { free(p->tk_kind); p->tk_kind = NULL; }
    if(p->tk_rest) { free(p->tk_rest); p->tk_rest = NULL; }

    buffer_t tk_kind_buff = { 0 };
    res = BUFFER_CREATE(&tk_kind_buff, tk_t);
    if(!STATUS_ISOK(res))
        fatal_error("could not allocate buffer to store token kinds");

    buffer_t tk_rest_buff = { 0 };
    res = BUFFER_CREATE(&tk_rest_buff, token_rest_t);
    if(!STATUS_ISOK(res)) {
        buffer_release(&tk_kind_buff);
        fatal_error("could not allocate buffer to store token "
            "information");
    }

    lex_t lex = { 0 };
    res = lex_create(&lex, spans, report, p->misc_arena, source);
    if(!STATUS_ISOK(res)) {
        /* Cleaup. */
        buffer_release(&tk_kind_buff);
        buffer_release(&tk_rest_buff);

        fatal_error("could not initiate lexical analysis");
    }

    /* Now scan all the possible tokens. */
    bool error_token_encountered = false;
    res = lex_scan_tokens(&lex, &tk_kind_buff, &tk_rest_buff,
        &error_token_encountered);
    if(!STATUS_ISOK(res)) {
        /* Cleaup. */
        buffer_release(&tk_kind_buff);
        buffer_release(&tk_rest_buff);

        fatal_error("could not scan tokens from lexical analyzer");
    }

    /* If we encountered error token, we should have a parse error. */
    p->had_error = error_token_encountered;

    /* Extract buffers and store raw pointers, as a lot of buffers are freeze
       at this point. */
    size_t count = 0;
    p->tk_kind = (tk_t *) buffer_retrieve(&tk_kind_buff, &count);
    p->tk_rest = (token_rest_t *) buffer_retrieve(&tk_rest_buff, NULL);
    p->count   = (int) count;

    /* Reset parser state. */
    p->pos = 0;
    p->had_error = p->panic_mode = false;
    /* Reset scopes. */
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    buffer_release(&scope->tdef_symbols);

    res = BUFFER_CREATE(&scope->tdef_symbols, tdef_symbol_t);
    if(!STATUS_ISOK(res))
        parser_fatal_error("could not recreate typedef symbol buffer");

    map_release(&scope->tdefs);
    res = MAP_CREATE(&scope->tdefs, int);
    if(!STATUS_ISOK(res))
        parser_fatal_error("could not reset map to store typedef names");

    scope->depth = 0;

end:
    return res;
}

/* Parse a Material C translation unit. Buffer is created and migrated. */
status_t parse_mc_translation_unit(
    parser_t *restrict p,
    buffer_t *restrict report,
    buffer_t *restrict decls, buffer_t *restrict spans,
    const char *source
) {
    status_t res = STATUS_OK;
    /* Load parser state. */
    res = parser_reload(p, report, spans, source);
    if(!STATUS_ISOK(res)) {
        res = STATUS_PARSERR;
        goto end;
    }

    scope_push(p);  /* new global scope. */

    /* Parse global declarations. */
    while(!is_at_end(p)) {
        decl_t d = { 0 };
        parse_external_declaration(p, &d);
        if(FAILED_CONSTRUCT(p)) {
            synchronize_external_declaration(p);
            continue;
        }

        res = buffer_add(decls, &d);
        if(!STATUS_ISOK(res)) {
            fatal_error("could not push external declaration node to "
                "buffer");
        }
    }

    if(decls->count == 0) {
        parser_diag(p, DIAG_WARN, nospan,
            "ISO C standard forbids empty translation unit", NULL);
    }

    if(!parser_everything_aight(p))
        res = STATUS_PARSERR;

end:
    return res;
}

/* Returns true if everything is alright with the parser. */
bool parser_everything_aight(parser_t *restrict p) {
    return !p->had_error && !p->panic_mode;
}

/* Destroy parser. */
void parser_release(parser_t *restrict p) {
    if(p != NULL) {
        /* Free token arrays. */
        free(p->tk_kind);
        free(p->tk_rest);

        p->tk_kind = NULL;
        p->tk_rest = NULL;
        p->count = p->pos = 0;

        /* Release all scopes. */
        scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
        if(scope != NULL) {
            buffer_release(&scope->tdef_symbols);
            map_release(&scope->tdefs);
        }
        buffer_release(&p->scopes);
    }
}
