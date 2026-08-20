#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "diag.h"
#include "quote.h"

#define UTF8_DIAMOND    "\xE2\x97\x88"
#define UTF8_BULLET     "\xE2\x80\xA2"
#define UTF8_HLINE      "\xE2\x94\x80"
#define UTF8_LL         "\xE2\x94\x94"
#define UTF8_LR         "\xE2\x94\x98"
#define UTF8_UR         "\xE2\x94\x90"
#define UTF8_LARROW     "\xE2\x9F\xB8"
#define UTF8_EMDASH     "\xE2\x80\x94"
#define UTF8_UPARROW    "\xE2\x86\x91"


static inline int num_digits(uint32_t n){
    int res = 1;
    if(n >= 1000000000u) res = 10;
    if(n >= 100000000u)  res = 9;
    if(n >= 10000000u)   res = 8;
    if(n >= 1000000u)    res = 7;
    if(n >= 100000u)     res = 6;
    if(n >= 10000u)      res = 5;
    if(n >= 1000u)       res = 4;
    if(n >= 100u)        res = 3;
    if(n >= 10u)         res = 2;

    return res;
}

/* Renders a single line (1 based). Returns the length of the line. */
static int line_render(const char *line) {
    const char *newline = strchr(line, '\n');
    int line_length = newline ? (int) (newline - line) : (int) strlen(line);
    fprintf(stderr, "%.*s", line_length, line);
    /* Indicate EOF. */
    if(newline == NULL) fprintf(stderr, "[EOF]");
    putc('\n', stderr);

    return line_length;
}

/* Returns true if span indicates the same location. */
static bool span_same_loc(span_t *restrict span) {
    return span->start.row == span->end.row &&
        span->start.col == span->end.col;
}

/* Renders the a single span with relevant line in the source. */
static void span_render(span_t *restrict span, src_t *restrict src) {
    /* If there is no span. */
    if(span == NULL) goto end;
    int gutter = num_digits((uint32_t) span->end.row);

    /* First line. */
    fprintf(stderr, "    %*u | ", gutter, (uint32_t) span->start.row);
    int len = line_render(src->name_and_content +
        src->line_offsets[span->start.row - 1]);

    /* First span hightlight, space until start of the span column. */
    fprintf(stderr, "    %*s   %*s", gutter, "", span->start.col - 1, "");

    if(span_same_loc(span) && span->start.length == 1) {
        fprintf(stderr, "%s", UTF8_UPARROW);
        /* We are done rendering the span. */
        goto end;
    }
    fprintf(stderr, "%s", UTF8_LL);

    int upto = 0;
    /* Now we have three scenarios, 1) A single span 2) Single line different
       span and 3) Multi-line different span. */
    if(span_same_loc(span)) {
        upto = span->start.length - 2;
        goto hline_render;
    } else if(
        span->start.row == span->end.row &&
        span->start.col != span->end.col
    ) {
        upto = span->end.col - span->start.col + span->end.length - 2;
        goto hline_render;
    }

    /* Multi-line different span. */
    /* Draw hline until the end of the line, including a downard turn to
       indicate the span goes to next line. */
    upto = len - span->start.col - 1;
    while(upto--) fprintf(stderr, "%s", UTF8_HLINE);
    fprintf(stderr, "%s\n", UTF8_UR);

    /* In case of more than two lines, print ellipsis to indicate that. */
    if(span->end.row - span->start.row > 1) {
        uint32_t middle_line_no = (span->end.row - span->start.row) / 2;
        middle_line_no += span->start.row;
        fprintf(stderr, "    %*u |             ...\n", gutter, middle_line_no);
    }

    /* Final line. */
    fprintf(stderr, "    %*u | ", gutter, (uint32_t) span->end.row);
    (void) line_render(src->name_and_content +
        src->line_offsets[span->end.row - 1]);
    fprintf(stderr, "    %*s   ", gutter, "");  /* span offset with space */

    upto = span->end.col;

hline_render:
    while(upto--) fprintf(stderr, "%s", UTF8_HLINE);
    fprintf(stderr, "%s", UTF8_LR);

end:
    return;
}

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
    diag_kind_t kind,
    span_t *restrict span,
    const char *summary, const char *label,
    src_t *restrict src,
    bool followup
) {
    /* Use two more spaces for followup diagnostics. */
    if(followup) fprintf(stderr, "  ");
    fprintf(stderr, "  ");
    /* Use color. */
    fprintf(stderr, "%s", colors[kind]);

    if(followup) fprintf(stderr, "%s ", UTF8_BULLET);
    else fprintf(stderr, "%s ", UTF8_DIAMOND);

    /* Message kind. */
    fprintf(stderr, "%s", kind_msgs[kind]);
    fprintf(stderr, COLOR_RESET);

    /* Span info and label. */
    if(span) {
        fprintf(stderr, " in %d:%d: %s\n", (int) span->start.row,
            (int) span->start.col, summary);

        /* Render source lines dictated by span. */
        span_render(span, src);

        /* span_render() should not drop us to newline. Print the label and go
        to new line. */
        if(*label) fprintf(stderr, "  %s  %s\n", UTF8_LARROW, label);
        else putc('\n', stderr);
    }
    else fprintf(stderr, ": %s\n", summary);
    fprintf(stderr, "\n");
}

