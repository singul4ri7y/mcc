#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include "diag.h"
#include "mcc.h"
#include "quote.h"
#include "utils/buffer.h"


#define UTF8_DIAMOND    "\xE2\x97\x88"
#define UTF8_BULLET     "\xE2\x80\xA2"
#define UTF8_HLINE      "\xE2\x94\x80"
#define UTF8_LL         "\xE2\x94\x94"
#define UTF8_LR         "\xE2\x94\x98"
#define UTF8_UR         "\xE2\x94\x90"
#define UTF8_DCOLON     "\xE2\x88\xB7"
#define UTF8_EMDASH     "\xE2\x80\x94"
#define UTF8_UPARROW    "\xE2\x86\x91"


/* Diagnostic code info. */
typedef struct diag_code_info {
    uint32_t num;
    const char *name;
} diag_code_info_t;


/* Empty span, automatically zeroed out. */
static const span_t no_span;
static diag_code_info_t code_info[DIAG_CODE_COUNT_] = {
#define DIAG_CODE_INFO_(code, num, name)    [DIAG_CODE_##code] = { num, name },
    DIAG_CODES(DIAG_CODE_INFO_)
#undef DIAG_CODE_INFO_
};

/* Sorts and merges two array of diagnostic indicies. */
static void merge(
    const diag_t *restrict report, const span_t *restrict spans,
    int *indicies, int *buff,
    int left, int mid, int right
) {
    /* Prepare temporary array for merging. */
    int nL = mid - left + 1;
    int nR = right - mid;
    int *L = buff;       /* LHS */
    int *R = buff + nL;  /* RHS */
    memcpy(L, indicies + left, nL * sizeof(int));
    memcpy(R, indicies + mid + 1, nR * sizeof(int));

    /* i for LHS, j for RHS and k for OG indicies. */
    int i = 0, j = 0, k = left;
    /* Merge and sort. */
    while(i < nL && j < nR) {
        int span = (report + L[i])->span;
        const span_t *const lhs_span = span < 0 ? &no_span : &spans[span];
        span = (report + R[j])->span;
        const span_t *const rhs_span = span < 0 ? &no_span : &spans[span];

        /* Always prioritize LHS to mintain sorting stability. */
        if(lhs_span->start.row == rhs_span->start.row) {
            /* Sort based on columns. */
            if(lhs_span->start.col <= rhs_span->start.col)
                indicies[k++] = L[i++];
            else indicies[k++] = R[j++];

            continue;
        }

        if(lhs_span->start.row <= rhs_span->start.row)
            indicies[k++] = L[i++];
        else indicies[k++] = R[j++];
    }

    /* Copy out the remaining, one or the other. */
    while(i < nL) indicies[k++] = L[i++];
    while(j < nR) indicies[k++] = R[j++];
}

/* Merge sorts diagnostics in terms of line no. and column no. (if line no. are
   equal). The reason we are using merge sort instead of quick sort is because
   we need to preserve sorting stability for diagnostics which share same
   line no. and column no. */
/* NOTE: Sorts indicies. */
static void msort(
    const diag_t *restrict report, const span_t *restrict spans,
    int *indicies, int *buff,  /* buffer to temporarily store array sides  */
    int left, int right        /* inclusive */
) {
    if(left >= right) goto end;

    int mid = left + (right - left) / 2;
    msort(report, spans, indicies, buff, left, mid);
    msort(report, spans, indicies, buff, mid + 1, right);

    /* Merge while performing sort. */
    merge(report, spans, indicies, buff, left, mid, right);

end:
    return;
}

/* Returns the number of digits in unsigned. */
static inline int num_digits(uint32_t n){
    int res = 1;
    if(n >= 1000000000u)      res = 10;
    else if(n >= 100000000u)  res = 9;
    else if(n >= 10000000u)   res = 8;
    else if(n >= 1000000u)    res = 7;
    else if(n >= 100000u)     res = 6;
    else if(n >= 10000u)      res = 5;
    else if(n >= 1000u)       res = 4;
    else if(n >= 100u)        res = 3;
    else if(n >= 10u)         res = 2;

    return res;
}

/* Renders spaces for diagnostics. */
static inline void diag_render_space(
    bool followup, bool span, bool explanation
) {
    static const char *space = "  ";
    fprintf(stderr, "%s", span ? "    " : space);
    if(followup) fprintf(stderr, "%s", space);
    /* Extra space for explanation. */
    if(explanation) fprintf(stderr, "%s", space);
}

