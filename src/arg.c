#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include "arg.h"
#include "diag.h"
#include "utils/buffer.h"

/* Return 0 -> reconnaissance argument, exit the compiler.
   Return -<something> -> Some error happened, exit the compiler.
   Return +<something> -> All ok. */
typedef int (*callback_fn)(int i, int argc, char *argv[],
    compile_ctx_t *restrict cctx);

typedef struct opt {
    /* Long option + '\0' + short option + '\0' + argument info + '\0' */
    const char *name;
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


/* Argument errors. */
static void arg_err(const char *fmt, ...) {
    fprintf(stderr, COLOR_BOLD "mcc: " COLOR_ERR "error: " COLOR_RESET);

    va_list va;
    va_start(va, fmt);
    vfprintf(stderr, fmt, va);
    va_end(va);
}


/* Arguments table. */
// TODO: Maybe use hashmap in the future.
static opt_t opts[] = {
    { "--help\0-h\0\0",          "Display this information", cb_help },
    { "--output\0-o\0[file]\0",  "Set output file", cb_out },
    { "--ast\0-a\0\0",           "Generate and print AST and exit", cb_ast }
};
static int nopts = (int) sizeof(opts) / sizeof(opt_t);


/* Parse arguments and populate compile context. */
arg_status_t parse_args(int argc, char *argv[], compile_ctx_t *restrict cctx) {
    arg_status_t res = ARG_STATUS_OK;

    /* Buffer to store input files. */
    buffer_t src_files;
    if(!STATUS_ISOK(BUFFER_CREATE(&src_files, char))) goto ahh_shit;

    int i = 1;
    int srcs = 0;
    while(i < argc) {
        const char *argument = argv[i];
        int arg_len = (int) strlen(argument);
        bool match = false;  /* we matched an argument. */
        /* Loop around argument table. */
        for(int j = 0; j < nopts; j++) {
            opt_t opt = opts[j];

            /* Long match. */
            int long_length = (int) strlen(opt.name);
            if(arg_len == long_length && !strcmp(argument, opt.name)) {
                match = true;
                i = opt.cb(i, argc, argv, cctx);
                break;
            }

            /* Short match. */
            const char *short_name = opt.name + long_length + 1;
            int short_length = (int) strlen(short_name);
            if(arg_len == short_length && !strcmp(argument, short_name)) {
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

        /* Otherwise it's a source file. */
        if(!STATUS_ISOK(buffer_concat(&src_files, (void *) argument)))
            goto ahh_shit;
        /* Add termination character '\0'. */
        char tc = '\0';
        if(!STATUS_ISOK(buffer_add(&src_files, &tc))) goto ahh_shit;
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
        opt_t opt = opts[i];
        int long_length = strlen(opt.name);
        const char *short_name = opt.name + long_length + 1;
        const char *arg_desc = opt.name + long_length + strlen(short_name) + 2;

        char name_with_arg[128];
        if(*arg_desc != '\0') {
            snprintf(name_with_arg, sizeof(name_with_arg), "%s %s", opt.name,
                arg_desc);
        } else snprintf(name_with_arg, sizeof(name_with_arg), "%s", opt.name);

        printf("  %-20s %-2s  %s\n", name_with_arg, short_name, opt.desc);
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
