#ifndef MCC_LEX_H
#define MCC_LEX_H

#include <stdint.h>
#include "utils/buffer.h"
#include "diag.h"

enum token_type {
    /* Parentheses and braces. */
    TOKEN_LPAREN = 1,  /* ( */
    TOKEN_RPAREN,      /* ) */
    TOKEN_LBRACE,      /* { */
    TOKEN_RBRACE,      /* } */
    TOKEN_LSQUARE,     /* [ */
    TOKEN_RSQUARE,     /* ] */

    /* Punctuations. */
    TOKEN_DOT,         /* . */
    TOKEN_ARROW,       /* -> */
    TOKEN_COMMA,       /* , */
    TOKEN_COLON,       /* : */
    TOKEN_SEMICOLON,   /* ; */
    TOKEN_QUESTION,    /* ? */

    /* Arithmetic operators. */
    TOKEN_PLUS,        /* + */
    TOKEN_MINUS,       /* - */
    TOKEN_ASTERISK,    /* * */
    TOKEN_SLASH,       /* / */
    TOKEN_PERCENT,     /* % */
    TOKEN_INC,         /* ++ */
    TOKEN_DEC,         /* -- */

    /* Assignment operators. */
    TOKEN_ASGN,        /* = */
    TOKEN_ADDASGN,     /* += */
    TOKEN_SUBASGN,     /* -= */
    TOKEN_MULASGN,     /* *= */
    TOKEN_DIVASGN,     /* /= */
    TOKEN_MODASGN,     /* %= */
    TOKEN_SHLASGN,     /* <<= */
    TOKEN_SHRASGN,     /* >>= */
    TOKEN_ANDASGN,     /* &= */
    TOKEN_XORASGN,     /* ^= */
    TOKEN_ORASGN,      /* |= */

    /* Comparison operators. */
    TOKEN_EQ,          /* == */
    TOKEN_NE,          /* != */
    TOKEN_LT,          /* < */
    TOKEN_LE,          /* <= */
    TOKEN_GT,          /* > */
    TOKEN_GE,          /* >= */

    /* Logical operators. */
    TOKEN_LOGAND,      /* && */
    TOKEN_LOGOR,       /* || */
    TOKEN_LOGNOT,      /* ! */

    /* Bitwise operators. */
    TOKEN_AND,         /* & */
    TOKEN_OR,          /* | */
    TOKEN_XOR,         /* ^ */
    TOKEN_NOT,         /* ~ */
    TOKEN_SHL,         /* << */
    TOKEN_SHR,         /* >> */

    /* Number literals. */
    TOKEN_NUMBER,      /* numeric constant */

    /* String and character literals. */
    TOKEN_STRING,      /* string literal */
    TOKEN_CHAR,        /* character constant */

    /* Identifiers. */
    TOKEN_IDENT,       /* identifier */

    /* Keywords. */
    TOKEN_AUTO,        /* auto */
    TOKEN_BREAK,       /* break */
    TOKEN_CASE,        /* case */
    TOKEN_CHARKW,      /* char */
    TOKEN_CONST,       /* const */
    TOKEN_CONTINUE,    /* continue */
    TOKEN_DEFAULT,     /* default */
    TOKEN_DO,          /* do */
    TOKEN_DOUBLE,      /* double */
    TOKEN_ELSE,        /* else */
    TOKEN_ENUM,        /* enum */
    TOKEN_EXTERN,      /* extern */
    TOKEN_FLOAT,       /* float */
    TOKEN_FOR,         /* for */
    TOKEN_GOTO,        /* goto */
    TOKEN_IF,          /* if */
    TOKEN_INLINE,      /* inline */
    TOKEN_INT,         /* int */
    TOKEN_LONG,        /* long */
    TOKEN_REGISTER,    /* register */
    TOKEN_RESTRICT,    /* restrict */
    TOKEN_RETURN,      /* return */
    TOKEN_SHORT,       /* short */
    TOKEN_SIGNED,      /* signed */
    TOKEN_SIZEOF,      /* sizeof */
    TOKEN_STATIC,      /* static */
    TOKEN_STRUCT,      /* struct */
    TOKEN_SWITCH,      /* switch */
    TOKEN_TYPEDEF,     /* typedef */
    TOKEN_UNION,       /* union */
    TOKEN_UNSIGNED,    /* unsigned */
    TOKEN_VOID,        /* void */
    TOKEN_VOLATILE,    /* volatile */
    TOKEN_WHILE,       /* while */
    TOKEN__BOOL,       /* _Bool */
    TOKEN__COMPLEX,    /* _Complex */
    TOKEN__IMAGINARY,  /* _Imaginary */

    /* Preprocessor tokens. */
    TOKEN_HASH,        /* # */
    TOKEN_HHASH,       /* ## */

    /* Ellipsis (...) */
    TOKEN_ELLIPSIS,    /* ... */

    /* misc. */
    TOKEN_ERROR,       /* invalid token */
    TOKEN_EOF,         /* end of file */
    TOKEN_FOOBAR = 0   /* Unused token for initialization. */
};

/* token_kind_t */
typedef uint8_t tk_t;

/* Represents a token/lexeme information. The 'start' of error token represents
   the index of the lexer diagnostics. */
typedef struct token {
    uint64_t start : 56;
    uint64_t kind : 8;
    uint64_t row : 24;
    uint64_t col : 24;
    uint64_t length : 16;
} token_t;

/* Holds rest of the token information. As we are following data-oriented
   approach to construct the compiler, in parser mostly we need to deal
   with the token kind. In most cases, we do not need access to informations
   like line numbers, start location etc. Store these information in a separate
   SoA. */
typedef struct token_rest {
    const char *start;
    src_loc_t loc;
} token_rest_t;

/* Lexer. */
typedef struct lex {
    const char *start;
    const char *current;
    buffer_t *spans;       /* for storing constructed spans */
    buffer_t *report;  /* diagnostic report for lexer errors */
    arena_t *arena;
    int row;
    int col;
} lex_t;


/* Initialize our lexer. No heap allocation is done. */
status_t lex_create(
    lex_t *restrict lx,
    buffer_t *restrict spans, buffer_t *restrict report,
    arena_t *restrict arena,
    const char *source
);

/* Scan a single token from the lexer. */
token_t lex_scan_token(lex_t *restrict lx);

/* Scan all the possible tokens and store them in the provided buffers. */
status_t lex_scan_tokens(
    lex_t *restrict lx,
    buffer_t *restrict kind_buff, buffer_t *restrict rest_buff,
    bool *restrict error_encountered
);

#endif  /* MCC_LEX_H */
