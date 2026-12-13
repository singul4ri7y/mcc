#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <errno.h>
#include "mcc.h"
#include "ast.h"
#include "mcir.h"
#include "diag.h"
#include "status.h"
#include "std.h"
#include "utils/arena.h"
#include "utils/buffer.h"
#include "parser.h"


#ifdef _WIN32
#include <windows.h>

static const char* get_absolute_path_of_file(const char* relative_path) {
    char buff[MAX_PATH];
    (void) GetFullPathNameA(relative_path, MAX_PATH, buff, NULL);
    return strdup(buff);
}
#elif defined(__unix__) || defined(__MACH__)
static const char* get_absolute_path_of_file(const char* relative_path) {
    return realpath(relative_path, NULL);
}
#endif


/* Computes the line offset of the source. Migrates the line offset buffer to
   arena. */
static void compute_lines(src_t *restrict src, arena_t *restrict arena) {
    buffer_t offset_buff;
    status_t stat = BUFFER_CREATE(&offset_buff, uint32_t);
    if(!STATUS_ISOK(stat)) goto oh_no;

    /* First line starts from offset 0. */
    uint32_t i = 0;
    uint32_t total_length = (uint32_t) strlen(src->content);
    /* First line. */
    stat = buffer_add(&offset_buff, &i);
    if(!STATUS_ISOK(stat)) goto oh_no;
    for(; i < total_length; i++) {
        if(src->content[i] == '\n') {
            uint32_t line = i + 1;  /* excluding '\n'. */
            stat = buffer_add(&offset_buff, &line);
            if(!STATUS_ISOK(stat)) goto oh_no;
        }
    }

    /* Migrate buffer so that we can grab and work with the raw pointer. */
    stat = buffer_arena_migrate(&offset_buff, arena);
    if(!STATUS_ISOK(stat)) goto oh_no;

    /* Retrieve raw pointer now, we are in arena. */
    src->line_offsets = (uint32_t *) buffer_retrieve(&offset_buff,
        &src->nlines);
    goto ok;

oh_no:
    death_completes_life("failed to compute lines for source '%s', %s",
        src->name, strerror(errno));

ok:
    return;
}

/* Prepares a single source file and src_t structure. */
static void prepare_src(
    src_t *restrict src, arena_t *restrict arena,
    const char *filepath
) {
    memset(src, 0, sizeof(*src));

    FILE *file = NULL;
    const char *absolute_path = get_absolute_path_of_file(filepath);
    if(absolute_path == NULL) goto ahh_fuck;
    /* Save as filename. */
    src->name = arena_strdup(arena, absolute_path);

    file = fopen(absolute_path, "r");
    if(file == NULL) goto ahh_fuck;

    /* Get source size. */
    fseek(file, 0L, SEEK_END);
    size_t src_length = (size_t) ftell(file);
    rewind(file);

    char *buff = ARENA_NEW_N(arena, char, src_length + 1);
    if(buff == NULL) goto ahh_fuck;

    /* Read contents. */
    size_t total_read = fread(buff, sizeof(char),
        src_length, file);
    if(total_read != src_length) goto ahh_fuck;

    /* Compute line offset information for diagnostics. */
    src->content = buff;
    compute_lines(src, arena);
    goto ok;

ahh_fuck:
    death_completes_life("failed to prepare source '%s': %s", filepath,
        strerror(errno));

ok:
    fclose(file);
    free((void *) absolute_path);
}