/* Renders a single line (1 based). Returns the length of the line. */
static int line_render(
    const char *line,
    const char *color,
    int start, int length
) {
    const char *newline = strchr(line, '\n');
    int line_length = newline ? (int) (newline - line) : (int) strlen(line);

    /* Uncolored render. */
    fprintf(stderr, "%.*s", start, line);
    fprintf(stderr, "%s", color);  /* start coloring */

    /* We got multi-line span, colorize the entire line. */
    if(length == -1) fprintf(stderr, "%.*s", line_length - start, line + start);
    /* Indicate EOF. */
    else if(newline == NULL) {
        /* Colorize [EOF] if being pointed to. */
        if(start >= line_length) fprintf(stderr, "%s", color);
        fprintf(stderr, "[EOF]");
        if(start >= line_length) fprintf(stderr, "%s", COLOR_RESET);
    }
    /* Color should be at some part of the line. */
    else {
        fprintf(stderr, "%.*s", length, line + start);
        fprintf(stderr, "%s", COLOR_RESET);
        /* Rest of the line uncolored. */
        fprintf(stderr, "%.*s", line_length - start - length,
            line + start + length);
    }
    putc('\n', stderr);

    return line_length;
}

/* Returns true if span indicates the same location. */
static inline bool span_single_tok(span_t *restrict span) {
    return span->start.row == span->end.row &&
        span->start.col == span->end.col;
}

/* Renders the a single span with relevant line in the source. */
static void span_render(
    span_t *restrict span,
    src_t *restrict src,
    const char *color,
    bool followup
) {
    /* If there is no span. */
    if(span == NULL) goto end;

    int gutter = num_digits((uint32_t) span->end.row);
    bool single = span_single_tok(span);  /* span represent a single token */
    /* Same line but multi-token span. */
    bool different = (span->start.row == span->end.row &&
        span->start.col != span->end.col);
    /* Span spans multiline. */
    bool multiline = span->start.row != span->end.row;

    /* Rendering. */
    /* First line. */
    diag_render_space(followup, true, false);
    fprintf(stderr, "%*u | ", gutter, (uint32_t) span->start.row);
    int len = multiline ? -1 :
        different ? (span->end.col + span->end.length - span->start.col) :
            span->start.length;  /* single */
    len = line_render(
        src->content + src->line_offsets[span->start.row - 1],
        color, span->start.col - 1, len);

    /* First span hightlight, space until start of the span column. */
    diag_render_space(followup, true, false);
    fprintf(stderr, "%*s   %*s", gutter, "", span->start.col - 1, "");
    /* Single character spans. */
    if(single && span->start.length == 1) {
        fprintf(stderr, "%s%s%s\n", color, UTF8_UPARROW, COLOR_RESET);
        /* We are done rendering the span. */
        goto end;
    }

    /* Left bound. */
    fprintf(stderr, "%s%s%s", color, UTF8_LL, COLOR_RESET);

    /* Now we have three scenarios:
       1) A single span indicating same token 2) Single line different span,
       spanning to different tokens and 3) Multi-line span. */
    int upto = 0;
    if(single) { upto = span->start.length - 2; goto hline_render; }
    else if(different) {
        upto = span->end.col - span->start.col + span->end.length - 2;
        goto hline_render;
    }

    /* Multi-line span. */
    /* Draw hline until the end of the line followed by a downard turn to
       indicate the span goes to next line. */
    upto = len - span->start.col;
    fprintf(stderr, "%s", color);
    while(upto--) fprintf(stderr, "%s", UTF8_HLINE);
    fprintf(stderr, "%s%s\n", UTF8_UR, COLOR_RESET);

    /* In case of more than two lines, indicate with line in between. */
    if(span->end.row - span->start.row - 1 > 1) {
        uint32_t lines_in_between = span->end.row - span->start.row - 1;
        uint32_t middle_line_no = (lines_in_between / 2) + span->start.row;
        const char *plural = lines_in_between > 1 ? "s" : "";

        diag_render_space(followup, true, false);
        fprintf(stderr, "%*u |         <%d line%s skipped in betweeen>\n",
            gutter, middle_line_no, lines_in_between, plural);
    }

    /* Final line. */
    len = span->end.col + span->end.length - 1;  /* column is 1 char ahead */
    upto = len - 1;
    diag_render_space(followup, true, false);
    fprintf(stderr, "%*u | ", gutter, (uint32_t) span->end.row);
    (void) line_render(
        src->content + src->line_offsets[span->end.row - 1],
        color, 0, len);
    diag_render_space(followup, true, false);
    fprintf(stderr, "%*s   ", gutter, "");  /* span offset with space */

hline_render:
    fprintf(stderr, "%s", color);
    while(upto--) fprintf(stderr, "%s", UTF8_HLINE);
    fprintf(stderr, "%s%s\n", UTF8_LR, COLOR_RESET);

end:
    return;
}

