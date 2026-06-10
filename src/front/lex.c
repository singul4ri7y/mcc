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
    if(_is_at_end(lx))
        return '\0';

    char ch = *lx->current++;
    /* Handle row and columns. */
    if(ch == '\n') {  /* newline */
        lx->loc.row++;
        lx->loc.col = 1;
    } else lx->loc.col++;

    return ch;
}

/* Take a peek at the current character. */
static char _peek(lex_t *restrict lx) {
    if(_is_at_end(lx))
        return '\0';

    return *lx->current;
}

/* Take a peek at the next character, if there is any. */
static char _peek_next(lex_t *restrict lx) {
    if(_is_at_end(lx))
        return '\0';

    return lx->current[1];
}

/* Consume a character and return true if matches. Return false otherwise. */
static bool _match(lex_t *restrict lx, const char expected) {
    if(_peek(lx) == expected) {
        _advance(lx);
        return true;
    }

    return false;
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
                    while(!_is_at_end(lx)) {
                        if(_advance(lx) == '*' && _advance(lx) == '/')
                            break;
                    }
                } else return;
            } break;

            /* No whitespace or comment. */
            default: return;
        }
    }
}

/* Consumes exponential section of the number. Returns error message. */
static const char *_numeric_consume_exp(lex_t *restrict lx, const char exp) {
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
        if(ch < '0' || ch > '9')
            return "exponent have no digit";
        /* Consume the digits. */
        while((ch = _peek(lx)) >= '0' && ch <= '9')
            _advance(lx);
    }

    return NULL;
}

/* Consume numeric lexemes, such as hexadecimals, octals,
   scientific notations in every form etc. */
static token_t _numeric(lex_t *restrict lx, const char first) {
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
            if(res != NULL)  /* some error orccurred */
                return _error_token(lx, res);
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
        if(res != NULL)  /* some error happened */
            return _error_token(lx, res);
    }

    /* Handle suffixes: u U l L f F */
    /* Cosnider this: 0x1A20p2u (notice the u at the end denoting unsigned).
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

    return _make_token(lx, TOKEN_NUMBER);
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
    char ch;

    /* Consume the characters for, e.g. U'\u2323'. */
    while((ch = _peek(lx)) != '\'' && !_is_at_end(lx)) {
        if(ch == '\n')
            return _error_token(lx, "missing terminating ' character");

        /* Escape characters. */
        if(ch == '\\') _advance(lx);
        _advance(lx);
    }

    if(_is_at_end(lx))
        return _error_token(lx, "unterminated character literal");

    /* Consume ' */
    _advance(lx);
    return _make_token(lx, TOKEN_CHAR);
}

/* Consumes and returns a string literal. */
static token_t _string(lex_t *restrict lx) {
    char ch;

    /* Consume string characters. */
    while((ch = _peek(lx)) != '"' && !_is_at_end(lx)) {
        if(ch == '\n')
            return _error_token(lx, "missing terminating \" character");

        /* Escape characters. */
        if(ch == '\\') _advance(lx);
        _advance(lx);
    }

    if(_is_at_end(lx))
        return _error_token(lx, "unterminated string");

    /* Consume ' */
    _advance(lx);
    return _make_token(lx, TOKEN_STRING);
}



int lex_create(lex_t *restrict lx, const char *filename, const char *source) {
    lx->start = lx->current = source;
    lx->loc.filename = filename;
    lx->loc.row = 1;
    lx->loc.col = 1;

    return MCC_OK;
}

