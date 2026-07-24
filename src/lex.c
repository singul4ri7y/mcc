#include <stdbool.h>
#include <string.h>
#include "lex.h"


/* Include perfectly hashed keywords compiled by GPerf. */
#include "keywords.c.inc"


/* Create and generically populate token structure and return. */
static token_t make_token(lex_t *restrict lx, token_type_t type) {
    token_t token;
    token.start = lx->start;
    token.type = type;
    token.length = (int) (lx->current - lx->start);
    token.loc = lx->loc;

    /* The column points to the current character we are at, not at the start
       of the lexeme. */
    token.loc.col -= token.length;

    return token;
}

/* Create and return an error token. The `.start` field is the error message. */
static token_t error_token(lex_t *restrict lx, const char *message) {
    token_t token;
    token.start = message;
    token.type = TOKEN_ERROR;
    token.length = (int) strlen(message);
    token.loc = lx->loc;

    /* We don't have to adjust the column location here, because error token
       column should always point to the character we triggered error at. */

    return token;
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
        lx->loc.row++;
        lx->loc.col = 1;
    } else lx->loc.col++;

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
        advance(lx);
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
            ch == '$' || ch == '_';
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
            advance(lx);
            break;

        /* New line. */
        case '\n':
            advance(lx);
            break;

        /* Comments. */
        case '/':
            /* For single line C++ style comments. */
            if(peek_next(lx) == '/') {
                while(!is_at_end(lx) && advance(lx) != '\n') {}
            }
            /* For C style multiline comments. */
            else if(peek_next(lx) == '*') {
                advance(lx);  /* / */
                advance(lx);  /* * */
                while(!is_at_end(lx)) {
                    if(advance(lx) == '*' && advance(lx) == '/')
                        break;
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

    char ch, prev;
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
        advance(lx);

    /* Keyword lookup. */
    const _lex_keyword_t *kw = _lex_keyword_lookup(lx->start,
        (size_t) (lx->current - lx->start));
    return make_token(lx, kw != NULL ? kw->type : TOKEN_IDENT);
}

/* Creates and returns a character literal. */
static token_t char_(lex_t *restrict lx) {
    token_t token;
    char ch;

    /* Consume the characters for, e.g. U'\u2323'. */
    while((ch = peek(lx)) != '\'' && !is_at_end(lx)) {
        if(ch == '\n') {
            token = error_token(lx, "missing terminating \"'\" character");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') advance(lx);
        advance(lx);
    }

    if(is_at_end(lx)) {
        token = error_token(lx, "unterminated character literal at the end, "
                                "missing \"'\" character");
        goto end;
    }

    /* Consume "'". Parser should generate the error for mismatch quote. */
    advance(lx);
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
            token = error_token(lx, "missing terminating '\"' character");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') advance(lx);
        advance(lx);
    }

    if(is_at_end(lx)) {
        token = error_token(lx, "unterminated string literal at the end, "
                                "missing '\"' character");
        goto end;
    }

    /* Consume '"'. Parser should generate the error for mismatch quote. */
    token = make_token(lx, TOKEN_STRING);

end:
    return token;
}



status_t lex_create(
    lex_t *restrict lx,
    const char *filename, const char *source
) {
    lx->start = lx->current = source;
    lx->loc.filename = filename;
    lx->loc.row = 1;
    lx->loc.col = 1;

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
                advance(lx);  /* consume ' */
                token = char_(lx);
                goto end;
            }
            /* A string. */
            else if(ch == '"') {
                advance(lx);  /* consume " */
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
            advance(lx); advance(lx);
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

    /* Unsupported character. formatting will be used in the parser. */
    token = error_token(lx, "stray character");

end:
    return token;
}

status_t lex_scan_tokens(lex_t *restrict lx, buffer_t *restrict buff) {
    status_t res = STATUS_OK;
    token_t token;
    token.type = TOKEN_FOOBAR;

    /* Scan and push tokens until EOF. */
    while(token.type != TOKEN_EOF) {
        token = lex_scan_token(lx);
        if(!STATUS_ISOK(res = buffer_add(buff, &token)))
            break;
    }

    return res;
}