/* Creates a diag_t structure. */
static status_t diag_create(
    diag_t *restrict diag, arena_t *restrict arena,
    diag_kind_t kind,
    span_t *restrict span,
    const char *s_fmt, const char *l_fmt,
    va_list va
) {
    status_t res = STATUS_OK;
    memset(diag, 0, sizeof(*diag));

    char summary[DIAG_SUMMARY_MAX_LENGTH], label[DIAG_LABEL_MAX_LENGTH];
    vsnprintf(summary, DIAG_SUMMARY_MAX_LENGTH, s_fmt, va);
    if(l_fmt != NULL)
        vsnprintf(label, DIAG_LABEL_MAX_LENGTH, l_fmt, va);
    else label[0] = '\0';

    size_t summary_length = strlen(summary);
    size_t total_length = 1 + summary_length + 2;
    if(l_fmt != NULL) total_length += strlen(label);

    char *data = arena_malloc(arena, total_length, 8);
    if(data == NULL) { res = STATUS_NOMEM; goto end; }

    ((unsigned char *) data)[0] = (unsigned char) kind;

    strcpy(data + 1, summary);
    strcpy(data + summary_length + 2, label);

    diag->data = (void *) data;
    diag->span = span;

end:
    return res;
}


/* Create and add diagnostic to report buffer. Formatting used in both summary
   and label using the same variable argument list. */
status_t diag_add(
    buffer_t *restrict report, arena_t *restrict arena,
    diag_kind_t kind,
    span_t *restrict span,
    const char *s_fmt, const char *l_fmt,
    va_list va
) {
    status_t res = STATUS_OK;
    if(s_fmt == NULL) { res = STATUS_INVARG; goto end; }

    diag_t diag;
    res = diag_create(&diag, arena, kind, span, s_fmt, l_fmt, va);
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
    diag_kind_t kind,
    span_t *restrict span,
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
    res = diag_create(followup, arena, kind, span, s_fmt, l_fmt, va);
    if(!STATUS_ISOK(res)) goto end;

    diag_t *cur = BUFFER_BACK(report, diag_t);
    while(cur->next != NULL) cur = cur->next;
    cur->next = followup;

end:
    return res;
}

/* Renders diagnostics. Returns true in case of errors. */
bool diag_dump(buffer_t *restrict report, src_t *restrict src) {
    bool res = false;
    if(report->count == 0) goto end;

    int errors, warnings, notes;
    errors = warnings = notes = 0;

    /* Print file location. */
    fprintf(stderr, COLOR_BOLD "%s:\n" COLOR_RESET, src->name_and_content);

    BUFFER_FOREACH(report, diag_t, d) {
        diag_t *cur = d;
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

            diag_render(kind, cur->span, summary, label, src, followup);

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
    fprintf(stderr, COLOR_RESET ".\n");

    res = errors > 0;
    if(res) {  /* wisdom time! */
        fprintf(stderr, "\n%s  " COLOR_BOLD "\"%s\"\n" COLOR_RESET, UTF8_EMDASH,
            fetch_wisdom());
    }

end:
    return res;
}
