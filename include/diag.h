#ifndef MCC_DIAG_H
#define MCC_DIAG_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include "mcc.h"
#include "utils/buffer.h"

/* Max length allowed for diagnostic summary and label. */
#define DIAG_SUMMARY_MAX_LENGTH    128
#define DIAG_LABEL_MAX_LENGTH      128

/* Indicates no span. */
#define nospan    noid

/* Terminal colors for niceties. */
#define COLOR_HELP     "\x1b[1;32m"  /* green */
#define COLOR_NOTE     "\x1b[1;36m"  /* cyan */
#define COLOR_ERR      "\x1b[1;31m"  /* red */
#define COLOR_WARN     "\x1b[1;33m"  /* yellow */
#define COLOR_RESET    "\x1b[0m"     /* reset */
#define COLOR_BOLD     "\x1b[1m"     /* bold font */

/* Diagnostic types and codes. */
#define DIAG_CODES(Z)                             \
    Z(NONE,           0000U, "none_")             \
    Z(GENERIC,        0001U, "generic")           \
    Z(USUPPORTED,     0002U, "unsupported")       \
    Z(STD_FEATURE,    0003U, "std-feature")       \
\
    /* Static analysis. */                        \
    Z(BAD_SPECIFIERS, 1000U, "bad-specifiers")    \
    Z(UNKNOWN_TYPE,   1001U, "unknown-type")


/* Diagnostic codes. */
typedef enum diag_code {
#define DIAG_CODE_ENUM_(en, _c, _s) DIAG_CODE_##en,
    DIAG_CODES(DIAG_CODE_ENUM_)
#undef DIAG_CODE_ENUM_

    DIAG_CODE_COUNT_
} diag_code_t;

typedef enum diag_kind {
    DIAG_HELP,
    DIAG_NOTE,
    DIAG_WARN,
    DIAG_ERR,

    DIAG_KIND_COUNT_
} diag_kind_t;

/* Location information and span. */
typedef uint32_t span_id_t;
typedef struct src_loc { uint64_t row : 24, col : 24, length : 16; } src_loc_t;
typedef struct span { src_loc_t start, end; } span_t;

/* Diagnostics will be stored in a buffer. The data and followup diagnostics
   will be arena allocated. The diagnostic buffer will not be arena allocated
   because the buffer will be reused over and over after buffer_reset(). We
   are not arena allocating the buffer for two reasons, 1. arena_realloc()
   in is too expensive and wasteful, 2. Storing diagnostic pointers in the
   buffer where the diagnostic is area allocated is bad data-oriented design. */
/* This is probably a bad design, but keeping all the original diagnostics
   close together is cache-friendly and elements will be flushed out on
   buffer_reset() anyway. */
typedef struct diag {
    /* Single byte diag_kind_t + summary + '\0' + label/explanation + '\0'. */
    void *data;
    struct diag *next;  /* followup diagnostics */
    span_id_t span;     /* index in the span table/buffer */
    diag_code_t code;   /* diagnostic warning/error code */
} diag_t;

/* Create and add diagnostic to report buffer. Formatting used in both summary
   and label using the same variable argument list. */
status_t diag_add(
    buffer_t *restrict report, arena_t *restrict arena,
    diag_kind_t kind, span_id_t span, diag_code_t code,
    const char *s_fmt, const char *l_fmt,
    va_list va
);

/* Create and add a followup diagnostic to latest diagnostic in report.
   Formatting used in both summary and label and shares the same variable
   argument list. */
status_t diag_followup(
    buffer_t *restrict report, arena_t *restrict arena,
    diag_kind_t kind, span_id_t span,
    const char *s_fmt, const char *l_fmt,
    va_list va
);

/* Renders diagnostics. Returns true in case of errors. */
bool diag_dump(
    buffer_t *restrict report, buffer_t *restrict spans,
    src_t *restrict src
);

#endif  /* MCC_DIAG_H */
