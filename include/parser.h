#ifndef MCC_PARSER_H
#define MCC_PARSER_H

#include "utils/buffer.h"
#include "ast.h"

typedef struct parser {

} parser_t;


int parse_translation_unit(parser_t *restrict parser, buffer_t *restrict decls);

#endif  // MCC_PARSER_H
