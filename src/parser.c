#include <stdio.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "mcc.h"
#include "status.h"
#include "parser.h"

/* Get the token kind at ith index. */
#define TK(p, i)      (p->tk_kind[(int) (i)])
/* Get token information at ith index. */
#define REST(p, i)    (p->tk_rest[(int) (i)])

/* MSVC does not have -fmacro-prefix-map option to change filenames. */
#if defined(_MSC_VER) && defined(__FILE_NAME__)
#define __FILE__    __FILE_NAME__
#endif   // _MSC_VER && __FILE_NAME__

/* Invokes error when there is parser fatality. */
#define parser_fatal_error(fmt, ...)    death_completes_life(COLOR_BOLD    \
    __FILE__ "in line %d: " COLOR_RESET fmt, __LINE__, ##__VA_ARGS__);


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

typedef struct scope {
    buffer_t tdefs;
    buffer_t vars;
} scope_t;


/* FORWARD DECLARATIONS. */
static bool is_decl_spec(parser_t *restrict p, int tk, bool allow_storage,
    bool allow_fn);
static bool parse_decl_spec(parser_t *restrict p, decl_spec_t *restrict spec,
    bool allow_storage, bool allow_fn);
static const char *get_declarator_name(declarator_t *restrict declarator);
static void parse_declarator(
    parser_t *restrict p,
    declarator_t *restrict declarator,
    bool is_daddy
);
static expr_t *pratt_driver(parser_t *restrict p, prec_t precedence);
static expr_t *parse_expression(parser_t *restrict p);
static expr_t *parse_assignment_expression(parser_t *restrict p);
static expr_t *parse_constant_expression(parser_t *restrict p);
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

/* Peek nth index excluding error token. Takes relative index, returns absolute
   index to the token pool. */
static int peek_n(parser_t *restrict p, int n) {
    n += p->pos;
    /* Negative indexing. */
    if(n < 0) n += p->count;
    /* Exceeding token boundaries. EOF. */
    if(n < 0 || n >= p->count) goto end;

    /* Ignore error tokens. The peek_n() pretends that the error tokens do
       not exist. */
    while(n < p->count) {
        if(TK(p, n) != TOKEN_ERROR) goto end;
        n++;
    }

    /* If we are not at the end processing error tokens. */
    if(TK(p, n) == TOKEN_ERROR && n >= p->count)
        n = p->count - 1;

end:
    return n;
}

/* Helper functions on top of _peek_n(). */
static int peek(parser_t *restrict p) { return peek_n(p, 0); }
static int prev(parser_t *restrict p) { return peek_n(p, -1); }
static bool check(parser_t *restrict p, tk_t kind) {
    return TK(p, peek(p)) == kind;
}
static bool is_at_end(parser_t *restrict p) { return check(p, TOKEN_EOF); }

/* Fight racism against error tokens. */
static int non_racist_peek(parser_t *restrict p) {
    int tok_idx;
    if(p->pos >= p->count) {
        tok_idx = p->count - 1;  /* eof */
        goto out;
    }

    tok_idx = p->pos;

out:
    return tok_idx;
}

/* Non-racist variant of is_at_end() used in advance(). */
static bool non_racist_is_at_end(parser_t *restrict p) {
    return TK(p, non_racist_peek(p)) == TOKEN_EOF;
}

