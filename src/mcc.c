#include <stdio.h>
#include "utils/buffer.h"
#include "lex.h"

// int compile_file(const char *in_name, const char *out_name, int flags) {
//     return 0;
// }

int main() {
    lex_t lx;
    lex_create(&lx, "main.c", "/*/int main() {\nauto x = 0x1'0aaa.8p-10ulllFLU; \nreturn 0;\n/* comment\n */\n_Bool;\n\"this is a string\"; 'a char; } ident");

    buffer_t buff;
    BUFFER_CREATE(&buff, token_t);
    lex_scan_tokens(&lx, &buff);

    BUFFER_FOREACH(&buff, token_t, token) {
        printf("%s:%d:%d  %.*s   %d\n", token->loc.filename, token->loc.row, token->loc.col, token->length, token->start, token->length);
    }

    printf("Material C");
    return 0;
}
