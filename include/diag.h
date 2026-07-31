#ifndef MCC_DIAG_H
#define MCC_DIAG_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "mcc.h"
#include "utils/buffer.h"

/* Terminal colors for niceties. */
#define COLOR_HELP     "\x1b[1;32m"  /* green */
#define COLOR_NOTE     "\x1b[1;36m"  /* cyan */
#define COLOR_ERR      "\x1b[1;31m"  /* red */
#define COLOR_WARN     "\x1b[1;33m"  /* yellow */
#define COLOR_RESET    "\x1b[0m"     /* reset */
#define COLOR_BOLD     "\x1b[1m"     /* bold font */


typedef enum diag_kind {
    DIAG_HELP,
    DIAG_NOTE,
    DIAG_WARN,
    DIAG_ERR,
    DIAG_FATAL
} diag_kind_t;

/* Location information and span. */
typedef struct src_loc { uint64_t row : 24, col : 24, length : 16; } src_loc_t;
typedef struct span { src_loc_t start, end; } span_t;

typedef struct diag {
    /* Single byte diag_kind_t + summary + '\0' + label + '\0'. */
    void *data;
    struct diag *next;  /* followup diagnostics */
    span_t *span;
} diag_t;

/* Renders diagnostics. Returns true in case of errors. */
bool diag_dump(buffer_t *restrict report, src_t *restrict src);

#endif  // MCC_DIAG_H
