#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "lex.h"
#include "diag.h"


/* Include perfectly hashed keywords compiled by GPerf. */
#include "keywords.c.inc"


/* Create and generically populate token structure and return. */
static token_t make_token(lex_t *restrict lx, tk_t kind) {
    token_t token = { 0 };
    if(kind == TOKEN_EOF) {
        token.start = (uint64_t) "[EOF]";
        token.length = 5;
    } else {
        token.start = (uint64_t) lx->start;
        token.length = (int) (lx->current - lx->start);
    }
    token.kind = kind;
    token.row = lx->row, token.col = lx->col;

    /* The column points to the current character we are at, not at the start
       of the lexeme. */
    if(kind != TOKEN_EOF) token.col -= token.length;

    return token;
}

/* Create and return an error token. The 'start' is the index of the diagnostic. */
static token_t error_token(
    lex_t *restrict lx,
    const char *s_fmt, const char *l_fmt, ...
) {
    /* Prepare error span. */
    span_t error_span = { 0 };
    error_span.start = (src_loc_t) {
        .row = lx->row, .col = lx->col,
        .length = (int) (lx->current - lx->start)
    };
    /* Adjust column. */
    error_span.start.col -= error_span.start.length;
    error_span.end = error_span.start;

    status_t stat = buffer_add(lx->spans, &error_span);
    if(!STATUS_ISOK(stat)) goto end;
    int span_idx = (int) lx->spans->count - 1;

    va_list va;
    va_start(va, l_fmt);
    (void) diag_add(lx->report, lx->arena, DIAG_ERR, span_idx,
        DIAG_CODE_GENERIC, s_fmt, l_fmt, va);
    va_end(va);

end:
    return (token_t) { .kind = TOKEN_ERROR };
}

/* Are we at the end of the source? */
static bool is_at_end(lex_t *restrict lx) {
    return *lx->current == '\0';
}

/* Advance lexer by one character. */
static char advance(lex_t *restrict lx) {
    char ch = '\0';
    if(is_at_end(lx))
        goto out;

    ch = *lx->current++;
    /* Handle row and columns. */
    if(ch == '\n') {  /* newline */
        lx->row++;
        lx->col = 1;
    } else lx->col++;

out:
    return ch;
}

/* Take a peek at the current character. */
static char peek(lex_t *restrict lx) {
    char ch = '\0';
    if(is_at_end(lx))
        goto out;

    ch = *lx->current;

out:
    return ch;
}

/* Take a peek at the next character, if there is any. */
static char peek_next(lex_t *restrict lx) {
    char ch = '\0';
    if(is_at_end(lx))
        goto out;

    ch = lx->current[1];

out:
    return ch;
}

/* Consume a character and return true if matches. Return false otherwise. */
static bool match(lex_t *restrict lx, const char expected) {
    bool res = false;
    if(peek(lx) == expected) {
        (void) advance(lx);

        res = true;
        goto out;
    }

out:
    return res;
}

/* Is the character a digit? */
static bool is_digit(const char ch) {
    return ch >= '0' && ch <= '9';
}

/* Is the character alphanumeric? */
static bool is_alpha(const char ch) {
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') ||
            ch == '_';
}

/* Skip whitespaces and comments. We do not need them in later stage. */
static void skip_whitespaces_and_comments(lex_t *restrict lx) {
    while(true) {
        switch(peek(lx)) {
        /* Spaces, tabs and carriage returns. */
        case ' ' :
        case '\r':
        case '\t':
        case '\v':
        case '\f':
            (void) advance(lx);
            break;

        /* New line. */
        case '\n':
            (void) advance(lx);
            break;

        /* Comments. */
        case '/':
            /* For single line C++ style comments. */
            if(peek_next(lx) == '/') {
                while(!is_at_end(lx) && advance(lx) != '\n') {}
            }
            /* For C style multiline comments. */
            else if(peek_next(lx) == '*') {
                (void) advance(lx);  /* / */
                (void) advance(lx);  /* * */
                while(!is_at_end(lx)) {
                    if(advance(lx) == '*' && peek(lx) == '/') {
                        (void) advance(lx);  /* consume closing '/' */
                        break;
                    }
                }
            } else goto end;
            break;

        /* No whitespace or comment. */
        default: goto end;
        }
    }

end:
    return;
}

/* Consume numeric-like lexemes, such as hexadecimals, octals,
   scientific notations in every form etc. */
/* Number clasification and validation will be handled in the parser. */
static token_t numeric(lex_t *restrict lx, const char first) {
    /* Consume base prefix. */
    if(first == '0') {
        (void) (match(lx, 'x') || match(lx, 'X') || match(lx, 'b') ||
            match(lx, 'B'));
    }

    char ch, prev = '\0';
    while((ch = peek(lx))) {
        if(
            (ch >= '0' && ch <= '9') ||
            (ch >= 'a' && ch <= 'z') ||
            (ch >= 'A' && ch <= 'Z') ||
             ch == '.' || ch == '\''
        ) prev = advance(lx);
        else if (
            (ch == '+' || ch == '-') &&
            (prev == 'e' || prev == 'E' ||
             prev == 'p' || prev == 'P')
        ) prev = advance(lx);
        else break;
    }

    return make_token(lx, TOKEN_NUMBER);
}

