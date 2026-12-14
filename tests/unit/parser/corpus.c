/* MCC parser corpus runner (strict C99).
 *
 * Walks tests/parser_corpus/{valid,invalid} at runtime, feeds every
 * *.c file through parse_mc_translation_unit() with a STD_C99
 * fixture, and checks the acceptance contract:
 *   valid/*.c   -> STATUS_OK
 *   invalid/*.c -> STATUS_PARSERR
 *
 * Two cmocka tests (valid_corpus, invalid_corpus) loop over the
 * files internally: per-file mismatches are printed with the file
 * name and collected, then asserted as a total so one bad file
 * does not hide the rest. A missing corpus dir fails loudly.
 *
 * Corpus root discovery: $MCC_CORPUS_DIR first, then candidate
 * relative paths (ctest runs from build/, so ../..-style entries
 * matter), then the source-absolute fallback.
 */
#include "parser_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#ifndef CORPUS_PATH_MAX
#define CORPUS_PATH_MAX 4096
#endif

/* Cap per-file size: corpus files are small by construction; this
 * keeps a rogue file from stalling the runner. */
#define CORPUS_MAX_FILE_BYTES (1u << 20)

static const char *corpus_candidates[] = {
    "tests/parser_corpus",
    "../tests/parser_corpus",
    "../../tests/parser_corpus",
    ".",
    "..",
    "../..",
    "../../..",
};

typedef struct path_list {
    char **items;
    size_t n;
    size_t cap;
} path_list_t;

static void path_list_push(path_list_t *list, const char *path) {
    char *dup;
    char **next;
    size_t ncap;
    if (list->n == list->cap) {
        ncap = list->cap == 0 ? 32 : list->cap * 2;
        next = realloc(list->items, ncap * sizeof(*next));
        assert_non_null(next);
        list->items = next;
        list->cap = ncap;
    }
    dup = malloc(strlen(path) + 1u);
    assert_non_null(dup);
    strcpy(dup, path);
    list->items[list->n++] = dup;
}

static void path_list_free(path_list_t *list) {
    size_t i;
    for (i = 0; i < list->n; i++) free(list->items[i]);
    free(list->items);
    list->items = NULL;
    list->n = 0;
    list->cap = 0;
}

static int path_cmp(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int has_c_suffix(const char *name) {
    size_t n = strlen(name);
    return n > 2 && name[n - 2] == '.' && name[n - 1] == 'c';
}

/* Resolve the corpus root: the first candidate whose valid/ subdir
 * opens. Returns 1 and fills out (always NUL-terminated). */
static int corpus_find_root(char *out, size_t out_size) {
    const char *env = getenv("MCC_CORPUS_DIR");
    size_t i;
    if (env != NULL && env[0] != '\0') {
        char probe[CORPUS_PATH_MAX];
        DIR *d;
        snprintf(probe, sizeof(probe), "%s/valid", env);
        d = opendir(probe);
        if (d != NULL) {
            closedir(d);
            snprintf(out, out_size, "%s", env);
            return 1;
        }
    }
    for (i = 0;
        i < sizeof(corpus_candidates) / sizeof(corpus_candidates[0]);
        i++) {
        char probe[CORPUS_PATH_MAX];
        DIR *d;
        snprintf(probe, sizeof(probe), "%s/valid",
            corpus_candidates[i]);
        d = opendir(probe);
        if (d != NULL) {
            closedir(d);
            snprintf(out, out_size, "%s", corpus_candidates[i]);
            return 1;
        }
    }
    return 0;
}

static void corpus_walk(const char *dir, path_list_t *list) {
    DIR *d = opendir(dir);
    struct dirent *ent;
    if (d == NULL) return;
    while ((ent = readdir(d)) != NULL) {
        char full[CORPUS_PATH_MAX];
        struct stat st;
        if (strcmp(ent->d_name, ".") == 0 ||
            strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            corpus_walk(full, list);
        } else if (S_ISREG(st.st_mode) && has_c_suffix(ent->d_name)) {
            path_list_push(list, full);
        }
    }
    closedir(d);
}

static char *corpus_read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    long size;
    char *buf;
    size_t got;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    size = ftell(f);
    if (size < 0 || (unsigned long)size > CORPUS_MAX_FILE_BYTES) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = malloc((size_t)size + 1u);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        free(buf);
        return NULL;
    }
    buf[got] = '\0';
    if (out_len != NULL) *out_len = got;
    return buf;
}

/* Parse every *.c file under <root>/<subdir>, expecting expect_ok
 * (1 -> STATUS_OK, 0 -> STATUS_PARSERR). Returns failure count. */
static int corpus_run(const char *root, const char *subdir, int expect_ok) {
    char top[CORPUS_PATH_MAX];
    path_list_t list;
    parser_fixture_t fx;
    size_t i;
    int failures = 0;
    memset(&list, 0, sizeof(list));
    snprintf(top, sizeof(top), "%s/%s", root, subdir);
    corpus_walk(top, &list);
    if (list.n > 1) qsort(list.items, list.n, sizeof(list.items[0]),
        path_cmp);
    printf("corpus %s: %u file(s) under %s\n", subdir,
        (unsigned)list.n, top);
    if (list.n == 0) {
        printf("CORPUS FAIL: no *.c files found under %s\n", top);
        path_list_free(&list);
        return 1;
    }
    parser_fixture_init(&fx);
    for (i = 0; i < list.n; i++) {
        size_t len = 0;
        char *src = corpus_read_file(list.items[i], &len);
        status_t st;
        status_t want = expect_ok ? STATUS_OK : STATUS_PARSERR;
        if (src == NULL) {
            printf("CORPUS FAIL: %s: cannot read file\n", list.items[i]);
            failures++;
            continue;
        }
        st = parse_source(&fx, src);
        if (st != want) {
            printf("CORPUS FAIL: %s: got status %d, want %d (%s)\n",
                list.items[i], (int)st, (int)want,
                expect_ok ? "valid must parse" : "invalid must error");
            failures++;
        }
        free(src);
    }
    parser_fixture_release(&fx);
    path_list_free(&list);
    printf("corpus %s: %d failure(s)\n", subdir, failures);
    return failures;
}

static void valid_corpus(void **state) {
    char root[CORPUS_PATH_MAX];
    int failures;
    (void)state;
    if (!corpus_find_root(root, sizeof(root))) {
        printf("CORPUS FAIL: cannot locate tests/parser_corpus "
            "(tried $MCC_CORPUS_DIR and %u candidate paths)\n",
            (unsigned)(sizeof(corpus_candidates) /
                sizeof(corpus_candidates[0])));
        assert_true(0);
        return;
    }
    printf("corpus root: %s\n", root);
    failures = corpus_run(root, "valid", 1);
    assert_int_equal(failures, 0);
}

static void invalid_corpus(void **state) {
    char root[CORPUS_PATH_MAX];
    int failures;
    (void)state;
    if (!corpus_find_root(root, sizeof(root))) {
        printf("CORPUS FAIL: cannot locate tests/parser_corpus "
            "(tried $MCC_CORPUS_DIR and %u candidate paths)\n",
            (unsigned)(sizeof(corpus_candidates) /
                sizeof(corpus_candidates[0])));
        assert_true(0);
        return;
    }
    printf("corpus root: %s\n", root);
    failures = corpus_run(root, "invalid", 0);
    assert_int_equal(failures, 0);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(valid_corpus),
        cmocka_unit_test(invalid_corpus),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