/* Color strings based on diag_kind_t. */
static const char *colors[] = {
    [DIAG_HELP]  = COLOR_HELP,
    [DIAG_NOTE]  = COLOR_NOTE,
    [DIAG_WARN]  = COLOR_WARN,
    [DIAG_ERR]   = COLOR_ERR
};
static const char *kind_msgs[] = {
    [DIAG_HELP]  = "help",
    [DIAG_NOTE]  = "note",
    [DIAG_WARN]  = "warning",
    [DIAG_ERR]   = "error"
};
/* Renders a single diagnostic. */
static void diag_render(
    diag_kind_t kind, diag_code_t code,
    span_t *restrict span,
    const char *summary, const char *expl,
    src_t *restrict src,
    bool followup
) {
    const char *color = colors[(int) kind];
    diag_render_space(followup, false, false);
    /* Use color. */
    fprintf(stderr, "%s", color);

    if(followup) fprintf(stderr, "%s ", UTF8_BULLET);
    else fprintf(stderr, "%s ", UTF8_DIAMOND);

    /* Message kind. */
    fprintf(stderr, "%s", kind_msgs[kind]);
    fprintf(stderr, COLOR_RESET);

    if(!followup && code != DIAG_CODE_NONE) {
        const diag_code_info_t *const info = &code_info[code];
        fprintf(stderr, " [E%04d %s]", info->num, info->name);
    }

    /* Span info and label. */
    if(span) {
        fprintf(stderr, " in %d:%d: %s\n", (int) span->start.row,
            (int) span->start.col, summary);

        /* Render source lines dictated by span. */
        span_render(span, src, color, followup);

        /* span_render() should drop us to newline. Print the label/expl. */
        if(*expl) {
            diag_render_space(followup, false, true);
            fprintf(stderr, COLOR_BOLD "%s%s" COLOR_RESET " %s\n", color,
                UTF8_DCOLON, expl);
        } else putc('\n', stderr);
    }
    else fprintf(stderr, ": %s\n", summary);
    fprintf(stderr, "\n");
}

/* Creates a diag_t structure. */
static status_t diag_create(
    diag_t *restrict diag, arena_t *restrict arena,
    diag_kind_t kind, span_id_t span, diag_code_t code,
    const char *s_fmt, const char *l_fmt,
    va_list va
) {
    status_t res = STATUS_OK;
    memset(diag, 0, sizeof(*diag));

    char summary[DIAG_SUMMARY_MAX_LENGTH], expl[DIAG_LABEL_MAX_LENGTH];
    vsnprintf(summary, DIAG_SUMMARY_MAX_LENGTH, s_fmt, va);
    if(l_fmt != NULL)
        vsnprintf(expl, DIAG_LABEL_MAX_LENGTH, l_fmt, va);
    else expl[0] = '\0';

    size_t summary_length = strlen(summary);
    size_t total_length = 1 + summary_length + 2;
    if(l_fmt != NULL) total_length += strlen(expl);

    char *data = arena_malloc(arena, total_length, 8);
    if(data == NULL) { res = STATUS_NOMEM; goto end; }

    ((unsigned char *) data)[0] = (unsigned char) kind;

    strcpy(data + 1, summary);
    strcpy(data + summary_length + 2, expl);

    diag->data = (void *) data;
    diag->span = span;
    diag->code = code;

end:
    return res;
}


/* Create and add diagnostic to report buffer. Formatting used in both summary
   and label using the same variable argument list. */
status_t diag_add(
    buffer_t *restrict report, arena_t *restrict arena,
    diag_kind_t kind, span_id_t span, diag_code_t code,
    const char *s_fmt, const char *l_fmt,
    va_list va
) {
    status_t res = STATUS_OK;
    if(s_fmt == NULL) { res = STATUS_INVARG; goto end; }

    diag_t diag = { 0 };
    res = diag_create(&diag, arena, kind, span, code, s_fmt, l_fmt, va);
    if(!STATUS_ISOK(res)) goto end;

    res = buffer_add(report, &diag);

end:
    return res;
}

