#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include "arg.h"
#include "diag.h"
#include "mcc.h"
#include "utils/buffer.h"

/* Return 0 -> reconnaissance argument, exit the compiler.
   Return -<something> -> Some error happened, exit the compiler.
   Return +<something> -> All ok. */
typedef int (*callback_fn)(int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx);

typedef struct opt {
    const char *l_name;
    const char *s_name;
    const char *arg_info;
    const char *desc;  /* argument description */
    callback_fn cb;
} opt_t;


/* Callback functions. */
static int cb_help(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
);
static int cb_out(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
);
static int cb_ast(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
);
static int cb_std(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
);


/* Argument errors. */
static void arg_err(const char *fmt, ...) {
    fprintf(stderr, COLOR_BOLD "mcc: " COLOR_ERR "error: " COLOR_RESET);

    va_list va;
    va_start(va, fmt);
    vfprintf(stderr, fmt, va);
    va_end(va);

    putc('\n', stderr);
}


/* Arguments table. */
// TODO: Maybe use hashmap in the future.
static opt_t opts[] = {
    { "--help",   "-h",  NULL,         "Display this information", cb_help },
    { "--output", "-o",  "[file]",     "Set output file",          cb_out  },
    { "--ast",    "-a",  NULL,         "Print AST and exit",       cb_ast  },
    { "--std=",   "-s=", "[standard]",
      "Use given C standard, available 'c99' and 'mc27'",          cb_std  }
};
static int nopts = (int) sizeof(opts) / sizeof(opt_t);


/* Parse arguments and populate compile context. */
arg_status_t parse_args(int argc, char *argv[], compile_ctx_t *restrict cctx) {
    arg_status_t res = ARG_STATUS_OK;

    /* Buffer to store input files. */
    buffer_t src_files = { 0 };
    status_t stat = BUFFER_CREATE(&src_files, char);
    if(!STATUS_ISOK(stat)) goto ahh_shit;

    int i = 1;
    int srcs = 0;
    while(i < argc) {
        const char *argument = argv[i];
        int arg_len = (int) strlen(argument);
        bool match = false;  /* we matched an argument. */
        /* Loop around argument table. */
        for(int j = 0; j < nopts; j++) {
            opt_t opt = opts[j];

            /* Long name match. */
            int long_length = (int) strlen(opt.l_name);
            if(
                arg_len >= long_length &&
                !memcmp(argument, opt.l_name, long_length)
            ) {
                match = true;
                i = opt.cb(i, argc, argv, cctx);
                break;
            }

            /* Short match. */
            int short_length = (int) strlen(opt.s_name);
            if(
                arg_len >= short_length &&
                !memcmp(argument, opt.s_name, short_length)
            ) {
                match = true;
                i = opt.cb(i, argc, argv, cctx);
                break;
            }
        }

        /* Reconnaissance argument, exit the compiler. */
        if(i <= 0) {
            buffer_release(&src_files);
            res = (i == 0) ? ARG_STATUS_RECON : ARG_STATUS_ERROR;
            goto ok;
        }

        /* We had a match. */
        if(match) continue;
        /* Not an argument type. Every arguments strings are more or less
           guaranteed to have size of at least 1. */
        if(argument[0] == '-') {
            arg_err("invalid argument " COLOR_BOLD "'%s'" COLOR_RESET
                ", abort.", argument);
            buffer_release(&src_files);
            res = ARG_STATUS_ERROR;
            goto ok;
        }

        /* Otherwise it's a source file. */
        stat = buffer_concat(&src_files, (void *) argument);
        if(!STATUS_ISOK(stat))
            goto ahh_shit;

        /* Add termination character '\0'. */
        char tc = '\0';
        stat = buffer_add(&src_files, &tc);
        if(!STATUS_ISOK(stat)) goto ahh_shit;
        srcs++;

        i++;
    }

    cctx->srcs  = buffer_retrieve(&src_files, NULL);
    cctx->nsrcs = (uint16_t) srcs;
    goto ok;

ahh_shit:
    death_completes_life("failed to parse arguments, %s", strerror(errno));

ok:
    return res;
}

/* --help, -h */
static int cb_help(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
) {
    (void) argc;
    (void) argv;
    (void) cctx;

    printf("Material C Compiler\n");
    printf("Usage: mcc [options] files...\n\n");
    printf("Options:\n");

    for(i = 0; i < nopts; i++) {
        const opt_t *opt = &opts[i];

        char name_with_arg[128];  /* 128 should suffice */
        if(opt->arg_info != NULL) {
            const char *fmt = (opt->l_name[strlen(opt->l_name) - 1] == '=') ?
                "%s%s" :
                "%s %s";

            snprintf(name_with_arg, sizeof(name_with_arg), fmt, opt->l_name,
                opt->arg_info);
        } else {
            snprintf(name_with_arg, sizeof(name_with_arg), "%s", opt->l_name);
        }

        printf("  %-20s %-3s  %s\n", name_with_arg, opt->s_name, opt->desc);
    }
    printf("\n");

    /* Exit the compiler. */
    return 0;
}

/* --output, -o */
static int cb_out(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
) {
    int res = i + 2;
    if(i + 1 >= argc) {
        arg_err("argument after " COLOR_BOLD "'-o'" COLOR_RESET " missing "
                "(expected filename)\n");
        res = -1;
        goto end;
    }

    cctx->out = strdup(argv[i]);

end:
    return res;
}

/* --ast, -a */
static int cb_ast(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
) {
    (void) argc;
    (void) argv;

    cctx->flags.stage = STAGE_AST;
    return i + 1;
}

/* --std=, -s= */
static int cb_std(
    int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx
) {
    (void) argc;

    int res = i + 1;

    const char *std = strchr(argv[i], '=') + 1;
    if(!strcmp(std, "c99"))
        cctx->flags.std = STD_C99;
    else if(!strcmp(std, "mc27"))
        cctx->flags.std = STD_MC27;
    else {
        arg_err("invalid C standard " COLOR_BOLD "'%s'" COLOR_RESET ", abort.",
            std);
        res = -1;
    }

    return res;
}
