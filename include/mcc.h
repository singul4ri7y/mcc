#ifndef MCC_H
#define MCC_H

#include <stdint.h>
#include <stddef.h>
#include "status.h"


/* Helper on top of death_completes_life(). Invoke when there is a fatal error,
   e.g. OOM. */
#define fatal_error_expansion_(fmt, ...)    death_completes_life(COLOR_BOLD    \
    __FILE__ " at %s() in line %d: " COLOR_RESET fmt, __func__, __LINE__,      \
    __VA_ARGS__)
#define fatal_error(...)    fatal_error_expansion_(__VA_ARGS__, 0)

/* Invalid id. */
#define noid    ((mcc_id_t) 0xFFFFFFFFU)


/* ID or index type. */
typedef uint32_t mcc_id_t;

/* A single processed source. C (or MatC) source for now. */
typedef struct src {
    const char *name;
    const char *content;
    uint32_t *line_offsets;
    size_t nlines;
} src_t;

typedef enum stage {
    STAGE_PREPROCESS,  /* --preprocess, -p */
    STAGE_AST,         /* --ast, -a -> print ast */
    STAGE_IR,          /* --ir, -i */
    STAGE_COMPILE,     /* --compile, -c */
    STAGE_LINK         /* default */
} stage_t;

/* Stores flags, current standards, sources and common stuff which is shared
   across stages. */
typedef struct compile_ctx {
    const char *out;  /* output filename */
    /* Multiple '\0' terminated source filename/filepath in a single buffer. */
    const char *srcs;
    uint16_t nsrcs;  /* no of sources, 65535 max */

    struct {
        uint32_t std : 24;
        uint32_t stage: 8;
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

#endif  /* MCC_H */
