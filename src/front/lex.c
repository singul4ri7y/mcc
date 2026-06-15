#include <stdbool.h>
#include <string.h>
#include "lex.h"
#include "status.h"


/* Include perfectly hashed keywords compiled by GPerf. */
#include "keywords.c.inc"


/* Create and generically populate token structure and return. */
static token_t _make_token(lex_t *restrict lx, token_type_t type) {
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
static token_t _error_token(lex_t *restrict lx, const char *message) {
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
static bool _is_at_end(lex_t *restrict lx) {
    return *lx->current == '\0';
}

/* Advance lexer by one character. */
static char _advance(lex_t *restrict lx) {
    char ch = '\0';
    if(_is_at_end(lx))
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
static char _peek(lex_t *restrict lx) {
    char ch = '\0';
    if(_is_at_end(lx))
        goto out;

    ch = *lx->current;

out:
    return ch;
}

/* Take a peek at the next character, if there is any. */
static char _peek_next(lex_t *restrict lx) {
    char ch = '\0';
    if(_is_at_end(lx))
        goto out;

    ch = lx->current[1];

out:
    return ch;
}

/* Consume a character and return true if matches. Return false otherwise. */
static bool _match(lex_t *restrict lx, const char expected) {
    bool res = false;
    if(_peek(lx) == expected) {
        _advance(lx);
        res = true;
        goto out;
    }

out:
    return res;
}

/* Is the character a digit? */
static bool _is_digit(const char ch) {
    return ch >= '0' && ch <= '9';
}

/* Is the character alphanumeric? */
static bool _is_alpha(const char ch) {
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') ||
            ch == '$' || ch == '_';
}

/* Skip whitespaces and comments. We do not need them in later stage. */
static void _skip_whitespaces_and_comments(lex_t *restrict lx) {
    while(true) {
        switch(_peek(lx)) {
            /* Spaces, tabs and carriage returns. */
            case ' ' :
            case '\r':
            case '\t':
            case '\v':
            case '\f':
                _advance(lx);
                break;

            /* New line. */
            case '\n':
                _advance(lx);
                break;

            /* Comments. */
            case '/': {
                /* For single line C++ style comments. */
                if(_peek_next(lx) == '/') {
                    while(!_is_at_end(lx) && _advance(lx) != '\n') {}
                }
                /* For C style multiline comments. */
                else if(_peek_next(lx) == '*') {
                    /* Consume '/*'. */
                    _advance(lx);  /* / */
                    _advance(lx);  /* * */
                    while(!_is_at_end(lx)) {
                        if(_advance(lx) == '*' && _advance(lx) == '/')
                            break;
                    }
                } else goto end;
            } break;

            /* No whitespace or comment. */
            default: goto end;
        }
    }

end:
    return;
}

/* Consumes exponential section of the number. Returns error message. */
static const char *_numeric_consume_exp(lex_t *restrict lx, const char exp) {
    char *error = NULL;
    char ch = _peek(lx);

    /* Bitwise XOR with space changes the case of a character. */
    if(ch == exp || ch == (exp ^ ' ')) {
        _advance(lx);  /* consume p */

        /* Consume +/-. */
        if((ch = _peek(lx)) == '+' || ch == '-')
            _advance(lx);

        /* For some reason, the digits after any exponent has to be
           in decimal. */
        /* Exponent has to have atleast one digit.*/
        ch = _peek(lx);
        if(ch < '0' || ch > '9') {
            error = "exponent have no digit";
            goto end;
        }
        /* Consume the digits. */
        while((ch = _peek(lx)) >= '0' && ch <= '9')
            _advance(lx);
    }

end:
    return error;
}

/* Consume numeric lexemes, such as hexadecimals, octals,
   scientific notations in every form etc. */
static token_t _numeric(lex_t *restrict lx, const char first) {
    token_t token;
    char ch;

    /* If the number has prefix, e.g. hex/binary/octal. */
    if(first == '0') {
        if(_match(lx, 'x') || _match(lx, 'X')) {  /* hex */
            /* Consume all the hex digits. */
            while(
                ((ch = _peek(lx)) >= '0' && ch <= '9') ||
                (ch >= 'a' && ch <= 'f') ||
                (ch >= 'A' && ch <= 'F') || ch == '\''  /* seperator */
            )
                _advance(lx);

            /* Hex floats. */
            if(ch == '.') {
                _advance(lx);  /* consume '.' */

                /* Consume hex fraction. No separators allowed. */
                while(
                    ((ch = _peek(lx)) >= '0' && ch <= '9') ||
                     (ch >= 'a' && ch <= 'f') ||
                     (ch >= 'A' && ch <= 'F')
                )
                    _advance(lx);
            }

            /* Consume binary exponent. */
            const char *res = _numeric_consume_exp(lx, 'p');
            if(res != NULL) {  /* some error orccurred */
                token = _error_token(lx, res);
                goto out;
            }
        }
        else if(_match(lx, 'b') || _match(lx, 'B')) {
            /* Consume binary digits. */
            while(((ch = _peek(lx)) >= '0' && ch <= '1') || ch == '\'')
                _advance(lx);
        }
        /* Octal */
        else {
            while(((ch = _peek(lx)) >= '0' && ch <= '7') || ch == '\'')
                _advance(lx);
        }
    }
    /* Decimals. */
    else {
        while(((ch = _peek(lx)) >= '0' && ch <= '9') || ch == '\'')
            _advance(lx);

        /* Floating point. */
        if(_match(lx, '.')) {
            /* Consume floating point digits. */
            while(((ch = _peek(lx)) >= '0' && ch <= '9') || ch == '\'')
                _advance(lx);
        }

        /* Consume decimal exponent. */
        const char *res = _numeric_consume_exp(lx, 'e');
        if(res != NULL) {  /* some error happened */
            token = _error_token(lx, res);
            goto out;
        }
    }

    /* Handle suffixes: u U l L f F */
    /* Consider this: 0x1A20p2u (notice the u at the end denoting unsigned).
       Which is fine as a token, but is syntactially wrong. This should be
       handled in the parser when we do syntactical analysis. */
    const char *const suffixes = "ulfULF";
    while((ch = _peek(lx))) {
        bool match = false;
        for(int i = 0; i < 6; i++) {
            if(ch == suffixes[i]) {
                match = true;
                break;
            }
        }

        if(match) _advance(lx);
        else break;
    }

    token = _make_token(lx, TOKEN_NUMBER);

out:
    return token;
}

static token_t _identifier(lex_t *restrict lx) {
    /* Consume all alphanumeric chars. */
    char ch;
    while(_is_alpha(ch = _peek(lx)) || (ch >= '0' && ch <= '9'))
        _advance(lx);

    /* Keyword lookup. */
    const _lex_keyword_t *kw = _lex_keyword_lookup(lx->start,
        (size_t) (lx->current - lx->start));
    return _make_token(lx, kw != NULL ? kw->type : TOKEN_IDENT);
}

/* Creates and returns a character literal. */
static token_t _char(lex_t *restrict lx) {
    token_t token;
    char ch;

    /* Consume the characters for, e.g. U'\u2323'. */
    while((ch = _peek(lx)) != '\'' && !_is_at_end(lx)) {
        if(ch == '\n') {
            token = _error_token(lx, "missing terminating ' character");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') _advance(lx);
        _advance(lx);
    }

    if(_is_at_end(lx)) {
        token = _error_token(lx, "unterminated character literal");
        goto end;
    }

    /* Consume ' */
    _advance(lx);
    token = _make_token(lx, TOKEN_CHAR);

end:
    return token;
}

/* Consumes and returns a string literal. */
static token_t _string(lex_t *restrict lx) {
    token_t token;
    char ch;

    /* Consume string characters. */
    while((ch = _peek(lx)) != '"' && !_is_at_end(lx)) {
        if(ch == '\n') {
            token = _error_token(lx, "missing terminating \" character");
            goto end;
        }

        /* Escape characters. */
        if(ch == '\\') _advance(lx);
        _advance(lx);
    }

    if(_is_at_end(lx)) {
        token = _error_token(lx, "unterminated string");
        goto end;
    }

    /* Consume ' */
    _advance(lx);
    token = _make_token(lx, TOKEN_STRING);

end:
    return token;
}


int lex_create(lex_t *restrict lx, const char *filename, const char *source) {
    lx->start = lx->current = source;
    lx->loc.filename = filename;
    lx->loc.row = 1;
    lx->loc.col = 1;

    return MCC_OK;
}

token_t lex_scan_token(lex_t *restrict lx) {
    token_t token;

    /* Remove whitepsaces and comments, we don't need them. */
    _skip_whitespaces_and_comments(lx);

    /* New token. */
    lx->start = lx->current;

    if(_is_at_end(lx)) {
        token = _make_token(lx, TOKEN_EOF);
        goto end;
    }

    char ch = _advance(lx);
    /* A number. */
    if(_is_digit(ch)) { token = _numeric(lx, ch); goto end; }

    /* Identifiers, string and char literals. */
    else if(_is_alpha(ch)) {
        /* Might be string/char. */
        if(ch == 'u' || ch == 'U' || ch == 'L') {
            ch = _peek(lx);

            /* A character. */
            if(ch == '\'') {
                _advance(lx);  /* consume ' */
                token = _char(lx);
                goto end;
            }
            /* A string. */
            else if(ch == '"') {
                _advance(lx);  /* consume " */
                token = _string(lx);
                goto end;
            }
        }

        /* Otherwise it's an identifier. */
        token = _identifier(lx);
        goto end;
    }

    switch(ch) {
        case '(': token = _make_token(lx, TOKEN_LPAREN); goto end;
        case ')': token = _make_token(lx, TOKEN_RPAREN); goto end;
        case '{': token = _make_token(lx, TOKEN_LBRACE); goto end;
        case '}': token = _make_token(lx, TOKEN_RBRACE); goto end;
        case '[': token = _make_token(lx, TOKEN_LSQUARE); goto end;
        case ']': token = _make_token(lx, TOKEN_RSQUARE); goto end;
        case ',': token = _make_token(lx, TOKEN_COMMA); goto end;
        case ':': token = _make_token(lx, TOKEN_COLON); goto end;
        case ';': token = _make_token(lx, TOKEN_SEMICOLON); goto end;
        case '?': token = _make_token(lx, TOKEN_QUESTION); goto end;
        case '~': token = _make_token(lx, TOKEN_NOT); goto end;

        /* Two character operators. */
        case '*':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_MULASGN : TOKEN_STAR);
            goto end;

        case '/':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_DIVASGN : TOKEN_SLASH);
            goto end;

        case '%':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_MODASGN : TOKEN_PERCENT);
            goto end;

        case '=':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_EQ : TOKEN_ASGN);
            goto end;

        case '!':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_NE : TOKEN_LOGNOT);
            goto end;

        case '^':
            token = _make_token(lx, _match(lx, '=') ?
                TOKEN_XORASGN : TOKEN_XOR);
            goto end;

        // TODO: Handle special preprocessing tokens.
        case '#':
            token = _make_token(lx, _match(lx, '#') ?
                TOKEN_HHASH : TOKEN_HASH);
            goto end;

        case '.': {
            /* '...' token. */
            if(_peek(lx) == '.' && _peek_next(lx) == '.') {
                _advance(lx); _advance(lx);
                token = _make_token(lx, TOKEN_ELLIPSIS);
                goto end;
            }
            if(_is_digit(_peek(lx))) {
                token = _numeric(lx, ch);
                goto end;
            }
            token = _make_token(lx, TOKEN_DOT);
            goto end;
        }

        case '+': {
            if(_match(lx, '+')) { token = _make_token(lx, TOKEN_INC); goto end; }
            if(_match(lx, '=')) { token = _make_token(lx, TOKEN_ADDASGN); goto end; }
            token = _make_token(lx, TOKEN_PLUS);
            goto end;
        }

        case '-': {
            if(_match(lx, '-')) { token = _make_token(lx, TOKEN_DEC); goto end; }
            if(_match(lx, '>')) { token = _make_token(lx, TOKEN_ARROW); goto end; }
            if(_match(lx, '=')) { token = _make_token(lx, TOKEN_SUBASGN); goto end; }
            token = _make_token(lx, TOKEN_MINUS);
            goto end;
        }

        case '<': {
            /* << */
            if(_match(lx, '<')) {
                /* <<= */
                if (_match(lx, '=')) {
                    token = _make_token(lx, TOKEN_SHLASGN);
                    goto end;
                }
                token = _make_token(lx, TOKEN_SHL);
                goto end;
            }

            /* <= */
            if(_match(lx, '=')) {
                token = _make_token(lx, TOKEN_LE);
                goto end;
            }
            token = _make_token(lx, TOKEN_LT);
            goto end;
        }

        case '>': {
            /* >> */
            if(_match(lx, '>')) {
                /* >>= */
                if (_match(lx, '=')) {
                    token = _make_token(lx, TOKEN_SHRASGN);
                    goto end;
                }
                token = _make_token(lx, TOKEN_SHR);
                goto end;
            }

            /* >= */
            if(_match(lx, '=')) {
                token = _make_token(lx, TOKEN_GE);
                goto end;
            }
            token = _make_token(lx, TOKEN_GT);
            goto end;
        }

        case '&': {
            /* && */
            if(_match(lx, '&')) {
                token = _make_token(lx, TOKEN_LOGAND);
                goto end;
            }

            /* &= */
            if(_match(lx, '=')) {
                token = _make_token(lx, TOKEN_ANDASGN);
                goto end;
            }
            token = _make_token(lx, TOKEN_AND);
            goto end;
        }

        case '|': {
            /* || */
            if(_match(lx, '|')) {
                token = _make_token(lx, TOKEN_LOGOR);
                goto end;
            }

            /* |= */
            if(_match(lx, '=')) {
                token = _make_token(lx, TOKEN_ORASGN);
                goto end;
            }
            token = _make_token(lx, TOKEN_OR);
            goto end;
        }

        case '\'':
            token = _char(lx);
            goto end;

        case '"':
            token = _string(lx);
            goto end;
    }

    /* Unsupported character. */
    token = _error_token(lx, "unrecognized character");

end:
    return token;
}

int lex_scan_tokens(lex_t *restrict lx, buffer_t *restrict buff) {
    int res;
    token_t token;
    token.type = TOKEN_FOOBAR;

    /* Scan and push tokens until EOF. */
    while(token.type != TOKEN_EOF) {
        token = lex_scan_token(lx);
        if(!MCC_ISOK(res = buffer_add(buff, &token)))
            break;
    }

    return res;
}
