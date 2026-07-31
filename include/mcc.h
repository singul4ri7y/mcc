#ifndef MCC_H
#define MCC_H

#include <stdint.h>
#include <stddef.h>
#include "status.h"

typedef struct src {
    /* Source content starts immediately after the absolute file path with
       '\0'. */
    const char *name_and_content;
    uint32_t *line_offsets;
    size_t nlines;
} src_t;

typedef enum std {
    STD_C99
} std_t;

typedef enum stage {
    STAGE_PREPROCESS = 1 << 0,  /* --preprocess, -p */
    STATGE_AST       = 1 << 1,  /* --ast, -a -> print ast */
    STAGE_IR         = 1 << 2,  /* --ir, -i */
    STAGE_COMPILE    = 1 << 3,  /* --compile, -c */
    STAGE_LINK       = 1 << 4   /* default */
} stage_t;

typedef struct compile_ctx {
    const char *out;  /* output filename */
    /* Multiple '\0' terminated source filename/filepath in a single buffer. */
    const char *srcs;
    uint16_t nsrcs;  /* no of sources, 65535 max */

    struct {
        std_t std : 8;
        stage_t stage: 8;
    } flags;
} compile_ctx_t;

/* Driver code to orchestrate the compilation. */
status_t driver(compile_ctx_t *restrict cctx);

/* Die after last words :(. */
void death_completes_life(const char *fmt, ...);

/* Virtual Terminal Processing enable for color texts, for Windows only. */
void vtp_enable(void);

/* Populates compile context with default values. */
status_t compile_ctx_create(compile_ctx_t *restrict cctx);

/* Releases compile context. */
void compile_ctx_release(compile_ctx_t *restrict cctx);

#endif  // MCC_H