token_t lex_scan_token(lex_t *restrict lx) {
    _skip_whitespaces_and_comments(lx);

    /* New token. */
    lx->start = lx->current;

    if(_is_at_end(lx))
        return _make_token(lx, TOKEN_EOF);

    char ch = _advance(lx);
    /* A number. */
    if(_is_digit(ch)) return _numeric(lx, ch);

    /* Identifiers, string and char literals. */
    else if(_is_alpha(ch)) {
        /* Might be string/char. */
        if(ch == 'u' || ch == 'U' || ch == 'L') {
            ch = _peek(lx);

            /* A character. */
            if(ch == '\'') {
                _advance(lx);  /* consume ' */
                return _char(lx);
            }
            /* A string. */
            else if(ch == '"') {
                _advance(lx);  /* consume " */
                return _string(lx);
            }
        }

        /* Otherwise it's an identifier. */
        return _identifier(lx);
    }

    switch(ch) {
        case '(': return _make_token(lx, TOKEN_LPAREN);
        case ')': return _make_token(lx, TOKEN_RPAREN);
        case '{': return _make_token(lx, TOKEN_LBRACE);
        case '}': return _make_token(lx, TOKEN_RBRACE);
        case '[': return _make_token(lx, TOKEN_LSQUARE);
        case ']': return _make_token(lx, TOKEN_RSQUARE);
        case ',': return _make_token(lx, TOKEN_COMMA);
        case ':': return _make_token(lx, TOKEN_COLON);
        case ';': return _make_token(lx, TOKEN_SEMICOLON);
        case '?': return _make_token(lx, TOKEN_QUESTION);
        case '~': return _make_token(lx, TOKEN_NOT);

        /* Two character operators. */
        case '*': return _make_token(lx, _match(lx, '=') ?
            TOKEN_MULASGN : TOKEN_STAR);
        case '/': return _make_token(lx, _match(lx, '=') ?
            TOKEN_DIVASGN : TOKEN_SLASH );
        case '%': return _make_token(lx, _match(lx, '=') ?
            TOKEN_MODASGN : TOKEN_PERCENT);
        case '=': return _make_token(lx, _match(lx, '=') ?
            TOKEN_EQ : TOKEN_ASGN);
        case '!': return _make_token(lx, _match(lx, '=') ?
            TOKEN_NE : TOKEN_LOGNOT);
        case '^': return _make_token(lx, _match(lx, '=') ?
            TOKEN_XORASGN : TOKEN_XOR);
        // TODO: Handle special preprocessing tokens.
        case '#': return _make_token(lx, _match(lx, '#') ?
            TOKEN_HHASH : TOKEN_HASH);

        case '.': {
            /* '...' token. */
            if(_match(lx, '.') && _match(lx, '.'))
                return _make_token(lx, TOKEN_ELLIPSIS);
            if(_is_digit(_peek(lx)))
                return _numeric(lx, ch);
            return _make_token(lx, TOKEN_DOT);
        }

        case '+': {
            if(_match(lx, '+')) return _make_token(lx, TOKEN_INC);
            if(_match(lx, '=')) return _make_token(lx, TOKEN_ADDASGN);
            return _make_token(lx, TOKEN_PLUS);
        }

        case '-': {
            if(_match(lx, '-')) return _make_token(lx, TOKEN_DEC);
            if(_match(lx, '>')) return _make_token(lx, TOKEN_ARROW);
            if(_match(lx, '=')) return _make_token(lx, TOKEN_SUBASGN);
            return _make_token(lx, TOKEN_MINUS);
        }

        case '<': {
            /* << */
            if(_match(lx, '<')) {
                /* <<= */
                if (_match(lx, '='))
                    return _make_token(lx, TOKEN_SHLASGN);
                return _make_token(lx, TOKEN_SHL);
            }

            /* <= */
            if(_match(lx, '='))
                return _make_token(lx, TOKEN_LE);
            return _make_token(lx, TOKEN_LT);
        }

        case '>': {
            /* >> */
            if(_match(lx, '>')) {
                /* >>= */
                if (_match(lx, '='))
                    return _make_token(lx, TOKEN_SHRASGN);
                return _make_token(lx, TOKEN_SHR);
            }

            /* >= */
            if(_match(lx, '='))
                return _make_token(lx, TOKEN_GE);
            return _make_token(lx, TOKEN_GT);
        }

        case '&': {
            /* && */
            if(_match(lx, '&'))
                return _make_token(lx, TOKEN_LOGAND);

            /* &= */
            if(_match(lx, '='))
                return _make_token(lx, TOKEN_ANDASGN);
            return _make_token(lx, TOKEN_AND);
        }

        case '|': {
            /* || */
            if(_match(lx, '|'))
                return _make_token(lx, TOKEN_LOGOR);

            /* |= */
            if(_match(lx, '='))
                return _make_token(lx, TOKEN_ORASGN);
            return _make_token(lx, TOKEN_OR);
        }

        case '\'': return _char(lx);
        case '"': return _string(lx);
    }

    /* Unsupported character. */
    return _error_token(lx, "unrecognized character");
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