static token_t identifier(lex_t *restrict lx) {
    /* Consume all alphanumeric chars. */
    char ch;
    while(is_alpha(ch = peek(lx)) || (ch >= '0' && ch <= '9'))
        (void) advance(lx);

    /* Keyword lookup. */
    const lex_keyword_t *kw = lex_keyword_lookup(lx->start,
        (size_t) (lx->current - lx->start));
    return make_token(lx, kw != NULL ? kw->kind : TOKEN_IDENT);
}

/* Creates and returns a character literal. */
static token_t char_(lex_t *restrict lx) {
    token_t token;
    char ch;

    /* Consume the characters for, e.g. U'\u2323'. */
    while((ch = peek(lx)) != '\'' && !is_at_end(lx)) {
        if(ch == '\n') {
            token = error_token(lx,
                "unterminated character literal at the end of the line",
                "expected termination character \"'\" here");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') advance(lx);
        (void) advance(lx);
    }

    if(is_at_end(lx)) {
        token = error_token(lx,
            "unterminated character literal at the end",
            "expected termination character  \"'\" here");
        goto end;
    }

    /* Consume "'". Parser should generate the error for mismatch quote. */
    (void) advance(lx);
    token = make_token(lx, TOKEN_CHAR);

end:
    return token;
}

/* Consumes and returns a string literal. */
static token_t string(lex_t *restrict lx) {
    token_t token;
    char ch;

    /* Consume string characters. */
    while((ch = peek(lx)) != '"' && !is_at_end(lx)) {
        if(ch == '\n') {
            token = error_token(lx,
                "unterminated string literal at the end of the line",
                "expected termination character '\"' here");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') advance(lx);
        (void) advance(lx);
    }

    if(is_at_end(lx)) {
        token = error_token(lx,
            "unterminated string literal at the end",
            "expected termination character '\"' here");
        goto end;
    }

    /* Consume '"'. Parser should generate the error for mismatch quote. */
    (void) advance(lx);
    token = make_token(lx, TOKEN_STRING);

end:
    return token;
}



status_t lex_create(
    lex_t *restrict lx,
    buffer_t *restrict spans, buffer_t *restrict report,
    arena_t *restrict arena,
    const char *source
) {
    lx->start = lx->current = source;
    lx->spans = spans;
    lx->report = report;  /* lexical analysis report for error tokens */
    lx->arena = arena;
    lx->row = 1;
    lx->col = 1;

    return STATUS_OK;
}

token_t lex_scan_token(lex_t *restrict lx) {
    token_t token;

    /* Remove whitepsaces and comments, we don't need them. */
    skip_whitespaces_and_comments(lx);

    /* New token. */
    lx->start = lx->current;

    if(is_at_end(lx)) {
        token = make_token(lx, TOKEN_EOF);
        goto end;
    }

    char ch = advance(lx);
    /* A number. */
    if(is_digit(ch)) { token = numeric(lx, ch); goto end; }

    /* Identifiers, string and char literals. */
    else if(is_alpha(ch)) {
        /* Might be string/char. */
        if(ch == 'L') {
            ch = peek(lx);

            /* A character. */
            if(ch == '\'') {
                (void) advance(lx);  /* consume ' */
                token = char_(lx);
                goto end;
            }
            /* A string. */
            else if(ch == '"') {
                (void) advance(lx);  /* consume " */
                token = string(lx);
                goto end;
            }
        }

        /* Otherwise it's an identifier. */
        token = identifier(lx);
        goto end;
    }

    switch(ch) {
    case '(': token = make_token(lx, TOKEN_LPAREN); goto end;
    case ')': token = make_token(lx, TOKEN_RPAREN); goto end;
    case '{': token = make_token(lx, TOKEN_LBRACE); goto end;
    case '}': token = make_token(lx, TOKEN_RBRACE); goto end;
    case '[': token = make_token(lx, TOKEN_LSQUARE); goto end;
    case ']': token = make_token(lx, TOKEN_RSQUARE); goto end;
    case ',': token = make_token(lx, TOKEN_COMMA); goto end;
    case ':': token = make_token(lx, TOKEN_COLON); goto end;
    case ';': token = make_token(lx, TOKEN_SEMICOLON); goto end;
    case '?': token = make_token(lx, TOKEN_QUESTION); goto end;
    case '~': token = make_token(lx, TOKEN_NOT); goto end;

    /* Two character operators. */
    case '*':
        token = make_token(lx, match(lx, '=') ? TOKEN_MULASGN : TOKEN_ASTERISK);
        goto end;

    case '/':
        token = make_token(lx, match(lx, '=') ? TOKEN_DIVASGN : TOKEN_SLASH);
        goto end;

    case '%':
        token = make_token(lx, match(lx, '=') ? TOKEN_MODASGN : TOKEN_PERCENT);
        goto end;

    case '=':
        token = make_token(lx, match(lx, '=') ? TOKEN_EQ : TOKEN_ASGN);
        goto end;

    case '!':
        token = make_token(lx, match(lx, '=') ? TOKEN_NE : TOKEN_LOGNOT);
        goto end;

    case '^':
        token = make_token(lx, match(lx, '=') ? TOKEN_XORASGN : TOKEN_XOR);
        goto end;

    // TODO: Handle special preprocessing tokens.
    case '#':
        token = make_token(lx, match(lx, '#') ? TOKEN_HHASH : TOKEN_HASH);
        goto end;

    case '.':
        /* '...' token. */
        if(peek(lx) == '.' && peek_next(lx) == '.') {
            (void) advance(lx);
            (void) advance(lx);

            token = make_token(lx, TOKEN_ELLIPSIS);
            goto end;
        }
        if(is_digit(peek(lx))) {
            token = numeric(lx, ch);
            goto end;
        }
        token = make_token(lx, TOKEN_DOT);
        goto end;

    case '+':
        if(match(lx, '+')) { token = make_token(lx, TOKEN_INC); goto end; }
        if(match(lx, '=')) { token = make_token(lx, TOKEN_ADDASGN); goto end; }
        token = make_token(lx, TOKEN_PLUS);
        goto end;

    case '-':
        if(match(lx, '-')) { token = make_token(lx, TOKEN_DEC); goto end; }
        if(match(lx, '>')) { token = make_token(lx, TOKEN_ARROW); goto end; }
        if(match(lx, '=')) { token = make_token(lx, TOKEN_SUBASGN); goto end; }
        token = make_token(lx, TOKEN_MINUS);
        goto end;

    case '<':
        /* << */
        if(match(lx, '<')) {
            /* <<= */
            if (match(lx, '=')) {
                token = make_token(lx, TOKEN_SHLASGN);
                goto end;
            }
            token = make_token(lx, TOKEN_SHL);
            goto end;
        }

        /* <= */
        if(match(lx, '=')) {
            token = make_token(lx, TOKEN_LE);
            goto end;
        }
        token = make_token(lx, TOKEN_LT);
        goto end;

    case '>':
        /* >> */
        if(match(lx, '>')) {
            /* >>= */
            if (match(lx, '=')) {
                token = make_token(lx, TOKEN_SHRASGN);
                goto end;
            }
            token = make_token(lx, TOKEN_SHR);
            goto end;
        }

        /* >= */
        if(match(lx, '=')) {
            token = make_token(lx, TOKEN_GE);
            goto end;
        }
        token = make_token(lx, TOKEN_GT);
        goto end;

    case '&':
        /* && */
        if(match(lx, '&')) {
            token = make_token(lx, TOKEN_LOGAND);
            goto end;
        }

        /* &= */
        if(match(lx, '=')) {
            token = make_token(lx, TOKEN_ANDASGN);
            goto end;
        }
        token = make_token(lx, TOKEN_AND);
        goto end;

    case '|':
        /* || */
        if(match(lx, '|')) {
            token = make_token(lx, TOKEN_LOGOR);
            goto end;
        }

        /* |= */
        if(match(lx, '=')) {
            token = make_token(lx, TOKEN_ORASGN);
            goto end;
        }
        token = make_token(lx, TOKEN_OR);
        goto end;

    case '\'':
        token = char_(lx);
        goto end;

    case '"':
        token = string(lx);
        goto end;
    }

    /* Unsupported character. */
    token = error_token(lx, "stray character found",
                            "unknown character '%c' here", ch);

end:
    return token;
}

/* Scan all the possible tokens and store them in the provided buffers. */
status_t lex_scan_tokens(
    lex_t *restrict lx,
    buffer_t *restrict kind_buff, buffer_t *restrict rest_buff,
    bool *restrict error_encountered
) {
    status_t res = STATUS_OK;

    /* Scan and push tokens until EOF. */
    token_t token = { 0 };
    do {
        token = lex_scan_token(lx);
        tk_t kind = token.kind;
        /* Ignore error tokens, as they are already reported in diagnostics. */
        if(kind == TOKEN_ERROR) {
            if(error_encountered != NULL)
                *error_encountered = true;

            continue;
        }

        token_rest_t rest = { 0 };
        rest.start = (const char *) (uint64_t) token.start;
        rest.loc = (src_loc_t) {
            .row = token.row,
            .col = token.col,
            .length = token.length
        };

        /* Add to buffer. */
        if(!STATUS_ISOK(res = buffer_add(kind_buff, &kind)))
            break;

        if(!STATUS_ISOK(res = buffer_add(rest_buff, &rest)))
            break;
    } while(token.kind != TOKEN_EOF);

    return res;
}