/* Driver code to orchestrate the compilation. */
status_t driver(compile_ctx_t *restrict cctx) {
    status_t res = STATUS_OK;

    /* Arena to store AST bits and pieces. */
    arena_t ast_arena = { 0 };
    res = arena_create(&ast_arena, ARENA_DEFAULT_REGION_SIZE);
    if(!STATUS_ISOK(res))
        death_completes_life("failed to create AST arena, abort.");

    /* Arena dedicateed to MCIR, diagnostics and miscellaneous stuffs. */
    arena_t mcir_arena = { 0 };
    res = arena_create(&mcir_arena, ARENA_DEFAULT_REGION_SIZE);
    if(!STATUS_ISOK(res))
        death_completes_life("failed to create MCIR and misc. arena, abort.");

    /* Buffer to store all the diagnostics. */
    buffer_t report = { 0 };
    res = BUFFER_CREATE(&report, diag_t);
    if(!STATUS_ISOK(res)) {
        death_completes_life("failed to create report buffer to store "
                             "diagnostcs, abort.");
    }

    buffer_t decls = { 0 };
    res = BUFFER_CREATE(&decls, decl_t);
    if(!STATUS_ISOK(res)) {
        death_completes_life("failed to create external declaration buffer, "
                             "abort.");
    }

    buffer_t spans = { 0 };
    res = BUFFER_CREATE(&spans, span_t);
    if(!STATUS_ISOK(res))
        death_completes_life("failed to create buffer to store spans, abort.");

    parser_t parser = { 0 };
    res = parser_create(&parser, cctx, &ast_arena, &mcir_arena);
    if(!STATUS_ISOK(res))
        death_completes_life("failed to create parser, abort.");

    mcir_ctx_t mctx = { 0 };
    res = mcir_ctx_create(&mctx, &mcir_arena, &report, cctx->flags.std);
    if(!STATUS_ISOK(res))
        death_completes_life("failed to create MCIR context, abort.");

    /* Holds the entire MCIR lowered and lightly checked from AST. Reset/init
       happens during mcir_lower_mc_translation_unit() call. Consider this as
       the frontend to mcir_ctx_t. */
    mcir_t mcir = { 0 };

    /* Main compilation loop. */
    const char *source_file = cctx->srcs;
    src_t src = { 0 };
    for(int i = 0; i < cctx->nsrcs; i++) {
        /* Reset states. */
        arena_reset(&mcir_arena);
        buffer_reset(&report);
        buffer_reset(&spans);

        // TODO: Support for other source files and stage recognition from
        // source.
        prepare_src(&src, &mcir_arena, source_file);

        // TODO: Add preprocessor stage here.

        /* Parser reload/reset happens here. */
        res = parse_mc_translation_unit(&parser, &report, &decls, &spans,
            src.content);

        /* Print AST stage. */
        if(cctx->flags.stage == STAGE_AST) {
            diag_dump(&report, &spans, &src);
            ast_dump_mc_translation_unit(&decls, &spans);
            goto end;
        }

        // TODO: Add lowering stage check.
        res = mcir_lower_mc_translation_unit(&mctx, &mcir, &decls);

        /* We no longer need the AST. */
        arena_reset(&ast_arena);
        buffer_reset(&decls);

        /* If compiler generates warnings and/or notes, it's still a successful
           compilation. So, dump reports if there is any. */
        if(report.count != 0) diag_dump(&report, &spans, &src);
        source_file += strlen(source_file) + 1;
    }

end:
    arena_release(&ast_arena);
    arena_release(&mcir_arena);
    mcir_ctx_release(&mctx);
    buffer_release(&report);
    buffer_release(&decls);
    buffer_release(&spans);
    parser_release(&parser);

    return res;
}

/* Die after last words :(. */
void death_completes_life(const char *fmt, ...) {
    (void) fprintf(stderr, COLOR_BOLD "mcc: " COLOR_ERR "fatal error: "
        COLOR_RESET);

    va_list va;
    va_start(va, fmt);
    (void) vfprintf(stderr, fmt, va);
    putc('\n', stderr);
    va_end(va);

    exit(EXIT_FAILURE);
}

/* Virtual Terminal Processing enable, for Windows only. */
void vtp_enable(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(h, &mode);
    SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif  /* _WIN32 */
}

/* Populates compile context with default values. */
status_t compile_ctx_create(compile_ctx_t *restrict cctx) {
    status_t res = STATUS_OK;
    if(cctx == NULL) { res = STATUS_NOARG; goto out; }

    memset(cctx, 0, sizeof(*cctx));
    cctx->flags.std = std_default();
    /* By default go all the way upto linking stage. */
    cctx->flags.stage = STAGE_LINK;

out:
    return res;
}

/* Releases compile context. */
void compile_ctx_release(compile_ctx_t *restrict cctx) {
    if(cctx == NULL) goto end;

    if(cctx->srcs) free((void *) cctx->srcs);
    if(cctx->out)  free((void *) cctx->out);

end:
    return;
}