/* Create and add a followup diagnostic to latest diagnostic in report.
   Formatting used in both summary and label and shares the same variable
   argument list. */
status_t diag_followup(
    buffer_t *restrict report, arena_t *restrict arena,
    diag_kind_t kind, span_id_t span,
    const char *s_fmt, const char *l_fmt,
    va_list va
) {
    status_t res = STATUS_OK;
    if(report->count == 0 || s_fmt == NULL) {
        res = STATUS_NOARG;
        goto end;
    }

    diag_t *followup = ARENA_NEW(arena, diag_t);
    if(followup == NULL) { res = STATUS_NOMEM; goto end; }
    res = diag_create(followup, arena, kind, span, DIAG_CODE_NONE, s_fmt, l_fmt,
        va);
    if(!STATUS_ISOK(res)) goto end;

    diag_t *cur = BUFFER_BACK(report, diag_t);
    while(cur->next != NULL) cur = cur->next;
    cur->next = followup;

end:
    return res;
}

/* Renders diagnostics. Returns true in case of errors. */
bool diag_dump(
    buffer_t *restrict report, buffer_t *restrict spans,
    src_t *restrict src
) {
    bool res = false;
    if(report->count == 0) goto end;

    /* Sort diagnostics based on line no. and column no. (for equal line no.) */
    size_t count = 0;
    diag_t *raw_report = (diag_t *) buffer_retrieve(report, &count);
    span_t *raw_spans = (span_t *) buffer_retrieve(spans, NULL);

    /* Prepare indicies. */
    int *indicies = malloc(count * sizeof(int));
    if(indicies == NULL)
        fatal_error("failed to allocate memory for merge sort");

    for(int i = 0; i < (int) count; i++) indicies[i] = i;

    /* Temporary buffer used for merge sort. */
    int *buff = malloc(count * sizeof(int));  /* should suffice */
    if(buff == NULL)
        fatal_error("failed to allocate memory for merge sort");

    /* Now sort. */
    msort(raw_report, raw_spans, indicies, buff, 0, (int) count - 1);
    free(buff);

    int errors, warnings, notes;
    errors = warnings = notes = 0;

    /* Print file location. */
    fprintf(stderr, COLOR_BOLD "%s:\n" COLOR_RESET, src->name);

    for(int i = 0; i < (int) count; i++) {
        const diag_t *cur = BUFFER_GET(report, diag_t, indicies[i]);
        bool followup = false;
        while(cur != NULL) {
            /* First byte is diagnostic kind. */
            const char *data = (const char *) cur->data;
            diag_kind_t kind = (diag_kind_t) data[0];
            data++;

            /* Update stats. */
            switch(kind) {
            case DIAG_NOTE:
                notes++; break;

            case DIAG_WARN:
                warnings++; break;

            case DIAG_ERR:
                errors++; break;

            default: break;
            }

            /* Summary message and label. */
            const char *summary = data;
            const char *label = summary + strlen(summary) + 1;
            span_t *span = cur->span != nospan ?
                BUFFER_GET(spans, span_t, cur->span) :
                NULL;

            diag_render(kind, cur->code, span, summary, label, src, followup);

            cur = cur->next;
            followup = true;
        }
    }

    fprintf(stderr, COLOR_BOLD "Compiler generated ");
    bool had_previous_stat = false;
    if(errors > 0) {
        fprintf(stderr, "%d error%s", errors, errors > 1 ? "s" : "");
        had_previous_stat = true;
    }
    if(warnings > 0) {
        if(had_previous_stat) fprintf(stderr, ", ");
        fprintf(stderr, "%d warning%s", warnings, warnings > 1 ? "s" : "");
        had_previous_stat = true;
    }
    if(notes > 0) {
        if(had_previous_stat) fprintf(stderr, ", ");
        fprintf(stderr, "%d note%s", notes, notes > 1 ? "s" : "");
    }
    fprintf(stderr, COLOR_RESET ".\n\n");

    res = errors > 0;
    if(res) {  /* wisdom time! */
        fprintf(stderr, "%s  " COLOR_BOLD "\"%s\"\n\n" COLOR_RESET, UTF8_EMDASH,
            fetch_wisdom());
    }

    free(indicies);

end:
    return res;
}
