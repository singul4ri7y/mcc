#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "mcc.h"
#include "arg.h"

int main(int argc, char *argv[]) {
    vtp_enable();  /* for windows :( */

    compile_ctx_t cctx;
    (void) compile_ctx_create(&cctx);

    int res = EXIT_SUCCESS;
    /* Parse arguments. */
    switch(parse_args(argc, argv, &cctx)) {
    case ARG_STATUS_RECON:
        goto where_everything_ends;

    case ARG_STATUS_ERROR:
        res = EXIT_FAILURE;
        goto where_everything_ends;

    default: break;
    }

    /* No input files and no reconnaissance. */
    if(cctx.nsrcs == 0) death_completes_life("no input files, abort.");

    /* Invoke compiler driver. */
    res = (driver(&cctx) == STATUS_OK) ? EXIT_SUCCESS : EXIT_FAILURE;

where_everything_ends:
    compile_ctx_release(&cctx);
    return res;
}
