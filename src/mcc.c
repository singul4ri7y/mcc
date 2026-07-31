#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <errno.h>
#include "mcc.h"
#include "diag.h"
#include "utils/buffer.h"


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
    if(!STATUS_ISOK(BUFFER_CREATE(&offset_buff, uint32_t))) goto oh_no;

    /* First line starts from offset 0, which in our case is the length of the
       filename. */
    uint32_t i = (uint32_t) strlen(src->name_and_content) + 1;
    uint32_t total_length = i + (uint32_t) strlen(src->name_and_content + i + 1);
    /* First line. */
    if(!STATUS_ISOK(buffer_add(&offset_buff, &i))) goto oh_no;
    for(; i < total_length; i++) {
        if(src->name_and_content[i] == '\n') {
            uint32_t line = i + 1;  /* excluding '\n'. */
            if(!STATUS_ISOK(buffer_add(&offset_buff, &line))) goto oh_no;
        }
    }

    /* Migrate buffer so that we can grab and work with the raw pointer. */
    if(!STATUS_ISOK(buffer_arena_migrate(&offset_buff, arena))) goto oh_no;

    /* Retrieve raw pointer now, we are in arena. */
    src->line_offsets = (uint32_t *) buffer_retrieve(&offset_buff, &src->nlines);
    goto ok;

oh_no:
    death_completes_life("failed to compute lines for source '%s', %s",
        src->name_and_content, strerror(errno));

ok:
    return;
}

/* Prepares a single source file and src_t structure. */
static void prepare_c_src(
    src_t *restrict src, arena_t *restrict arena,
    const char *filepath
) {
    memset(src, 0, sizeof(*src));

    const char *absolute_path = get_absolute_path_of_file(filepath);
    if(absolute_path == NULL) goto ahh_fuck;
    size_t absolute_path_length = strlen(absolute_path);

    FILE *file = fopen(absolute_path, "r");
    if(file == NULL) goto ahh_fuck;

    /* Get source size. */
    fseek(file, 0L, SEEK_END);
    size_t src_length = (size_t) ftell(file);
    rewind(file);

    char *buff = ARENA_NEW_N(arena, char,
        absolute_path_length + src_length + 2);  /* +2 for two '\0' char */
    if(buff == NULL) goto ahh_fuck;

    /* Copy and read contents. */
    strcpy(buff, absolute_path);
    size_t total_read = fread(buff + absolute_path_length + 1, sizeof(char),
        src_length, file);
    if(total_read != src_length) goto ahh_fuck;

    /* Compute line offset information for diagnostics. */
    src->name_and_content = buff;
    compute_lines(src, arena);
    goto ok;

ahh_fuck:
    death_completes_life("failed to prepare source '%s': %s", filepath,
        strerror(errno));

ok:
    free((void *) absolute_path);
}



/* Driver code to orchestrate the compilation. */
status_t driver(compile_ctx_t *restrict cctx) {
    arena_t arena;
    arena_create(&arena, 0);

    src_t src;
    prepare_c_src(&src, &arena, cctx->srcs);

    buffer_t report;
    BUFFER_CREATE(&report, diag_t);

    diag_t diag;
    span_t span;
    memset(&diag, 0, sizeof(diag));
    memset(&span, 0, sizeof(span));

    span.start.row = 2;
    span.start.col = 30;
    span.start.length = 21;
    span.end.row = 4;
    span.end.col = 1;
    span.end.length = 1;

    diag.span = &span;
    diag.data = "\u0003some error happened, required 'something'\0'something' here";
    diag.next = NULL;

    diag_t followup;
    memset(&followup, 0, sizeof(diag_t));
    followup.data = "\u0001some stuff happened, be noted\0notice here";
    diag.next = &followup;

    span_t followup_span;
    followup_span.start = (src_loc_t) { .row = 1, .col = 16, .length = 1 };
    followup_span.end = (src_loc_t) { .row = 1, .col = 16, .length = 1 };
    followup.span = &followup_span;

    diag_t help;
    memset(&help, 0, sizeof(help));
    help.data = "\u0000fix this shit\0\0";
    followup.next = &help;

    buffer_add(&report, &diag);
    diag_dump(&report, &src);


    return STATUS_OK;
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
#endif  // _WIN32
}

/* Populates compile context with default values. */
status_t compile_ctx_create(compile_ctx_t *restrict cctx) {
    status_t res = STATUS_OK;
    if(cctx == NULL) { res = STATUS_NOARG; goto out; }

    memset(cctx, 0, sizeof(*cctx));
    cctx->flags.std = STD_C99;
    /* By default perform every stage, except printing AST and outputing IR. */
    cctx->flags.stage = STAGE_PREPROCESS | STAGE_COMPILE | STAGE_LINK;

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
