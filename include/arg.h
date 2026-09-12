#ifndef MCC_ARG_H
#define MCC_ARG_H

#include "mcc.h"

/* Reconnaissance argument -> information arguments e.g. --help */
typedef enum arg_status {
    ARG_STATUS_RECON = 1,
    ARG_STATUS_ERROR = -1,
    ARG_STATUS_OK = 0
} arg_status_t;

/* Parse arguments and populate compile context. */
arg_status_t parse_args(int argc, char *argv[], compile_ctx_t *restrict cctx);

#endif  /* MCC_ARG_H */