/* Advance by one token. Returns consumed token index. */
static int advance(parser_t *restrict p) {
    int res = p->count - 1;  /* eof */
    if(non_racist_is_at_end(p)) goto end;

    res = non_racist_peek(p);
    /* Report error tokens. */
    while(TK(p, res) == TOKEN_ERROR) {
        diag_t lex_diag = p->lex_report[(int) REST(p, res).start];
        if(!STATUS_ISOK(buffer_add(p->report, &lex_diag)))
            parser_fatal_error("failed to push lex error diagnostic");

        p->pos++;
        res = non_racist_peek(p);
    }
    /* Fine if we get past no. of tokens, boundaries are checked in check(). */
    p->pos++;

end:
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
   -1 in case of fatal errors. */
static inline int span_from(parser_t *restrict p, int idx) {
    int res = -1;
    span_t span;
    span.start = span.end = REST(p, idx).loc;
    
    /* Not being able to create span should be a fatal error because the AST
       will desynchronize with spans. */
    if(!STATUS_ISOK(buffer_add(p->spans, &span)))
        parser_fatal_error("failed to create span");
    res = p->spans->count - 1;

end:
    return res;
}

/* Combine two spans. */
/* a = span from x -> y, b = span from i -> j, combining these two spans
   should yield x -> j. */
static inline int span_combine(parser_t *restrict p, int a, int b) {
    int res = -1;
    if(a < 0 || b < 0) goto end;

    span_t *x = BUFFER_GET(p->spans, span_t, a);
    span_t *y = BUFFER_GET(p->spans, span_t, b);
    x->end = y->end;
    res = a;

end:
    return res;
}

/* Extend the span to given token. */
static inline int span_to(parser_t *restrict p, int idx, int tok) {
    span_t *span = BUFFER_GET(p->spans, span_t, idx);
    span->end = REST(p, tok).loc;
    return idx;
}

static inline int span_dup(parser_t *restrict p, int idx) {
    span_t *span = BUFFER_GET(p->spans, span_t, idx);
    span_t dup;
    memcpy(&dup, span, sizeof(span_t));

    /* Push to span buffer. */
    if(!STATUS_ISOK(buffer_add(p->spans, &dup)))
        parser_fatal_error("failed to duplicate span");

    return p->spans - 1;
}

/* Returns true if two identifiers are equal. */
static inline bool ident_equal(const char *a, const char *b, int length) {
    return memcmp(a, b, length) == 0;
}

/* Add diagnostics at some token position. Both summary and label strings are
   formatted and uses the same variable argument list. */
static inline void parser_diag_span(
    parser_t *restrict p,
    diag_kind_t kind, span_t *restrict span,
    const char *s_fmt, const char *l_fmt, ...
) {
    p->had_error = (kind == DIAG_ERR);

    va_list va;
    va_start(va, l_fmt);
    (void) diag_add(p->report, p->arena, kind, span, s_fmt, l_fmt, va);
    va_end(va);
}

static inline void parser_diag(
    parser_t *restrict p, int tk, const char *fmt, ...
) {
    p->had_error = true;

    va_list va;
    va_start(va, fmt);
    parser_diag_span(
        p, DIAG_ERR,
        BUFFER_GET(p->spans, span_t, span_from(p, tk)),
        fmt, fmt, va
    );
    va_end(va);
}

static inline void parser_diag_tk(
    parser_t *restrict p,
    diag_kind_t kind, int tk,
    const char *s_fmt, const char *l_fmt, ...
) {
    p->had_error = (kind == DIAG_ERR);

    span_t *span = BUFFER_GET(p->spans, span_t, span_from(p, tk));

    va_list va;
    va_start(va, l_fmt);
    (void) diag_add(p->report, p->arena, kind, span, s_fmt, l_fmt, va);
    va_end(va);
}

/* Adds a follow-up diagnostic to previous diagnostic. */
static inline void parser_diag_followup(
    parser_t *restrict p,
    diag_kind_t kind, span_t *restrict span,
    const char *s_fmt, const char *l_fmt, ...
) {
    p->had_error = (kind == DIAG_ERR);

    va_list va;
    va_start(va, l_fmt);
    (void) diag_followup(p->report, p->arena, kind, span, s_fmt, l_fmt, va);
    va_end(va);
}

/* Return token index if matches, otherwise raise an error. */
static inline int expect(
    parser_t *restrict p,
    tk_t kind,
    const char *what, const char *after
) {
    int res;
    if(check(p, kind)) {
        res = advance(p);
        goto out;
    }

    /* Not what we expected. */
    res = peek(p);
    token_rest_t rest = REST(p, res);
    parser_diag_tk(p, DIAG_ERR, res, "unexpected token '%.*s' %s",
        "expected %s here", rest.loc.length, rest.start, after, what);

out:
    return res;
}

/* Enters panic mode, no errors are reported. */
static inline void panic(parser_t *restrict p) {
    p->panic_mode = true;
}

/* Synchronize until we hit given tokens. token_type_t buffer should be null
   terminated. */
static void synchronize_until(
    parser_t *restrict p, bool sync_to_semi,
    tk_t *types
) {
    /* No need to syncrhonize if we are not panicking. */
    if(!p->panic_mode) goto end;
    while(!is_at_end(p)) {
        if(sync_to_semi && match(p, TOKEN_SEMICOLON)) goto end;

        tk_t curtype = TK(p, peek(p));
        for(int i = 0; types[i] != (tk_t) NULL; i++) {
            if(types[i] == curtype) goto end;
        }
        advance(p);  /* keep consuming otherwise */
    }

end:
    /* We can parse a new construct, so no need to panic. */
    p->panic_mode = false;
    return;
}

/* Synchronize to next external declaration if we are panicking. */
static void synchronize_external_declaration(parser_t *restrict p) {
    if(!p->panic_mode) goto end;
    while(!is_at_end(p)) {
        if(
            match(p, TOKEN_SEMICOLON) ||
            check(p, TOKEN_LBRACE) ||
            check(p, TOKEN_RBRACE) ||
            is_decl_spec(p, peek(p), true, true)
        ) goto end;
        (void) advance(p);
    }

end:
    p->panic_mode = false;
    return;
}

/* Synchronize to next statement and/or declaration if we are panicking. */
static void synchronize_statement(parser_t *restrict p) {
    if(!p->panic_mode) goto end;
    while(!is_at_end(p)) {
        if(
            match(p, TOKEN_SEMICOLON) ||
            check(p, TOKEN_LBRACE) ||
            check(p, TOKEN_RBRACE) ||
            is_decl_spec(p, peek(p), true, true)
        ) goto end;

        switch (TK(p, peek(p))) {
        case TOKEN_IF:
        case TOKEN_FOR:
        case TOKEN_WHILE:
        case TOKEN_DO:
        case TOKEN_SWITCH:
        case TOKEN_RETURN:
        case TOKEN_BREAK:
        case TOKEN_CONTINUE:
        case TOKEN_GOTO:
            goto end;

        default:
            (void) advance(p);
            break;
        }
    }

end:
    p->panic_mode = false;
    return;
}

/* Synchronizes a prefix expression panic. Synchronizes to a infix operator. */
static void synchronize_expression_prefix(parser_t *restrict p) {
    synchronize_until(p, false, (tk_t []) {
        /* Boundary tokens. */
        TOKEN_SEMICOLON, TOKEN_COMMA, TOKEN_RPAREN, TOKEN_RSQUARE, TOKEN_RBRACE,
        TOKEN_COLON, TOKEN_EOF,

        /* Infix tokens. */
        TOKEN_PLUS, TOKEN_MINUS, TOKEN_ASTERISK, TOKEN_SLASH, TOKEN_PERCENT,
        TOKEN_SHL, TOKEN_SHR, TOKEN_LT, TOKEN_LE, TOKEN_GT, TOKEN_GE,
        TOKEN_EQ, TOKEN_NE, TOKEN_AND, TOKEN_XOR, TOKEN_OR, TOKEN_LOGAND,
        TOKEN_LOGOR, TOKEN_ASGN, TOKEN_ADDASGN, TOKEN_SUBASGN, TOKEN_MULASGN,
        TOKEN_DIVASGN, TOKEN_MODASGN, TOKEN_SHLASGN, TOKEN_SHRASGN,
        TOKEN_ANDASGN, TOKEN_XORASGN, TOKEN_ORASGN, TOKEN_QUESTION,
        TOKEN_COMMA, TOKEN_LPAREN, TOKEN_LSQUARE, TOKEN_DOT, TOKEN_ARROW,
        TOKEN_INC, TOKEN_DEC,

        (tk_t) NULL  /* or TOKEN_FOOBAR */
    });
}

/* Synchronizes a infix expression panic. Synchronizes to a prefix operator. */
static void synchronize_expression_infix(parser_t *restrict p) {
    synchronize_until(p, false, (tk_t []) {
        /* Boundary tokens. */
        TOKEN_SEMICOLON, TOKEN_COMMA, TOKEN_RPAREN, TOKEN_RSQUARE, TOKEN_RBRACE,
        TOKEN_COLON, TOKEN_EOF,

        /* Prefix tokens. */
        TOKEN_IDENT, TOKEN_NUMBER, TOKEN_STRING, TOKEN_CHAR, TOKEN_LPAREN,
        TOKEN_SIZEOF, TOKEN_PLUS, TOKEN_MINUS, TOKEN_ASTERISK, TOKEN_AND,
        TOKEN_LOGNOT, TOKEN_NOT, TOKEN_INC, TOKEN_DEC,

        (tk_t) NULL  /* or TOKEN_FOOBAR */
    });
}

/* Create and push a new scope. Generally when we enter a compound statement. */
static void scope_push(parser_t *restrict p) {
    scope_t scope;

    status_t stat = BUFFER_CREATE(&scope.tdefs, const char *);
    if(!STATUS_ISOK(stat)) {
        parser_fatal_error("failed to create scope; could not allocate "
                           "buffer to store typedef names");
    }

    stat = BUFFER_CREATE(&scope.vars, const char *);
    if(!STATUS_ISOK(stat)) {
        parser_fatal_error("failed to create scope; could not allocate "
                           "buffer to store variable names");
    }

    /* Push scope. */
    stat = buffer_add(&p->scopes, &scope);
    if(!STATUS_ISOK(stat))
        parser_fatal_error("failed to push scope to buffer");
}

/* Pop out a scope. Returns true on pop success. Generally when we leave
   a compound statement, pop should be called. */
static bool scope_pop(parser_t *restrict p) {
    bool res = false;
    scope_t *scope = BUFFER_POP(&p->scopes, scope_t);
    if(scope == NULL) goto end;

    buffer_release(&scope->tdefs);
    buffer_release(&scope->vars);
    res = true;

end:
    return res;
}

/* Add a name to scope (typedefs or a variable). Name should be arena
   allocated. */
static int add_name(
    parser_t *restrict p,
    buffer_t *restrict list,
    const char *name
) {
    int res = STATUS_OK;
    if(list == NULL || name == NULL) {
        res = STATUS_INVARG;
        goto end;
    }
    res = buffer_add(list, &name);

end:
    return res;
}

/* Register a typedef names to current scope. */
static void register_typedef_name(parser_t *restrict p, const char *name) {
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    if(scope == NULL) goto fatal;

    status_t stat = add_name(p, &scope->tdefs, name);
    if(!STATUS_ISOK(stat)) goto fatal;
    goto out;

fatal:
    parser_fatal_error("could not register typedef name");
    /* unreachable. */

out:
    return;
}

/* Register a variable name to current scope. */
static void register_var_name(parser_t *restrict p, const char *name) {
    scope_t *scope = BUFFER_BACK(&p->scopes, scope_t);
    if(scope == NULL) goto fatal;

    status_t stat = add_name(p, &scope->vars, name);
    if(!STATUS_ISOK(stat)) goto fatal;
    goto out;

fatal:
    parser_fatal_error("could not register variable name");
    /* unreachable. */

out:
    return;
}

/* Register all the declaration identifier names to current scope. */
static void register_declaration_names(
    parser_t *restrict p, buffer_t *restrict init_decls,
    bool is_tdef
) {
    BUFFER_FOREACH(init_decls, init_declarator_t, i) {
        const char *name = get_declarator_name(&i->declarator);
        /* Abstract declarators. */
        if(name == NULL) continue;
        if(is_tdef) register_typedef_name(p, name);
        else register_var_name(p, name);
    }

out:
    return;
}

/* Register parameter names. */
static void register_param_names(
    parser_t *restrict p, declarator_t *restrict func_decl
) {
    direct_declarator_t *dd = func_decl ? func_decl->dd : NULL;
    /* The DD should be a function DD. */
    if(dd->kind != DD_KIND_FUNC) goto end;

    BUFFER_FOREACH(&dd->as.func.params, parameter_t, i) {
        const char *name = get_declarator_name(&i->declarator);
        if(name == NULL) continue;
        register_var_name(p, name);
    }

end:
    return;
}

/* Check if given buffer contains the given identifier. */
static bool name_contains(
    parser_t *restrict p,
    buffer_t *restrict tk_buff,
    int name
) {
    bool res = false;
    token_rest_t rest = REST(p, name);
    BUFFER_FOREACH(tk_buff, const char *, tk) {
        int length = strlen(tk);
        if(length != rest.loc.length) continue;
        if(ident_equal(tk, rest.start, length)) {
            res = true;
            goto end;
        }
    }

end:
    return res;
}

/* Returns true if the identifier is a typedef in any scope. */
static bool is_typedef_name(parser_t *restrict p, int name) {
    bool res = false;
    if(TK(p, name) != TOKEN_IDENT) goto end;

    /* Last element in the buffer is the current scope. Loop through all the
       scopes that came before including current scope. */
    BUFFER_FOREACH(&p->scopes, scope_t, sc) {
        if(name_contains(p, &sc->tdefs, name)) {
            res = true;
            goto end;
        }
        if(name_contains(p, &sc->vars, name)) {
            res = false;
            goto end;
        }
    }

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
    while(is_type_qual(TK(p, peek(p))))
        res |= type_qual_bit(TK(p, advance(p)));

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
static bool is_decl_spec(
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
static bool is_type_name(parser_t *restrict p, int tk) {
    return is_decl_spec(p, tk, false, false);
}

/* Parses type names. Used in type casting. */
static void parse_type_name(parser_t *restrict p, type_name_t *restrict type) {
    bool any_spec = parse_decl_spec(p, &type->spec, false, false);

    if(!any_spec) {
        parser_diag_tk(p, DIAG_ERR, peek(p), "failed to parse type names",
                                             "not a type name");
    }
    type->span = type->spec.span;

    switch (TK(p, peek(p))) {
    case TOKEN_ASTERISK:
    case TOKEN_LPAREN:
    case TOKEN_LSQUARE:
        parse_declarator(p, &type->abstract_declarator, true);
        type->span = span_combine(p, type->span,
            type->abstract_declarator.span);
        break;

    case TOKEN_RPAREN:
    case TOKEN_RBRACE:
    case TOKEN_SEMICOLON:
    case TOKEN_COMMA:
    default:
        /* Do nothing. */
        break;
    }

end:
    return;
}

/* Parses a single designator. */
static void parse_single_designator(
    parser_t *restrict p, designator_t *restrict desig
) {
    desig->span = span_from(p, peek(p));
    if(match(p, TOKEN_DOT)) {
        desig->kind = DESIG_KIND_FIELD;
        int last = expect(p, TOKEN_IDENT, "field name", "after '.'");
        token_rest_t rest = REST(p, last);
        desig->as.field = arena_strndup(p->arena, rest.start, rest.loc.length);
        desig->span = span_to(p, desig->span, last);
    }
    else if(match(p, TOKEN_LSQUARE)) {
        desig->kind = DESIG_KIND_INDEX;
        desig->as.index = parse_constant_expression(p);
        expect(p, TOKEN_RSQUARE, "']'", "at the end of designator");
        desig->span = span_combine(p, desig->span, desig->as.index->node.span);
    }

out:
    return;
}

/* Parses a designation. */
static designator_t *parse_designation(parser_t *restrict p) {
    designator_t *res = NULL;
    /* Designation is a list of designators. */
    while(check(p, TOKEN_DOT) || check(p, TOKEN_LSQUARE)) {
        designator_t *desig = ARENA_NEW(p->arena, designator_t);
        if(!desig)
            parser_fatal_error("failed to allocate memory to store designator");

        parse_single_designator(p, desig);
        desig->next = res;
        res = desig;
    }

    (void) expect(p, TOKEN_EQ, "'='", "at the end of designation");

out:
    return res;
}

/* Parses an initializer and/or initializer list. */
static void parse_initializer(
    parser_t *restrict p, initializer_t *restrict init
) {
    memset(init, 0, sizeof(*init));
    init->span = span_from(p, peek(p));

    /* "{" initializer-list "}" */
    if(match(p, TOKEN_LBRACE)) {
        init->kind = INIT_KIND_LIST;
        init->span = span_from(p, prev(p));

        status_t stat = BUFFER_CREATE(&init->as.items, init_item_t);
        if(!STATUS_ISOK(stat)) {
            parser_fatal_error("failed to create buffer to store "
                               "initializer list items");
        }

        do {
            if(check(p, TOKEN_RBRACE) || is_at_end(p)) break;

            init_item_t item;
            status_t stat;
            item.span = span_from(p, peek(p));
            /* Parse designation for the initializer list. */
            if(check(p, TOKEN_LSQUARE) || check(p, TOKEN_DOT)) {
                item.designation = parse_designation(p);
                if(parser_has_fatality(p)) goto end;
            }

            parse_initializer(p, &item.init);

            stat = buffer_add(&init->as.items, &item);
            if(!STATUS_ISOK(stat)) {
                parser_fatal_error("failed to push initializer list item "
                                   "to buffer");
            }
        } while(match(p, TOKEN_COMMA));

        init->span = span_to(p, init->span,
            expect(p, TOKEN_RBRACE, "'}'", "after initializer list"));
        
        stat = buffer_arena_migrate(&init->as.items, p->arena);
        if(!STATUS_ISOK(stat)) {
            parser_fatal_error("failed to migrate initializer list arena "
                               "to buffer");
        }
    } else {
        init->kind = INIT_KIND_EXPR;
        init->as.expr = parse_assignment_expression(p);
        init->span = span_combine(p, init->span, init->as.expr->node.span);
    }

end:
    return;
}

/* Creates expr_t in arena and initializes it. */
static expr_t *create_expr(
    parser_t *restrict p,
    expr_kind_t kind,
    span_t *restrict span
) {
    expr_t *ex = ARENA_NEW(p->arena, expr_t);
    if(ex == NULL) {
        parser_fatal_error("failed to create expr structure");
    }

    memset(ex, 0, sizeof(expr_t));
    ex->node.kind = NODE_KIND_EXPR;
    ex->node.span = span;
    ex->kind = kind;

    return ex;
}

/* Parses grouping/casting expressions. */
static expr_t *p_grouping_or_cast(parser_t *restrict p) {
    expr_t *res = NULL;
    /* Should be PREC_POSTFIX. */
    prec_t current_prec = get_rule(TK(p, prev(p)))->prec;

    /* If we are dealing with a cast and/or compound literal. */
    if(is_type_name(p, peek(p))) {
        type_name_t type;
        parse_type_name(p, &type);
        expect(p, TOKEN_RPAREN, "')'", "after cast");

        /* Compound expression. */
        if(check(p, TOKEN_LBRACE)) {
            res = create_expr(p, EXPR_KIND_COMPOUND_LITERAL, type.span);
            if(parser_has_fatality(p)) goto end;
            res->as.compound.type = type;
            parse_initializer(p, &res->as.compound.init);
            if(parser_has_fatality(p)) goto end;
            res->node.span = span_combine(p, res->node.span,
                res->as.compound.init.span);

            goto end;
        }

        /* (cast) cast-expression */
        res = create_expr(p, EXPR_KIND_CAST, type.span);
        if(parser_has_fatality(p)) goto end;
        res->as.cast.type = type;

        /* We can tolerate more unary expressions or successive casting.
            Hence, we need PREC_PREFIX (unary) precedence right now as
            there are not many infix operators that can be used during
            casting. */
        res->as.cast.expr = pratt_driver(p, current_prec - 1);
        if(parser_has_fatality(p)) goto end;
        res->node.span = span_combine(p, res->node.span,
            res->as.cast.expr->node.span);

        goto end;
    }

    /* Standard grouping expression. */
    res = create_expr(p, EXPR_KIND_GROUP, span_from(p, prev(p)));
    if(parser_has_fatality(p)) goto end;
    res->as.grouping.inner = parse_expression(p);
    if(parser_has_fatality(p)) goto end;
    int closing = expect(p, TOKEN_RPAREN, "')'", "after grouping");
    res->node.span = span_to(p, res->node.span, closing);

end:
    return res;
}

/* Parse unary operation. */
static expr_t *p_unary(parser_t *restrict p) {
    expr_t *res = create_expr(p, EXPR_KIND_UNARY, span_from(p, prev(p)));
    if(parser_has_fatality(p)) goto end;

    switch(TK(p, prev(p))) {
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
    res->as.unary.expr = pratt_driver(p, PREC_PREFIX);
    if(parser_has_fatality(p)) goto end;
    res->node.span = span_combine(p, res->node.span,
        res->as.unary.expr->node.span);

end:
    return res;
}

/* Parse sizeof. */
static expr_t *p_sizeof(parser_t *restrict p) {
    expr_t *res = create_expr(p, EXPR_KIND_SIZEOF_TYPE, span_from(p, prev(p)));
    if(parser_has_fatality(p)) goto end;
    /* sizeof (type-name) */
    if(check(p, TOKEN_LBRACE) && is_type_name(p, peek_n(p, 1))) {
        advance(p);

        parse_type_name(p, &res->as.sizeof_type.type);
        if(parser_has_fatality(p)) goto end;
        int last = expect(p, TOKEN_RBRACE, "')'", "after sizeof type");
        res->node.span = span_to(p, res->node.span, last);
    }

    res->kind = EXPR_KIND_SIZEOF_EXPR;
    /* sizeof unary-expression */
    res->as.inner = pratt_driver(p, PREC_PREFIX);
    if(parser_has_fatality(p)) goto end;
    res->node.span = span_combine(p, res->node.span, res->as.inner->node.span);

end:
    return res;
}

/* Returns the base of a number token. */
static base_t number_base(token_rest_t num) {
    base_t res = 0;

    const char *src = num.start;
    int length = num.loc.length;
    if(src[0] != '0' || length == 1) {
        res = BASE_DECIMAL;
        goto end;
    }

    switch(src[0]) {
    case 'x':
    case 'X':
        res = BASE_HEX; goto end;

    case 'b':
    case 'B':
        res = BASE_BINARY;

    default: break;
    }

    /* Floating-point constants beginning with 0 are decimal. */
    char ch;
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

/* Returns true if given character is hex value. */
static bool is_hex(char ch) {
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

/* Self explanatory, returns true if given character is octal digit. */
static bool is_oct(char ch) {
    return ch >= '0' && ch <= '7';
}

/* In C99 a number can only have atmost 3 suffixes (ull or ULL). */
#define MAX_NUMBER_SUFFIX_LENGTH    3
#define POSSIBLE_NUMBER_SUFFIXES    6
static const char *valid_suffixes[POSSIBLE_NUMBER_SUFFIXES] =
    { "f", "u", "l", "ul", "ll", "ull" };
static int valid_suffixes_length[POSSIBLE_NUMBER_SUFFIXES] =
    { 1, 1, 1, 2, 2, MAX_NUMBER_SUFFIX_LENGTH };
/* Parse number litaral. */
static expr_t *p_lit_num(parser_t *restrict p) {
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_from(p, prev(p)));
    if(parser_has_fatality(p)) goto end;

    int num = prev(p);
    token_rest_t rest = REST(p, num);
    res->as.literal.span = span_from(p, num);
    res->node.span = res->as.literal.span;

    /* Check for proper suffixes. */
    const char *const src = rest.start;
    int length = rest.loc.length;
    char ch = '\0';  /* null */
    int suffix_length = 0;
    for(int i = length - 1; ~i; i--) {
        if(suffix_length == MAX_NUMBER_SUFFIX_LENGTH) break;

        ch = src[i];
        if(ch == 'u' || ch == 'U' || ch == 'l' ||
           ch == 'L' || ch == 'f' || ch == 'F') suffix_length++;
        else break;
    }
    /* Validation. */
    if(suffix_length != 0) {
        const char *src_suff = src + length - suffix_length;
        const char *suff = NULL;
        bool suffix_match = false;  /* We have a valid suffix */
        for(int i = 0; i < POSSIBLE_NUMBER_SUFFIXES; i++) {
            if(suffix_length != valid_suffixes_length[i]) continue;

            suff = valid_suffixes[i];
            int j = 0;
            bool match = true;
            while(j < suffix_length) {
                ch = suff[j];
                if(src_suff[j] != ch && src_suff[j] != (ch ^ ' ')) {
                    match = false;
                    break;
                }
                j++;
            }

            if(match) { suffix_match = match; break; }
        }

        if(suffix_match == false) {
            parser_diag_tk(p, DIAG_ERR, num, "invalid number suffix '%.*s'",
                "expected a valid suffix here", suffix_length, src_suff);
            panic(p);
        }
    }

    base_t base = number_base(rest);
    bool got_dot = false;  /* float decimal dot '.' */
    bool got_exp = false;
    int digits_after_exp = 0;
    /* Headstart if we have number prefix. */
    int i = (base == BASE_OCTAL) +
        (base == BASE_HEX || base == BASE_BINARY);
    for(; i < length - suffix_length; i++) {
        ch = src[i];
        if(base == BASE_HEX) {
            if(ch == '.') {
                if(got_dot) {
                    parser_diag_tk(p, DIAG_ERR, num,
                        "too many decimal points '.' in a single "
                        "hexadecimal floating-point constant",
                        "expected a single decimal point here");
                    panic(p);
                    goto end;
                }

                got_dot = true;
            }
            else if(ch == 'p' || ch == 'P') {
                if(got_exp) {
                    parser_diag_tk(p, DIAG_ERR, num, 
                        "too many exponents 'p' or 'P' in a single hexadecimal "
                        "floating-point constant",
                        "expected a single exponent here");
                    panic(p);
                    goto end;
                }

                got_exp = true;
            }
            else if(ch == 'e' || ch == 'E') {
                parser_diag_tk(p, DIAG_ERR, num,
                    "invalid exponent '%c' in hexadecimal "
                    "floating-point constant, did you mean to use "
                    "'%c' instead?", ch, ch == 'e' ? 'p' : 'P');
                panic(p);
                goto end;
            }
            /* Check if the digit is valid. */
            else if(is_hex(ch)) digits_after_exp += got_exp;
            else {
                parser_diag_tk(p, DIAG_ERR, num,
                    "invalid digit '%c' in hexadecimal constant", ch);
                panic(p);
                goto end;
            }
        }
        else if(base == BASE_DECIMAL) {
            if(ch == '.') {
                if(got_dot) {
                    parser_diag_tk(p, DIAG_ERR, num, "too many decimal points '.' in a single "
                                     "floating-point constant");
                    panic(p);
                    goto end;
                }

                got_dot = true;
            }
            else if(ch == 'e' && ch == 'E') {
                if(got_exp) {
                    parser_diag_tk(p, DIAG_ERR, num, "too many exponents 'e' or 'E' in a single "
                                     "floating-point constant");
                    panic(p);
                    goto end;
                }

                got_exp = true;
            }
            else if(ch == 'p' || ch == 'P') {
                parser_diag_tk(p, DIAG_ERR, num, "invalid exponent '%c' in floating-point "
                                 "constant, did you mean to use '%c' instead?",
                    ch, ch == 'p' ? 'e' : 'E');
                panic(p);
                goto end;
            }
            else if(ch >= '0' && ch <= '9') digits_after_exp += got_exp;
            else {
                parser_diag_tk(p, DIAG_ERR, num, "invalid digit '%c' in constant", ch);
                panic(p);
                goto end;
            }
        }
        else if(base == BASE_OCTAL) {
            if(ch == '.' || ch == 'p' || ch == 'P' || ch == 'e' || ch == 'E') {
                parser_diag_tk(p, DIAG_ERR, num, "octals can only be integers");
                panic(p);
                goto end;
            }
            else if(!is_oct(ch)) {
                parser_diag_tk(p, DIAG_ERR, num, "invalid digit '%c' in octal constant", ch);
                panic(p);
                goto end;
            }
        }
        /* Binary constant. */
        else {
            if(ch == '.' || ch == 'p' || ch == 'P' || ch == 'e' || ch == 'E') {
                parser_diag_tk(p, DIAG_ERR, num, "binary constants should only be integers");
                panic(p);
                goto end;
            }
            else if(ch < '0' || ch > '1') {
                parser_diag_tk(p, DIAG_ERR, num, "invalid digit '%c' in binary constant", ch);
                panic(p);
                goto end;
            }
        }

        /* Adjacent separator. */
        if(ch == '\'' && i - 1 >= 0 && src[i - 1] == '\'') {
            parser_diag_tk(p, DIAG_ERR, num, "got adjacent digit separators ''");
            panic(p);
            goto end;
        }
    }

    if(got_exp && digits_after_exp == 0) {
        ch = base == BASE_HEX ? 'p' : 'e';
        parser_diag_tk(p, DIAG_ERR, num, "at least a single digit should follow '%c' or '%c' "
                         "exponent", ch, ch ^ ' ');
        panic(p);
        goto end;
    }

    if(base == BASE_HEX && got_dot && !got_exp) {
        parser_diag_tk(p, DIAG_ERR, num,
            "hexadecimal floating-point constant mandates exponent");
        panic(p);
        goto end;
    }

    /* If the number is floating point. */
    char *endptr;
    if(got_exp || got_dot) {
        res->as.literal.kind = LITERAL_KIND_FLOAT;
        float_suffix_t suffix = FLOAT_SUFFIX_NONE;
        ch = src[length - 1];
        if(ch == 'f' || ch == 'F')
            suffix = FLOAT_SUFFIX_F;
        else if(ch == 'l' || ch == 'L')
            suffix = FLOAT_SUFFIX_L;
        else {
            parser_diag_tk(p, DIAG_ERR, num,
                "invalid suffix '%.*s' for floating-point constant",
                suffix_length, src + length - suffix_length);
            panic(p);
            goto end;
        }

        errno = 0;
        res->as.literal.as.real.value = strtold(src, &endptr);
        res->as.literal.as.real.is_hex = base == BASE_HEX;
        res->as.literal.as.real.suffix = suffix;

        if(errno == ERANGE) {
            warn_at(p, num,
                "floating-point constant too %s, converging to '%.1llf'",
                res->as.literal.as.real.value == 0.0l ? "small" : "big",
                res->as.literal.as.real.value);
        }

        if(endptr != src + length - suffix_length) {
            parser_diag_tk(p, DIAG_ERR, num, "malformed floating-point constant");
            panic(p);
            goto end;
        }

        goto end;
    }

    /* Integer. */
    res->as.literal.as.integer.base = base;
    res->as.literal.as.integer.long_rank = 0;
    for(int i = length - suffix_length; i < length; i++) {
        ch = src[i];
        if(ch == 'u' || ch == 'U')
            res->as.literal.as.integer.is_unsigned = true;
        else if(ch == 'l' || ch == 'L')
            res->as.literal.as.integer.long_rank++;
    }

    if(
        suffix_length != 0 &&
        !res->as.literal.as.integer.is_unsigned &&
        !res->as.literal.as.integer.long_rank
    ) {
        error_at(p, num,
            "invalid suffix '%.*s' for integer constant",
            suffix_length, src + length - suffix_length);
        panic(p);
        goto end;
    }
    res->as.literal.as.integer.value = (base == BASE_BINARY) ?
        number_from_binary(src + 2, length - suffix_length - 2) :
        strtoull(src, &endptr, (int) base);

    if(errno == ERANGE) warn_at(p, num, "integer constant out of range");
    if(endptr != src + length - suffix_length) {
        error_at(p, num, "malformed integer constant");
        panic(p);
    }

end:
    return res;
}

/* Returns literal prefix while populating start and end string pionter. */
static string_ch_prefix_t string_ch_literal_prefix(
    parser_t *restrict p, token_rest_t rest,
    const char **start, const char **end, char quote
) {
    string_ch_prefix_t prefix = STRING_CH_PREFIX_NONE;
    const char *s = rest.start;
    const char *e = rest.start + (size_t) rest.loc.length;

    if(s < e && *s == 'L') { prefix = STRING_CH_PREFIX_WIDE; s++; }
    /* Starting quotation. */
    if(s < e && *s == quote) s++;  /* no need to throw error otherwise. */
    if(e > s && e[-1] == quote) e--;
    else error_at(p, prev(p), "expected terminating quote '%c'", quote);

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
    parser_t *restrict p,
    const char **start, const char *end,
    bool *bad, string_ch_prefix_t prefix
) {
    uint32_t res = 0;

    const char *s = *start;
    /* Consider case like this L'\' -> missing escape sequence. */
    if(s == end) {
        error_at(p, prev(p), "missing escape sequence after '\\'");
        *bad = true;
    }

    switch(*s++) {
    case '\'': res = (uint32_t) (unsigned char) '\''; goto end;
    case '"' : res = (uint32_t) (unsigned char) '"'; goto end;
    case '?' : res = (uint32_t) (unsigned char) '?'; goto end;
    case '\\': res = (uint32_t) (unsigned char) '\\'; goto end;
    case 'a' : res = (uint32_t) (unsigned char) '\a'; goto end;
    case 'b' : res = (uint32_t) (unsigned char) '\b'; goto end;
    case 'f' : res = (uint32_t) (unsigned char) '\f'; goto end;
    case 'n' : res = (uint32_t) (unsigned char) '\n'; goto end;
    case 'r' : res = (uint32_t) (unsigned char) '\r'; goto end;
    case 't' : res = (uint32_t) (unsigned char) '\t'; goto end;
    case 'v' : res = (uint32_t) (unsigned char) '\v'; goto end;

    /* \xFFFFFFF... consume all hex digits after it. */
    case 'x': {
        int count = 0;
        while(s < end && is_hex(*s)) {
            res = (res << 0x04) | (hex_val(*s) & 0x0F);
            s++, count++;
        }

        /* 2 hex for 1 byte and 8 hex for 4 byte. */
        if(
            (prefix == STRING_CH_PREFIX_NONE && count > 2) ||
            (prefix == STRING_CH_PREFIX_WIDE && count > 8)
        ) { error_at(p, prev(p), "hex escape sequence is out of range"); }
    } break;

    /* 16-bit UCN-4. */
    case 'u': {
        int i = 0;
        const char *cursor_start = s - 1;  /* include '\' */
        while(i++ < 4 && s < end) {
            if(is_hex(*s)) {
                res = (res << 0x04) | (hex_val(*s) & 0x0F);
                s++;
            } else {
                warn_at(p, prev(p), "invalid UCN-4 character '%c'", *s);
                *bad = true;
                break;
            }
        }

        if(i != 4) {
            error_at(p, prev(p), "incomplete UCN-4 '%.*s'",
                (size_t) (s - cursor_start), cursor_start);
            *bad = true;
        }
    } break;

    /* 32-bit UCN-8. */
    case 'U': {
        int i = 0;
        const char *cursor_start = s - 1;  /* include '\' */
        while(i++ < 8 && s < end) {
            if(is_hex(*s)) {
                res = (res << 0x04) | (hex_val(*s) & 0x0F);
                s++;
            } else {
                warn_at(p, prev(p), "invalid UCN-8 character '%c'", *s);
                *bad = true;
                break;
            }
        }

        if(i != 8) {
            error_at(p, prev(p), "incomplete UCN-8 '%.*s'",
                (size_t) (s - cursor_start), cursor_start);
            *bad = true;
        }
    } break;

    default: break;
    }

    /* Octal. */
    if(is_oct(*s)) {
        for(int i = 0; i < 3; i++, s++) {
            if(is_oct(*s))
                res = (res << 0x03) | ((uint32_t) (*s - '0') & 0x07);
            else break;
        }
    } else {
        warn_at(p, prev(p), "unrecognized escape sequence '\\%c'", *s);
        res = (uint32_t) (unsigned char) *s;
    }

end:
    *start = s;
    return res;
}

/* Parses a string. */
static expr_t *p_lit_str(parser_t *restrict p) {
    int tok = prev(p);
    token_rest_t rest = REST(p, tok);
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_from(p, tok));
    if(parser_has_fatality(p)) goto end;

    /* "Hello " L"World" should produce L"Hello World". */
    string_ch_prefix_t prefix = STRING_CH_PREFIX_NONE;
    int n = 0;
    size_t total_length = 1;  /* with termination character */
    do {
        /* Two '"' character (-2). */
        total_length += rest.loc.length - 2;
        if(rest.start[0] == 'L') {
            prefix = STRING_CH_PREFIX_WIDE;
            total_length--;  /* reduce length for 'L' */
        }

        rest = REST(p, peek_n(p, n));
    } while(TK(p, n++) == TOKEN_STRING);

    int elem_size = (prefix == STRING_CH_PREFIX_WIDE) ?
        sizeof(uint32_t) :
        sizeof(char);

    uint8_t *bytes = arena_calloc(p->arena, total_length, elem_size, 8);
    if(bytes == NULL) {
        parser_fatal_error(STATUS_NOMEM, peek(p),
            "failed to allocate string buffer in arena");
        goto end;
    }

    /* Now process the strings. */
    size_t count = 0;
    bool malformed = false;
    while(check(p, TOKEN_STRING)) {
        tok = advance(p);
        const char *start, *end;
        (void) string_ch_literal_prefix(p, tok, &start, &end, '"');

        bool bad = false;
        while(start < end) {
            char ch = *start++;
            if(prefix == STRING_CH_PREFIX_WIDE) {
                uint32_t value = 0;
                if(ch == '\\')
                    value = decode_escape(p, &start, end, &bad, prefix);
                else value = (uint32_t) (unsigned char) ch;

                ((uint32_t *) bytes)[count] = value;
            } else {
                char value;
                if(ch == '\\')
                    value = (char) decode_escape(p, &start, end, &bad, prefix);
                else value = (char) ch;

                ((char *) bytes)[count] = value;
            }

            count++;
        }

        if(bad) { malformed = true; }
    }

    /* Add termination character. */
    if(prefix == STRING_CH_PREFIX_WIDE)
        ((uint32_t *) bytes)[count] = '\0';
    else ((char *) bytes)[count] = '\0';

    res->as.literal.as.str.bytes = bytes;
    res->as.literal.as.str.len = count;
    res->as.literal.as.str.prefix = prefix;
    res->as.literal.as.str.malformed = malformed;

end:
    return res;
}

/* Parses a character. */
static expr_t *p_lit_char(parser_t *restrict p) {
    token_t chr = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_LITERAL, span_from(chr));
    if(parser_has_fatality(p)) goto end;

    const char *start, *end;
    string_ch_prefix_t prefix = string_ch_literal_prefix(p, chr, &start,
        &end, '\'');
    res->as.literal.as.ch.prefix = prefix;

    int count = 0;
    bool bad = false;
    uint32_t value = 0;
    while(start < end) {
        char ch = *start++;
        /* Pack in 32-bit integer for ordinary (non-wide) character. */
        if(prefix == STRING_CH_PREFIX_NONE) {
            uint32_t walk_with_me_crimson_day;
            if(ch == '\\') {
                walk_with_me_crimson_day = decode_escape(p, &start, end, &bad,
                    prefix);
            } else walk_with_me_crimson_day = (uint32_t) (unsigned char) ch;

            value = (value << 0x08) | (walk_with_me_crimson_day & 0xFF);
        } else {
            /* For wide multi-character literals, only the final character
               is taken into account. */
            if(ch == '\\') value = decode_escape(p, &start, end, &bad, prefix);
            else value = (uint32_t) (unsigned char) ch;
        }

        count++;
    }

    if(count == 0) error_at(p, chr, "empty %scharacter constant",
        prefix == STRING_CH_PREFIX_WIDE ? "wide " : "");

    if(count > 1 && prefix == STRING_CH_PREFIX_NONE)
        warn_at(p, chr, "multi-character char constant");

    if(count > 4 && prefix == STRING_CH_PREFIX_NONE) {
        error_at(p, chr,
            "multi-character constant literal with %d characters exceeds "
            "'unsigned int' of size 4 bytes", count);
    }

    if(count > 1 && prefix == STRING_CH_PREFIX_WIDE) {
        error_at(p, chr,
            "wide character literals should not contain multiple characters");
    }

    if(bad) {
        error_at(p, chr, "malformed character");
    }

    res->as.literal.as.ch.malformed = (count == 0) || bad;
    res->as.literal.as.ch.multi = count > 1;
    res->as.literal.as.ch.value = value;

end:
    return res;
}

/* Parses identifier literal. */
static expr_t *p_lit_ident(parser_t *restrict p) {
    token_t name = prev(p);
    expr_t *res = create_expr(p, EXPR_KIND_IDENT, span_from(name));
    if(parser_has_fatality(p)) goto end;
    res->as.ident = name;

end:
    return res;
}

/* Function call. */
static expr_t *i_call(parser_t *restrict p, expr_t *restrict callee) {
    expr_t *res = create_expr(p, EXPR_KIND_CALL, callee->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.call.callee = callee;

    /* Parse arguments. */
    status_t stat;
    if(!STATUS_ISOK(stat = BUFFER_CREATE(&res->as.call.args, expr_t *))) {
        parser_fatal_error(stat, prev(p),
            "failed to create buffer for call arguments");
        goto end;
    }

    if(!check(p, TOKEN_RPAREN)) {
        do {
            expr_t *res = parse_assignment_expression(p);
            if(parser_has_fatality(p)) goto end;
            if(!STATUS_ISOK(stat = buffer_add(&res->as.call.args, &res))) {
                parser_fatal_error(stat, prev(p),
                    "failed to push call arguments to buffer");
                goto end;
            }
        } while(match(p, TOKEN_COMMA));
    }

    if(!STATUS_ISOK(
        stat = buffer_arena_migrate(&res->as.call.args, p->arena)
    )) {
        parser_fatal_error(stat, prev(p),
            "failed to migrate call argument buffer to arena");
        goto end;
    }

    token_t closing = expect(p, TOKEN_RPAREN, "')' at the end of call");
    res->node.span = span_to(res->node.span, closing);

end:
    return res;
}

/* Buffer/array index. */
static expr_t *i_index(parser_t *restrict p, expr_t *restrict buff) {
    expr_t *res = create_expr(p, EXPR_KIND_INDEX, buff->node.span);
    if(parser_has_fatality(p)) goto out;
    res->as.index.idx = parse_expression(p);
    token_t last = expect(p, TOKEN_RSQUARE, "']' after indexing");
    res->as.index.buffer = buff;
    res->node.span = span_to(res->node.span, last);

out:
    return res;
}

/* Get a member from a object (and/or object pointer). */
static expr_t *i_member(parser_t *restrict p, expr_t *restrict obj) {
    expr_t *res = create_expr(p, EXPR_KIND_MEMBER, obj->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.member.arrow = prev(p).type == TOKEN_ARROW;
    res->as.member.field = expect(p, TOKEN_IDENT, "field name");
    res->as.member.obj = obj;
    res->node.span = span_to(res->node.span, res->as.member.field);

end:
    return res;
}

/* Parses comma expression. */
static expr_t *i_comma(parser_t *restrict p, expr_t *restrict lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_COMMA, lhs->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.comma.lhs = lhs;
    res->as.comma.rhs = pratt_driver(p, get_rule(prev(p).type)->prec + 1);
    res->node.span = span_combine(res->node.span, res->as.comma.rhs->node.span);

end:
    return res;
}

/* Parses ternary conditional ? : operator. */
static expr_t *i_conditional(parser_t *restrict p, expr_t *restrict cond) {
    expr_t *res = create_expr(p, EXPR_KIND_COND, cond->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.conditional.cond = cond;
    res->as.conditional.then = parse_expression(p);
    if(parser_has_fatality(p)) goto end;

    expect(p, TOKEN_COLON, "':' in conditional expression");
    /* C grammar strictly requires this to be a conditional expression. */
    res->as.conditional.otherwise = pratt_driver(p, PREC_COND);
    if(parser_has_fatality(p)) goto end;
    res->node.span = span_combine(res->node.span,
        res->as.conditional.otherwise->node.span);

end:
    return res;
}

/* Parse binary operator. */
static expr_t *i_binary(parser_t *restrict p, expr_t *restrict lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_BINARY, lhs->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.binary.lhs = lhs;

    token_type_t prev_type = prev(p).type;
    switch(prev_type) {
    case TOKEN_PLUS: res->as.binary.kind = BINARY_KIND_ADD; break;
    case TOKEN_MINUS: res->as.binary.kind = BINARY_KIND_SUB; break;
    case TOKEN_PERCENT: res->as.binary.kind = BINARY_KIND_MOD; break;
    case TOKEN_SHL: res->as.binary.kind = BINARY_KIND_SHL; break;
    case TOKEN_SLASH: res->as.binary.kind = BINARY_KIND_DIV; break;
    case TOKEN_ASTERISK: res->as.binary.kind = BINARY_KIND_MUL; break;
    case TOKEN_SHR: res->as.binary.kind = BINARY_KIND_SHR; break;
    case TOKEN_LT: res->as.binary.kind = BINARY_KIND_LT; break;
    case TOKEN_GT: res->as.binary.kind = BINARY_KIND_GT; break;
    case TOKEN_LE: res->as.binary.kind = BINARY_KIND_LE; break;
    case TOKEN_GE: res->as.binary.kind = BINARY_KIND_GE; break;
    case TOKEN_EQ: res->as.binary.kind = BINARY_KIND_EQ; break;
    case TOKEN_NE: res->as.binary.kind = BINARY_KIND_NE; break;
    case TOKEN_AND: res->as.binary.kind = BINARY_KIND_BITAND; break;
    case TOKEN_OR: res->as.binary.kind = BINARY_KIND_BITOR; break;
    case TOKEN_XOR: res->as.binary.kind = BINARY_KIND_BITXOR; break;
    case TOKEN_LOGAND: res->as.binary.kind = BINARY_KIND_LOGAND; break;
    case TOKEN_LOGOR: res->as.binary.kind = BINARY_KIND_LOGOR; break;
    default: break;
    }

    res->as.binary.rhs = pratt_driver(p, get_rule(prev_type)->prec + 1);
    if(parser_has_fatality(p)) goto end;
    res->node.span = span_combine(res->node.span,
        res->as.binary.rhs->node.span);

end:
    return res;
}

/* Parse postfix operation (++, --). */
static expr_t *i_postfix(parser_t *restrict p, expr_t *restrict subject) {
    expr_t *res = create_expr(p, EXPR_KIND_POST_INC, subject->node.span);
    if(parser_has_fatality(p)) goto end;
    res->as.inner = subject;

    token_t prev_tok = prev(p);
    switch(prev_tok.type) {
    case TOKEN_INC: res->kind = EXPR_KIND_POST_INC; break;
    case TOKEN_DEC: res->kind = EXPR_KIND_POST_DEC; break;
    default: res->kind = EXPR_KIND_NONE; break;
    }
    res->node.span = span_to(res->node.span, prev_tok);

end:
    return res;
}

/* Parse assignment expressions. */
static expr_t *i_assign(parser_t *restrict p, expr_t *lhs) {
    expr_t *res = create_expr(p, EXPR_KIND_ASSIGN, lhs->node.span);
    if(parser_has_fatality(p)) goto out;
    res->as.assign.lhs = lhs;

    token_type_t prev_type = prev(p).type;
    switch(prev_type) {
    case TOKEN_ASGN: res->as.assign.kind = ASSIGN_KIND_ASGN; break;
    case TOKEN_ADDASGN: res->as.assign.kind = ASSIGN_KIND_ADD; break;
    case TOKEN_SUBASGN: res->as.assign.kind = ASSIGN_KIND_SUB; break;
    case TOKEN_MULASGN: res->as.assign.kind = ASSIGN_KIND_MUL; break;
    case TOKEN_DIVASGN: res->as.assign.kind = ASSIGN_KIND_DIV; break;
    case TOKEN_MODASGN: res->as.assign.kind = ASSIGN_KIND_MOD; break;
    case TOKEN_SHLASGN: res->as.assign.kind = ASSIGN_KIND_SHL; break;
    case TOKEN_SHRASGN: res->as.assign.kind = ASSIGN_KIND_SHR; break;
    case TOKEN_ANDASGN: res->as.assign.kind = ASSIGN_KIND_AND; break;
    case TOKEN_XORASGN: res->as.assign.kind = ASSIGN_KIND_XOR; break;
    case TOKEN_ORASGN: res->as.assign.kind = ASSIGN_KIND_OR; break;
    default: res->as.assign.kind = ASSIGN_KIND_NONE; break;
    }

    /* Assignment expressions should have right associative. E.g.
       a = b = c = d should be
       (a = (b = (c = d))).
       precedence + 1 -> left hand side associativity.
       same or lower precedence -> right hand side associativity. */
    /* No need to go lower precedence here. There shouldn't be any comma
       expression. */
    res->as.assign.rhs = pratt_driver(p, get_rule(prev_type)->prec);
    res->node.span = span_combine(res->node.span,
        res->as.assign.rhs->node.span);

out:
    return res;
}

/* The Vaughan Pratt parsing driver. Parses a portion of expression based on
   the precedence. */
static expr_t *pratt_driver(parser_t *restrict p, prec_t precedence) {
    expr_t *lhs = NULL;
    advance(p);

    prefix_fn prefix = get_rule(prev(p).type)->prefix;
    if(!prefix) {
        error_at(p, prev(p), "expected expression");
        panic(p);
        goto out;
    }

    lhs = prefix(p);
    if(parser_has_fatality(p)) goto out;
    synchronize_expression_prefix(p);

    /* Parse infix operators. */
    parse_rule_t *rule;
    while(precedence <= (rule = get_rule(peek(p).type))->prec) {
        advance(p);

        infix_fn infix = rule->infix;
        if(!infix) {
            error_at(p, prev(p), "expected expression operator");
            panic(p);
            goto out;
        }

        lhs = infix(p, lhs);
        if(parser_has_fatality(p)) goto out;
        synchronize_expression_infix(p);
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
    bool report_after_variadic = false;
    bool any_type_specifier = false;  /* Atleast one type specifier. */
    decl_spec_t spec;
    int param_count = 0;

    /* Material C supports multi-parameter declaration under single type
       specifier. E.g. int some_func(int a, b, c) {}. */
    do {
        parameter_t param = { 0 };
        status_t stat;
        param.name = foobar;

        /* If we encounter a variadic (...) parameter. */
        if(match(p, TOKEN_ELLIPSIS)) {
            if(param_count == 0) error_at(p, prev(p),
                "variable arguments must be preceded by at least one named "
                "parameter");
            if(got_variadic) error_at(p, prev(p),
                "attempt to use multiple variadic parameters in one function");

            param.kind = PARAM_KIND_VARIADIC;
            param.span = span_from(prev(p));

            if(!STATUS_ISOK(
                stat = buffer_add(param_buff, &param)
            )) {
                parser_fatal_error(stat, prev(p),
                    "failed to push variadic parameter to buffer");
                goto end;
            }
            /* The final parameter in a fn is variadic. */
            got_variadic = report_after_variadic = true;
        }

        /* Ordinary parameters. */
        param.kind = PARAM_KIND_DECL;
        /* Parse new decl spec. */
        if(is_type_name(p, peek(p))) {
            parse_decl_spec(p, &spec, false, false);
            if(parser_has_fatality(p)) goto end;
            param.span = spec.span;
            any_type_specifier = true;
        }
        else if(!any_type_specifier) {
            error_at(p, peek(p), "expected a type specifier");
            goto end;
        }
        /* Otherwise use previous type spec. */
        else param.span = span_from(peek(p));

        parse_declarator(p, &param.declarator, true);
        if(parser_has_fatality(p)) goto end;
        param.span = span_combine(param.span, param.declarator.span);

        /* If we already parsed a variadic parameter before. */
        if(report_after_variadic) {
            warn_at(p, prev(p),
                "parameters after variadic parameter will be ignored");
            report_after_variadic = false;  /* already reported */
            continue;
        }

        /* Push parameter to the list. */
        if(!STATUS_ISOK(
            stat = buffer_add(param_buff, &param)
        )) {
            parser_fatal_error(stat, prev(p),
                "failed to push parameter to buffer");
            goto end;
        }
    } while(++param_count && match(p, TOKEN_COMMA));

end:
    return;
}

/* Parse K&R style parameter declaration. */
static void parse_kr_parameter_declarations(
    parser_t *restrict p, buffer_t *restrict old_style_buff
) {
    decl_spec_t spec;
    while(!check(p, TOKEN_LBRACE)) {
        bool spec_in_span = parse_decl_spec(p, &spec, false, false);
        if(parser_has_fatality(p)) goto end;

        if(!spec_in_span)
            error_at(p, peek(p), "expected a type specifier");

        do {
            parameter_t param = { 0 };
            param.name = foobar;

            /* Now it's an ordinary parameter. */
            error_at(p, peek(p), "expected a type specifier");
            param.kind = PARAM_KIND_DECL;
            parse_declarator(p, &param.declarator, true);
            if(parser_has_fatality(p)) goto end;

            if(spec_in_span) {
                param.span = span_combine(spec.span, param.declarator.span);
                spec_in_span = false;
            } else param.span = param.declarator.span;

            /* Push parameter to the list. */
            status_t stat;
            if(!STATUS_ISOK(
                stat = buffer_add(old_style_buff, &param)
            )) {
                parser_fatal_error(stat, prev(p),
                    "failed to push K&R parameter declaration to buffer");
                goto end;
            }
        } while(match(p, TOKEN_COMMA));

        /* We expect a semicolon. */
        if(!match(p, TOKEN_SEMICOLON))
            error_at(p, peek(p), "expected a ';' at the end of K&R parameter "
                "declaration");
    }

end:
    return;
}

/* Parses an enum tag. */
static void parse_enum_spec(parser_t *restrict p, tag_spec_t *restrict tag) {
    tag->kind = TAG_KIND_ENUM;
    tag->span = span_from(advance(p));  /* 'enum' keyword */

    if(check(p, TOKEN_IDENT)) {
        tag->name = advance(p);
        tag->has_name = true;
        tag->span = span_to(tag->span, tag->name);
    }

    status_t stat;
    int total_enums = 0;
    if(match(p, TOKEN_LBRACE)) {
        if(!STATUS_ISOK(stat = BUFFER_CREATE(&tag->items, enum_item_t))) {
            parser_fatal_error(stat, prev(p),
                "failed to create buffer to store enumerators");
            goto out;
        }

        do {
            enum_item_t item;
            item.name = expect(p, TOKEN_IDENT,
                "identifier as enumaration constant");
            item.span = span_from(item.name);

            if(match(p, TOKEN_ASGN)) {
                item.value = parse_constant_expression(p);
                if(parser_has_fatality(p)) goto out;
                item.span = span_combine(item.span, item.value->node.span);
            }

            if(!STATUS_ISOK(stat = buffer_add(&tag->items, &item))) {
                parser_fatal_error(stat, prev(p),
                    "failed to push enumerator to buffer");
                goto out;
            }

            /* Final comma at the end is perfectly valid syntax. */
            if(!check(p, TOKEN_RBRACE) && !match(p, TOKEN_COMMA)) {
                token_t cur = peek(p);
                error_at(p, cur,
                    "expected a ',' after enumerator, got '%.*s'",
                    cur.length, cur.start);
                panic(p);
            }
        } while(++total_enums && !check(p, TOKEN_RBRACE) && !is_at_end(p));

        token_t last = expect(p, TOKEN_RBRACE, "'}' at the end of enum");
        tag->span = span_to(tag->span, last);

        /* Migrate to arena. */
        if(!STATUS_ISOK(stat = buffer_arena_migrate(&tag->items, p->arena))) {
            parser_fatal_error(stat, prev(p),
                "failed to migrate enumerator buffer to arena");
            goto out;
        }
    }
    else if(!tag->has_name) {
        error_at(p, peek(p), "anonymous enum must have members");
        panic(p);
    }

    if(total_enums == 0) error_at(p, prev(p), "empty enumerators are invalid");

out:
    return;
}

/* Parses a structure or union. */
static void _or_union_spec(
    parser_t *restrict p, tag_spec_t *restrict tag
) {
    token_t key = advance(p);  /* 'struct'/'union' keyword */
    tag->kind = key.type == TOKEN_STRUCT ? TAG_KIND_STRUCT : TAG_KIND_UNION;
    const char *kind = key.type == TOKEN_STRUCT ? "struct" : "union";
    tag->span = span_from(key);

    if(match(p, TOKEN_IDENT)) {
        tag->name = prev(p);
        tag->has_name = true;
        tag->span = span_to(tag->span, tag->name);
    }

    status_t stat;
    int total_fields = 0;
    if(match(p, TOKEN_LBRACE)) {
        if(!STATUS_ISOK(
            stat = BUFFER_CREATE(&tag->items, struct_union_field_t)
        )) {
            parser_fatal_error(stat, prev(p),
                tag->kind == TAG_KIND_STRUCT ?
                "failed to create buffer to store struct fields" :
                "failed to create buffer to store union fields");
            goto out;
        }

        do {
            decl_spec_t spec;
            bool any_spec_found = parse_decl_spec(p, &spec, false, false);
            if(parser_has_fatality(p)) goto out;
            if(!any_spec_found && !check(p, TOKEN_RBRACE)) {
                error_at(p, peek(p), "expected a type specifier and/or "
                                     "qualifier");
                panic(p);
            }

            if(match(p, TOKEN_SEMICOLON)) {
                if(any_spec_found) {
                    warn_at(p, prev(p), "%s member declaration does not "
                                        "declare anything", kind);
                } else warn_at(p, prev(p), "extra ';' in %s", kind);
                continue;
            }

            do {
                struct_union_field_t field;
                field.spec = spec;
                field.span = spec.span;

                if(!check(p, TOKEN_COLON)) {
                    parse_declarator(p, &field.declarator, false);
                    if(parser_has_fatality(p)) goto out;
                    field.span = span_combine(field.span,
                        field.declarator.span);
                }

                if(match(p, TOKEN_COLON)) {
                    if(check(p, TOKEN_SEMICOLON) || check(p, TOKEN_COMMA)) {
                        error_at(p, peek(p), "expected bit width expression");
                        panic(p);
                    }

                    field.bit_width = parse_constant_expression(p);
                    if(parser_has_fatality(p)) goto out;
                    if(field.bit_width) field.span = span_combine(field.span,
                        field.bit_width->node.span);
                }

                if(!match(p, TOKEN_COMMA) && !check(p, TOKEN_SEMICOLON)) {
                    error_at(p, peek(p), "expected ';' or ','");
                    panic(p);
                }

                if(!STATUS_ISOK(stat = buffer_add(&tag->items, &field))) {
                    parser_fatal_error(stat, prev(p),
                        tag->kind == TAG_KIND_STRUCT ?
                        "failed to push struct field item to buffer" :
                        "failed to push union field item to buffer");
                    goto out;
                }
            } while(++total_fields && !check(p, TOKEN_SEMICOLON));

            if(!check(p, TOKEN_RBRACE) && !match(p, TOKEN_SEMICOLON)) {
                token_t cur = peek(p);
                error_at(p, cur,
                    "expected a ';' after %s field, got '%.*s'", kind,
                    cur.length, cur.start);
                panic(p);
            }

            tag->span = span_to(tag->span, prev(p));
        } while(!check(p, TOKEN_RBRACE) && !is_at_end(p));

        token_t last = expect(p, TOKEN_RBRACE,
            tag->kind == TAG_KIND_STRUCT ?
            "'}' at the end of struct" :
            "'}' at the end of union");
        tag->span = span_to(tag->span, last);
        /* Now the struct/union is complete. */
        tag->complete = true;

        /* Migrate to arena. */
        if(!STATUS_ISOK(stat = buffer_arena_migrate(&tag->items, p->arena))) {
            parser_fatal_error(stat, prev(p),
                tag->kind == TAG_KIND_STRUCT ?
                "failed to migrate struct buffer to arena" :
                "failed to migrate union buffer to arena");
            goto out;
        }
    }
    else if(!tag->has_name) {
        error_at(p, peek(p), "expected '{' after '%s', anonymous %s must have "
                             "members", kind, kind);
        panic(p);
    }

    if(tag->complete && total_fields == 0)
        warn_at(p, prev(p), "empty %s with no members", kind);

out:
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
    spec->tdef_name = foobar;
    spec->span.first = peek(p);
    spec->span.last = peek(p);

    while(!is_at_end(p)) {
        token_t tok = peek(p);
        /* For storage types such as static, extern etc. */
        if(allow_storage && is_storage_class(tok.type)) {
            storage_class_t bit = storage_class_bit(tok.type);
            if(spec->storage & bit) {
                error_at(p, tok, "duplicate storage class '%.*s'",
                    tok.length, tok.start);
            } else spec->storage |= bit;
            spec->span.last = advance(p);
        }
        /* Function specifiers such as inline. */
        else if(allow_fn && is_func_spec(tok.type)) {
            func_spec_t bit = func_spec_bit(tok.type);
            if(spec->func_spec & bit) {
                error_at(p, tok, "duplicate function specifier '%.*s'",
                    tok.length, tok.start);
            } else spec->func_spec |= bit;
            spec->span.last = advance(p);
        }
        /* Type qualifers such as const, volatine etc. */
        else if(is_type_qual(tok.type)) {
            type_quals_t bit = type_qual_bit(tok.type);
            if(spec->type_quals & bit) {
                error_at(p, tok, "duplicate type qualifier '%.*s'",
                    tok.length, tok.start);
            } spec->type_quals |= bit;
            spec->span.last = advance(p);
        }
        /* Builtin types, int, char, short etc. */
        else if(is_builtin_type(tok.type)) {
            types_t bit = types_bit(tok.type);
            /* For long long. */
            if(tok.type == TOKEN_LONG) {
                if(spec->types & TYPE_LONGLONG) {
                    error_at(p, tok, "'long long long' is too long for MatC");
                }
                else if(spec->types & TYPE_LONG) {
                    spec->types &= ~TYPE_LONG;
                    spec->types |= TYPE_LONGLONG;
                }
            }
            else if(spec->types & bit) {
                error_at(p, tok, "duplicate built-in type specifier '%.*s'",
                    tok.length, tok.start);
            } else spec->types |= bit;
            spec->span.last = advance(p);
        }
        /* struct or union */
        else if(
            tok.type == TOKEN_UNION ||
            tok.type == TOKEN_STRUCT ||
            tok.type == TOKEN_ENUM
        ) {
            /* We already got a tag type, can't have more. */
            if(spec->tag_spec.kind != TAG_KIND_NONE) {
                token_t name = spec->tag_spec.name;
                error_at(p, tok,
                    "attempt to use multiple tags in a single specifier, "
                    "previous tag '%s %.*s'",
                    tag_names[spec->tag_spec.kind - 1],
                    name.type != TOKEN_FOOBAR ? name.length : 10,
                    name.type != TOKEN_FOOBAR ? name.start : "anonymous"
                );
            }
            else if(tok.type == TOKEN_ENUM) parse_enum_spec(p, &spec->tag_spec);
            else _or_union_spec(p, &spec->tag_spec);

            if(parser_has_fatality(p)) goto out;
            spec->span = span_combine(spec->span, spec->tag_spec.span);
        }
        /* <typedef-ident> x; */
        else if(is_typedef_name(p, tok)) {
            if(spec->tdef_name.type != TOKEN_FOOBAR) {
                error_at(p, tok, "multiple typedef type, type already in use "
                    "'%.*s'", spec->tdef_name.length, spec->tdef_name.start);
            } else spec->tdef_name = peek(p);
            spec->span.last = advance(p);
        } else break;

        any = true;
    }

out:
    return any;
}

/* Parse pointers in a declarator with type qualifiers. */
static pointer_t *parse_pointer(parser_t *restrict p) {
    pointer_t *head = NULL, *tail = NULL;
    while(match(p, TOKEN_ASTERISK)) {
        pointer_t *ptr = ARENA_NEW(p->arena, pointer_t);
        if (!ptr) {
            parser_fatal_error(STATUS_NOMEM, prev(p),
                "could not parse pointer");
            goto end;
        }

        ptr->span = span_from(prev(p));
        /* Pointers can have type qualifiers. */
        token_t tk = peek(p);
        while(is_type_qual(tk.type)) {
            ptr->quals |= type_qual_bit(tk.type);
            ptr->span = span_to(ptr->span, advance(p));
        }

        if(tail) tail->next = ptr;
        else head = ptr;
        tail = ptr;
    }

end:
    return head;
}

/* Wrapper to construct a reversed linked list of direct declarators. */
static direct_declarator_t *wrap_direct_declarator(
    parser_t *restrict p, direct_declarator_t * restrict base,
    direct_declarator_kind_t kind,
    token_t first
) {
    direct_declarator_t *dd = ARENA_NEW(p->arena, direct_declarator_t);
    if(dd == NULL) {
        parser_fatal_error(STATUS_NOMEM, prev(p),
            "could not allocate memory for direct declarator structure");
        goto end;
    }
    dd->kind = kind;
    dd->base = base;
    dd->span = base ? base->span : span_from(first);

end:
    return dd;
}

/* Parse direct (abstract) declarator. */
static direct_declarator_t *parse_direct_declarator(
    parser_t *restrict p,
    bool is_daddy  /* Parse DD as direct abstract declarator (DAD :3). */
) {
    direct_declarator_t *res = NULL;

    token_t first = peek(p);
    /* Just a single identifier, e.g. int x; */
    if(check(p, TOKEN_IDENT)) {
        res = ARENA_NEW(p->arena, direct_declarator_t);
        if(res == NULL) {
            parser_fatal_error(STATUS_NOMEM, peek(p),
                "could not allocate memory for direct declarator structure");
            goto end;
        }

        res->kind = DD_KIND_IDENT;
        res->as.ident = advance(p);
        res->span = span_from(res->as.ident);
    }
    /* DD like int (*x)(int, int) or float (*x)[10]. */
    else if(match(p, TOKEN_LPAREN)) {
        token_t left = prev(p);
        declarator_t declarator;
        parse_declarator(p, &declarator, is_daddy);
        if(parser_has_fatality(p)) goto end;

        token_t right = expect(p, TOKEN_RPAREN,
            is_daddy ?
            "')' in a direct abstract declarator" :
            "')' in a direct declarator");

        res = ARENA_NEW(p->arena, direct_declarator_t);
        if(res == NULL) {
            parser_fatal_error(STATUS_NOMEM, declarator.span.last,
                "could not allocate memory for direct declarator structure");
            goto end;
        }
        res->kind = DD_KIND_PAREN;
        res->as.paren = declarator;
        res->span = span_to(span_from(left), right);
    }
    /* Parameter types might not have any declarator at all, e.g.
       int some_func(int *); this declarator is known as direct abstract
       declarator. */
    else if(is_daddy) {
        res = ARENA_NEW(p->arena, direct_declarator_t);
        if(res == NULL) {
            parser_fatal_error(STATUS_NOMEM, prev(p),
                "could not allocate memory for direct abstract declarator "
                "structure");
            goto end;
        }
        res->kind = DD_KIND_EMPTY;
        res->span = span_from(first);
    } else error_at(p, first, "expected a declarator");

    /* DD can be chained. E.g. int (*fp)[10][const *] has three DD, 1st one
       (*fp), second one [10] and finally [const *] being the third one. */
    /* DD is chained in a reversed linked list. */
    while(true) {
        /* Arrays. */
        if(match(p, TOKEN_LSQUARE)) {
            token_t left = prev(p);
            res = wrap_direct_declarator(p, res, DD_KIND_ARRAY, left);
            if(res == NULL && parser_has_fatality(p)) goto end;

            /* Pre static. */
            if(match(p, TOKEN_STATIC)) res->as.array.has_static = true;
            /* Parse type qualifiers. */
            res->as.array.quals = parse_type_quals(p);
            /* Post static. */
            if(match(p, TOKEN_STATIC)) res->as.array.has_static = true;
            /* Match asterisk denoting VLA.  */
            if(match(p, TOKEN_ASTERISK)) res->as.array.has_vla = true;
            /* Or, it's a size expression. */
            else if(!check(p, TOKEN_RSQUARE)) res->as.array.size =
                parse_assignment_expression(p);

            token_t right = expect(p, TOKEN_RSQUARE,
                is_daddy ?
                "']' at the end of direct abstract declarator" :
                "']' at the end of direct declarator");
            res->span = span_to(res->span, right);
        }
        /* Function. */
        else if(match(p, TOKEN_LPAREN)) {
            token_t left = prev(p);
            res = wrap_direct_declarator(p, res, DD_KIND_FUNC, left);
            if(res == NULL && parser_has_fatality(p)) goto end;

            /* Initialize parameter list. */
            status_t stat;
            if(!STATUS_ISOK(
                stat = BUFFER_CREATE(&res->as.func.params, parameter_t)
            )) {
                parser_fatal_error(stat, peek(p),
                    "could not create buffer to store parameters");
                goto end;
            }

            /* Parameters. */
            if(!check(p, TOKEN_RPAREN)) {
                /* Standard declaration. */
                if(is_type_name(p, peek(p))) {
                    res->as.func.is_kr = false;
                    parse_parameter_declarations(p, &res->as.func.params);
                    if(parser_has_fatality(p)) goto end;
                    synchronize_until(p, false, (token_type_t [])
                        { TOKEN_RPAREN, (token_type_t) NULL });
                }
                /* Kernighan & Ritchie C fn definition. */
                else if(check(p, TOKEN_IDENT)) {
                    res->as.func.is_kr = true;
                    do {
                        if(!check(p, TOKEN_IDENT)) {
                            error_at(p, peek(p),
                                "expected a parameter as an identifier in K&R"
                                " style function definition");
                            continue;
                        }

                        parameter_t param = (parameter_t) {
                            .kind = PARAM_KIND_KR_IDENT, .name = advance(p),
                            .span = span_from(param.name) };

                        if(!STATUS_ISOK(
                            stat = buffer_add(&res->as.func.params, &param)
                        )) {
                            parser_fatal_error(stat, prev(p),
                                "could not push K&R parameter identifier to "
                                "buffer");
                            goto end;
                        }
                    } while(match(p, TOKEN_COMMA) || !check(p, TOKEN_RPAREN));
                }
            }

            token_t right = expect(p, TOKEN_RPAREN, "')' at the end");
            res->span = span_to(res->span, right);

            /* Arena migrate parameter buffer. */
            if(!STATUS_ISOK(
                stat = buffer_arena_migrate(&res->as.func.params, p->arena)
            )) {
                parser_fatal_error(stat, prev(p),
                    "could not migrate parameter buffer to arena");
                goto end;
            }
        } else break;
    }

end:
    return res;
}

/* Extract name from direct declarator. Returns foobar (none) token if the
   declarator is abstract. */
static const char *extract_name_from_direct_declarator(
    direct_declarator_t *restrict dd
) {
    token_t res = foobar;
    switch(dd->kind) {
    case DD_KIND_ARRAY:
    case DD_KIND_FUNC:
        res = extract_name_from_direct_declarator(dd->base);  /* dd chain */
        goto out;

    case DD_KIND_PAREN:
        res = get_declarator_name(&dd->as.paren);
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
    return extract_name_from_direct_declarator(declarator->dd);
}

/* Parse declarator in the declaration. Returns true on successful parse. */
static void parse_declarator(
    parser_t *restrict p, declarator_t *restrict declarator,
    bool is_daddy  /* Should we parse DD as direct abstract declarator. */
) {
    /* Declarators consists of <pointers> <direct-declarator>. */
    /* Parse pointer. */
    declarator->span = span_from(peek(p));
    declarator->ptr = parse_pointer(p);
    if(declarator->ptr != NULL) {
        if(parser_has_fatality(p)) goto out;
        declarator->span = span_combine(declarator->span, declarator->ptr->span);
    }

    declarator->dd = parse_direct_declarator(p, is_daddy);
    if(parser_has_fatality(p)) goto out;
    if(declarator->dd != NULL)
        declarator->span = span_combine(declarator->span, declarator->dd->span);

out:
    return;
}

/* Creates a new decl structure. */
static void init_declaration(decl_t *restrict d, decl_kind_t kind, span_t span) {
    memset(d, 0, sizeof(*d));
    /* Node specific fields. */
    d->node.kind = NODE_KIND_DECL;
    d->node.span = span;
    d->kind = kind;
}

/* Parse a single declaration, variable, typedef or fn. Returns true on
   successful parse. */
static void parse_declaration(
    parser_t *restrict p, decl_t *restrict d,
    bool is_external
) {
    /* Try parsing the declaration specifiers. */
    decl_spec_t spec;
    bool any_spec = parse_decl_spec(p, &spec, true, true);
    if(!any_spec) {
        error_at(p, peek(p),
            is_external ?
            "expected an external declaration" :
            "expected a declaration");
        panic(p);
        init_declaration(d, DECL_KIND_EMPTY, span_from(prev(p)));
        goto out;
    }

    /* We got declspec. Now it's a variable or typedef declaration. */
    init_declaration(d, DECL_KIND_OBJ, spec.span);
    d->declspec = spec;

    /* Declarations w/o declarators are considered empty declarations. */
    if(match(p, TOKEN_SEMICOLON)) {
        d->kind = DECL_KIND_EMPTY;
        d->node.span = span_to(d->node.span, prev(p));
        warn_at(p, spec.span.first,
            "useless declaration specifier(s) in empty declaration");
        goto out;
    }

    /* Initialize init declarator objects buffer. */
    status_t stat;
    if(!STATUS_ISOK(
        stat = BUFFER_CREATE(&d->as.obj.init_decls, init_declarator_t)
    )) {
        parser_fatal_error(stat, peek(p),
            "could not create buffer for init declarator");
        goto out;
    }

    /* We successfully parsed declaration specifiers. Now we parse init
       declarators. */
    int init_decl_count = 0;
    do {
        init_declarator_t init_decl = { 0 };
        init_decl.span = span_from(peek(p));
        parse_declarator(p, &init_decl.declarator, false);
        if(parser_has_fatality(p)) goto out;
        init_decl.span = span_to(init_decl.span, prev(p));

        /* Parse initializer. */
        if(match(p, TOKEN_ASGN)) {
            parse_initializer(p, &init_decl.init);
            if(parser_has_fatality(p)) goto out;
            init_decl.span = span_to(init_decl.span, prev(p));
        }

        /* Add init declarator. */
        if(!STATUS_ISOK(stat = buffer_add(&d->as.obj.init_decls, &init_decl))) {
            parser_fatal_error(stat,
                get_declarator_name(&init_decl.declarator),
                "could not push init declarator to buffer");
            goto out;
        }
        d->node.span = span_combine(d->node.span, init_decl.span);
    } while(++init_decl_count && match(p, TOKEN_COMMA));

    /* We should have atleast one init-declarators. */
    if(init_decl_count == 0) { panic(p); goto out; }

    /* Migrate buffer to arena. */
    if(!STATUS_ISOK(
        stat = buffer_arena_migrate(&d->as.obj.init_decls, p->arena)
    )) {
        parser_fatal_error_wo_token(p, stat,
            "could not migrate init declarator buffer to arena");
        goto out;
    }

    /* Check if there is a semicolon to end declaration, or a left curly brace
       to indicate a definition of a function (only if in external). */
    bool got_semi = false;
    if(check(p, TOKEN_SEMICOLON)) {
        got_semi = true;
        d->node.span = span_to(d->node.span, advance(p));
    }
    else if(!is_external) {
        error_at(p, prev(p), "expected ';' at the end of declaration");
        goto out;
    }

    init_declarator_t *first_init_decl = NULL;
    if(init_decl_count > 0) {
        first_init_decl = BUFFER_GET(&d->as.obj.init_decls,
            init_declarator_t, 0);
    }

    /* Mostly diagnostics. */
    if(is_external && check(p, TOKEN_LBRACE)) {
        /* Consider --- int some_func(void *ptr); {}; */
        token_t curtok = peek(p);
        if(got_semi) {
            error_at(p, curtok, "unexpected '{' in external declaration");
            panic(p);
            goto out;
        }

        /* For function definition, we should only have a single init
           declarator. E.g. int x, y, some_func(void *ptr) { <body> } is invalid.
           But, inside a function scope, int x, y, some_func(void *ptr); however
           is perfectly valid. */
        if(init_decl_count != 1) {
            error_at(p, curtok, "function definition should have a single "
                "declarator");
            panic(p);
            goto out;
        }

        /* For int some_func(void *ptr) = 123 {} */
        if(first_init_decl->init.kind != INIT_KIND_NONE) {
            error_at(p, curtok, "function initialized like a variable");
            panic(p);
            goto out;
        }

        /* We can't have something like this: int x {}. */
        if(first_init_decl->declarator.dd->kind != DD_KIND_FUNC) {
            error_at(p, curtok, "required a function declarator for definition");
            panic(p);
            goto out;
        }

        d->as.func.declarator = first_init_decl->declarator;
        d->kind = DECL_KIND_FUNC;
    }
    /* K&R style function definition. */
    else if(
        is_external && !got_semi && is_type_name(p, peek(p)) &&
        first_init_decl->declarator.dd->kind == DD_KIND_FUNC &&
        first_init_decl->declarator.dd->as.func.is_kr
    ) {
        /* Similar diagnostics as before, but for K&R style definitions. */
        token_t curtok = peek(p);
        if(init_decl_count != 1) {
            error_at(p, curtok, "K&R function definition should have a single "
                "declarator");
            panic(p);
            goto out;
        }

        if(first_init_decl->init.kind != INIT_KIND_NONE) {
            error_at(p, curtok, "K&R function initialized like a variable");
            panic(p);
            goto out;
        }

        d->as.func.declarator = first_init_decl->declarator;
        d->kind = DECL_KIND_FUNC;
    }
    else if(!got_semi) {
        if(is_external) {
            error_at(p, peek(p), "expected a ';' at the end of external "
                "declaration");
            goto out;
        }

        error_at(p, peek(p), "expected a ';' at the end of declaration");
        goto out;
    }

    /* Register declarations. */
    if(d->kind == DECL_KIND_FUNC)
        register_var_name(p, get_declarator_name(&d->as.func.declarator));
    else {
        register_declaration_names(p, &d->as.obj.init_decls,
            (spec.storage & STORAGE_CLASS_TYPEDEF) != 0);
    }

out:
    return;
}

/* Initialize a statement structure. */
static void init_stmt(stmt_t *restrict s, stmt_kind_t kind, span_t span) {
    memset(s, 0, sizeof(*s));
    /* Node fields. */
    s->node.kind = NODE_KIND_STMT;
    s->node.span = span;
    s->kind = kind;
}

/* Helper function to create a stmt_t structure in arena. */
static stmt_t *create_stmt(parser_t *restrict p) {
    stmt_t *s = ARENA_NEW(p->arena, stmt_t);
    if(s == NULL) {
        parser_fatal_error(STATUS_NOMEM, peek(p),
            "failed to create stmt structure");
    }
    return s;
}

/* Parses a single statement. */
static void parse_statement(parser_t *restrict p, stmt_t *restrict s) {
    token_t cur = peek(p);

    /* A label. */
    if(cur.type == TOKEN_IDENT && peek_n(p, 1).type == TOKEN_COLON) {
        advance(p), advance(p);
        init_stmt(s, STMT_KIND_LABEL, span_to(span_from(cur), prev(p)));
        s->as.label.stmt = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        s->as.label.name = cur;
        parse_statement(p, s->as.label.stmt);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(s->node.span, s->as.label.stmt->node.span);
        goto out;
    }

    switch(cur.type) {
    case TOKEN_LBRACE:
        parse_block_statement(p, s, true);
        goto out;

    case TOKEN_IF:
        advance(p);

        /* Parse if(cond) */
        token_t lparen = expect(p, TOKEN_LPAREN, "'(' after if");
        init_stmt(s, STMT_KIND_IF, span_to(span_from(cur), lparen));
        s->as.if_stmt.cond = parse_expression(p);
        if(parser_has_fatality(p)) goto out;
        expect(p, TOKEN_RPAREN, "')' after if condition");

        /* Parse statement after if(cond) */
        s->as.if_stmt.then = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.if_stmt.then);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(span_from(cur),
            s->as.if_stmt.then->node.span);

        /* Parse else if(there is any) */
        if(match(p, TOKEN_ELSE)) {
            s->as.if_stmt.else_then = create_stmt(p);
            if(parser_has_fatality(p)) goto out;
            parse_statement(p, s->as.if_stmt.else_then);
            if(parser_has_fatality(p)) goto out;
            synchronize_statement(p);
            s->node.span = span_combine(s->node.span,
                s->as.if_stmt.else_then->node.span);
        }
        goto out;

    case TOKEN_SWITCH:
        advance(p);

        /* Parse switch(cond) */
        expect(p, TOKEN_LPAREN, "'(' after switch");
        init_stmt(s, STMT_KIND_SWITCH, span_from(cur));
        s->as.switch_stmt.cond = parse_expression(p);
        if(parser_has_fatality(p)) goto out;
        expect(p, TOKEN_RPAREN, "')' after switch condition");

        /* Parse statement after switch(cond) */
        s->as.switch_stmt.on = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.switch_stmt.on);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(span_from(cur), s->as.expr->node.span);

        goto out;

    case TOKEN_CASE:
        advance(p);

        init_stmt(s, STMT_KIND_CASE, span_from(prev(p)));
        s->as.case_stmt.expr = parse_constant_expression(p);
        if(parser_has_fatality(p)) goto out;
        token_t right = expect(p, TOKEN_COLON, "':' after case expression");
        s->node.span = span_to(s->node.span, right);

        /* Case needs atleast one statement. Consecutive cases are chained */
        s->as.case_stmt.stmt = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.case_stmt.stmt);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(s->node.span,
            s->as.case_stmt.stmt->node.span);

        goto out;

    case TOKEN_DEFAULT:
        advance(p);

        init_stmt(s, STMT_KIND_CASE, span_from(prev(p)));
        s->as.case_stmt.expr->kind = EXPR_KIND_NONE;  /* no expression */
        right = expect(p, TOKEN_COLON, "':' after default");
        s->node.span = span_to(s->node.span, right);

        s->as.case_stmt.stmt = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.case_stmt.stmt);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(s->node.span,
            s->as.case_stmt.stmt->node.span);

        goto out;

    case TOKEN_WHILE:
        advance(p);

        /* Parse while(cond) */
        expect(p, TOKEN_LPAREN, "'(' after while");
        init_stmt(s, STMT_KIND_WHILE, span_to(span_from(cur), prev(p)));
        s->as.while_stmt.cond = parse_expression(p);
        if(parser_has_fatality(p)) goto out;
        expect(p, TOKEN_RPAREN, "')' after while condition");

        /* Parse statement after if(cond) */
        s->as.while_stmt.loop = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.while_stmt.loop);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(span_from(cur),
            s->as.while_stmt.loop->node.span);

        goto out;

    case TOKEN_DO:
        advance(p);

        init_stmt(s, STMT_KIND_DO_WHILE, span_from(cur));
        s->as.do_while.loop = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.do_while.loop);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);

        /* No two consecutive expects. */
        token_t tok = expect(p, TOKEN_WHILE, "'while' after do loop statement");
        if(tok.type == TOKEN_WHILE) expect(p, TOKEN_LPAREN, "'(' after while");
        s->as.do_while.cond = parse_expression(p);
        if(parser_has_fatality(p)) goto out;

        tok = expect(p, TOKEN_RPAREN, "')' after while expression");
        if(tok.type == TOKEN_RPAREN) {
            tok = expect(p, TOKEN_SEMICOLON,
                "';' after do-while loop");
        }

        s->node.span = span_to(s->node.span, tok);

        goto out;

    case TOKEN_FOR:
        advance(p);

        init_stmt(s, STMT_KIND_FOR, span_from(cur));
        expect(p, TOKEN_LPAREN, "'(' after for");

        scope_push(p);
        if(parser_has_fatality(p)) goto out;
        if(is_decl_spec(p, peek(p), true, true)) {
            parse_declaration(p, &s->as.for_stmt.init.decl, false);
            if(parser_has_fatality(p)) goto out;
            synchronize_until(p, true, (token_type_t []) { TOKEN_RPAREN,
                TOKEN_LBRACE, (token_type_t) NULL });
            s->as.for_stmt.init_kind = FOR_INIT_KIND_DECL;
        }
        else if(!check(p, TOKEN_SEMICOLON)) {
            s->as.for_stmt.init.expr = parse_expression(p);
            if(parser_has_fatality(p)) goto out;
            s->as.for_stmt.init_kind = FOR_INIT_KIND_EXPR;
        }

        expect(p, TOKEN_SEMICOLON, "';' after initializer");
        if(!check(p, TOKEN_SEMICOLON)) {
            s->as.for_stmt.cond = parse_expression(p);
            if(parser_has_fatality(p)) goto out;
        }

        expect(p, TOKEN_SEMICOLON, "';' after condition");
        if(!check(p, TOKEN_RBRACE)) {
            s->as.for_stmt.step = parse_expression(p);
            if(parser_has_fatality(p)) goto out;
        }
        expect(p, TOKEN_RPAREN, "')' after for clauses");

        s->as.for_stmt.loop = create_stmt(p);
        if(parser_has_fatality(p)) goto out;
        parse_statement(p, s->as.for_stmt.loop);
        if(parser_has_fatality(p)) goto out;
        synchronize_statement(p);
        s->node.span = span_combine(s->node.span, s->as.for_stmt.loop->node.span);

        (void) scope_pop(p);
        goto out;

    case TOKEN_GOTO:
        advance(p);

        init_stmt(s, STMT_KIND_GOTO, span_from(cur));
        s->as.goto_stmt.label = expect(p, TOKEN_IDENT,
            "a label name after goto");
        token_t last = s->as.goto_stmt.label;
        if(s->as.goto_stmt.label.type == TOKEN_IDENT) {
            last = expect(p, TOKEN_SEMICOLON,
                "';' at the end of goto");
        }
        s->node.span = span_to(s->node.span, last);

        goto out;

    case TOKEN_CONTINUE:
        advance(p);

        init_stmt(s, STMT_KIND_CONTINUE, span_to(span_from(cur),
            expect(p, TOKEN_SEMICOLON, "';' after continue")));
        goto out;

    case TOKEN_BREAK:
        advance(p);

        init_stmt(s, STMT_KIND_BREAK, span_to(span_from(cur),
            expect(p, TOKEN_SEMICOLON, "';' after break")));
        goto out;

    case TOKEN_RETURN:
        advance(p);

        init_stmt(s, STMT_KIND_BREAK, span_from(cur));
        s->as.return_stmt.expr = parse_expression(p);
        if(parser_has_fatality(p)) goto out;
        s->node.span = span_to(s->node.span, expect(p, TOKEN_SEMICOLON,
            "';' at the end of return"));

        goto out;

    default: break;
    }

    /* Expression statement. */
    init_stmt(s, STMT_KIND_EXPR, span_from(cur));
    s->as.expr = parse_expression(p);
    token_t right = expect(p, TOKEN_SEMICOLON, "';' after expression");
    s->node.span = span_to(s->as.expr->node.span, right);

out:
    return;
}

/* Helper functions to create a new block item for block statement. */
static void push_block_item_decl(
    parser_t *restrict p,
    stmt_t *restrict s, decl_t *restrict d
) {
    block_item_t block;
    block.kind = BLOCK_ITEM_KIND_DECL;
    block.as.decl = *d;

    status_t stat;
    if(!STATUS_ISOK(stat = buffer_add(&s->as.blocks, &block))) {
        parser_fatal_error(stat, prev(p),
            "could not push declaration to block buffer in block statement");
    }
}
static void push_block_item_stmt(
    parser_t *restrict p,
    stmt_t *restrict s, stmt_t *restrict st
) {
    block_item_t block;
    block.kind = BLOCK_ITEM_KIND_STMT;
    block.as.stmt = *st;

    status_t stat;
    if(!STATUS_ISOK(stat = buffer_add(&s->as.blocks, &block))) {
        parser_fatal_error(stat, prev(p),
            "could not push statement to block buffer in block statement");
    }
}

/* Parses a compound/block statement. */
static void parse_block_statement(
    parser_t *restrict p, stmt_t *restrict s,
    bool push_scope
) {
    token_t left = expect(p, TOKEN_LBRACE, "'{' at the start of block "
        "statement");

    init_stmt(s, STMT_KIND_BLOCK, span_from(left));

    status_t stat;
    if(!STATUS_ISOK(
        stat = BUFFER_CREATE(&s->as.blocks, block_item_t)
    )) {
        parser_fatal_error(stat, peek(p),
            "could not create buffer for block statement");
        goto end;
    }

    if(push_scope) {
        scope_push(p);
        if(parser_has_fatality(p)) goto end;
    }

    while(!check(p, TOKEN_RBRACE) && !is_at_end(p)) {
        if(is_decl_spec(p, peek(p), true, true)) {
            decl_t d;
            parse_declaration(p, &d, false);
            synchronize_statement(p);  /* we are not parsing external decl */
            if(parser_has_fatality(p)) goto end;
            push_block_item_decl(p, s, &d);
            if(parser_has_fatality(p)) goto end;
        }
        /* A statement otherwise. */
        else {
            stmt_t st;
            parse_statement(p, &st);
            synchronize_statement(p);
            if(parser_has_fatality(p)) goto end;
            push_block_item_stmt(p, s, &st);
            if(parser_has_fatality(p)) goto end;
        }
    }

    token_t right = expect(p, TOKEN_RBRACE, "'}' at the end of block statement");
    s->node.span = span_to(s->node.span, right);

    if(push_scope) scope_pop(p);

end:
    return;
}

/* A Material C translation unit is consisted of external declarations, e.g.
   global variables, typedefs, functions etc. */
static void parse_external_declaration(
    parser_t *restrict p, decl_t *restrict d
) {
    if(match(p, TOKEN_SEMICOLON)) {
        init_declaration(d, DECL_KIND_EMPTY, span_from(prev(p)));
        goto end;
    }

    parse_declaration(p, d, true);
    synchronize_external_declaration(p);
    if(parser_has_fatality(p)) goto end;

    /* '{' after declaration. */
    if(check(p, TOKEN_LBRACE)) {
        /* If declaration is a function and has K&R style definition. */
        if(d->kind == DECL_KIND_FUNC &&
            d->as.func.declarator.dd->as.func.is_kr)
        {
            parse_kr_parameter_declarations(p, &d->as.func.old_style_decl);
            synchronize_until(p, true, (token_type_t []) { TOKEN_LBRACE,
                (token_type_t) NULL });
            if(parser_has_fatality(p)) goto end;
        }

        scope_push(p);
        if(parser_has_fatality(p)) goto end;
        /* Register parameter names in function scope if declaration
           is valid. */
        if(d->kind == DECL_KIND_FUNC) {
            register_param_names(p, &d->as.func.declarator);
            if(parser_has_fatality(p)) goto end;
        }

        stmt_t stmt;  /* do nothing with it */
        stmt_t *body = NULL;
        if(d->kind == DECL_KIND_FUNC) {
            body = ARENA_NEW(p->arena, stmt_t);
            if(body == NULL) {
                parser_fatal_error(STATUS_NOMEM, prev(p),
                    "failed to allocate memory to store function body");
                goto end;
            }
            d->as.func.body = body;
        } else body = &stmt;

        parse_block_statement(p, body, false);
        synchronize_until(p, false, (token_type_t []) { TOKEN_RBRACE,
            (token_type_t) NULL});
        if(parser_has_fatality(p)) goto end;
        (void) scope_pop(p);
    }

end:
    return;
}


/* Initialize/create the parser. */
status_t parser_create(
    parser_t *restrict p, arena_t *restrict arena,
    buffer_t *restrict report,
    const char *src
) {
    status_t res = STATUS_OK;
    if(p == NULL || src == NULL) { res = STATUS_INVARG; goto out; }

    memset(p, 0, sizeof(*p));
    p->arena = arena;
    p->report = report;

    /* Initialize scopes. */
    res = BUFFER_CREATE(&p->scopes, scope_t);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not allocate buffer to "
                                      "store scopes");
        goto out;
    }

    /* Global scope. */
    res = scope_push(p);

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
    p->spans = spans;

    if(p->tk_kind) free(p->tk_kind);
    if(p->tk_rest) free(p->tk_rest);
    if(p->lex_report) free(p->lex_report);

    buffer_t tk_kind_buff;
    res = BUFFER_CREATE(&tk_kind_buff, tk_t);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not allocate buffer to store "
                                      "token kinds");
        goto end;
    }

    buffer_t tk_rest_buff;
    res = BUFFER_CREATE(&tk_rest_buff, token_rest_t);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not allocate buffer to store "
                                      "token information");
        goto end;
    }

    buffer_t lex_report_buff;
    res = BUFFER_CREATE(&lex_report_buff, diag_t);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not allocate buffer for lexical "
                                      "analysis report");
        goto end;
    }

    lex_t lex;
    res = lex_create(&lex, &lex_report_buff, p->arena, source);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not initiate lexical analysis");
        goto end;
    }

    /* Now scan all the possible tokens. */
    res = lex_scan_tokens(&lex, &tk_kind_buff, &tk_rest_buff);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not scan tokens from lexical "
                                      "analyzer");
        goto end;
    }

    /* Extract buffers and store raw pointers, as a lot of buffers are freeze
       at this point. */
    size_t count = 0;
    p->tk_kind = (tk_t *) buffer_retrieve(&tk_kind_buff, &count);
    p->count = (int) count;

    p->tk_rest = (token_rest_t *) buffer_retrieve(&tk_rest_buff, NULL);
    p->lex_report = (diag_t *) buffer_retrieve(&lex_report_buff, NULL);

    /* Reset parser state. */
    p->pos = 0;
    p->had_error = p->parser_fatal_error = p->panic_mode = false;
    buffer_reset(&p->scopes);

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

    /* Initialize the buffer. */
    res = BUFFER_CREATE(decls, decl_t);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not create external declaration "
                                      "buffer");
        goto end;
    }

    /* Parse global declarations. */
    while(!is_at_end(p)) {
        decl_t d;
        parse_external_declaration(p, &d);
        synchronize_external_declaration(p);
        if(parser_has_fatality(p)) { res = STATUS_PARSERR; goto end; }

        res = buffer_add(decls, &d);
        if(!STATUS_ISOK(res)) {
            parser_fatal_error_no_span(p, "could not push external declaration "
                                          "node to buffer");
            goto end;
        }
    }

    /* Migrate buffer to arena. */
    res = buffer_arena_migrate(decls, p->arena);
    if(!STATUS_ISOK(res)) {
        parser_fatal_error_no_span(p, "could not migrate external declaration "
                                      "buffer to arena");
    }

    if(!parser_everything_aight(p))
        res = STATUS_PARSERR;

end:
    return res;
}

/* Returns true if everything is alright with the parser. */
bool parser_everything_aight(parser_t *restrict p) {
    return !p->had_error && !p->panic_mode && !p->parser_fatal_error;
}

/* Destroy parser. */
void parser_release(parser_t *restrict p) {
    if(p != NULL) {
        /* Free tokens and diagnostic reports. */
        free(p->tk_kind);
        free(p->tk_rest);
        free(p->lex_report);
        p->tk_kind = p->tk_rest = p->lex_report = NULL;

        /* Release all scopes. */
        while(scope_pop(p));
        buffer_release(&p->scopes);
    }
}
