/* Parser regression tests: STRICT C99 assertions (honest failing tests).
 *
 * Known bugs (all verified by probing; locations in src/parser.c):
 *  1-5. parenthesized declarators segfault (parser.c:3413:
 *         `res->as.paren = ...` derefs NULL `res` on the '(' branch).
 *  6-7. if-else segfaults (parser.c:4111:
 *         `s->as.if_stmt.else_then->span` read BEFORE the assignment on
 *         the next line -> NULL deref on every `else`).
 *  8.   `(void)` params rejected (valid C99 = no params).
 *  9.   `struct S;` forward declaration rejected (valid C99).
 *  10.  struct tag reuse rejected (`struct SR01 {...}; struct SR01 y;`).
 *  11.  unnamed bitfield rejected (`struct SR02 { int : 5; };`).
 *  12.  `int ***x;` parses but pointer depth is truncated 3 -> 2.
 *  13.  `int x = {1, 2;` hangs forever (must be PARSERR, no hang).
 *  14.  unnamed parameter `int f(int);` rejected (valid C99: abstract
 *         parameter declarations are allowed in prototypes).
 *  15.  unnamed pointer parameter `int f(int *);` rejected (same).
 *  16.  function typedef with unnamed params `typedef int F(int);`
 *         rejected (same root cause as 14).
 *  17.  trailing comma in parameters `int f(int a,);` accepted with a
 *         mere WARN (constraint violation under strict C99: must error).
 *  18.  empty braces `int x = {};` silently accepted with ZERO
 *         diagnostics (C99 6.7.8 needs >= 1 initializer: must error).
 *  19.  error token at TU scope `@ int x;` returns STATUS_OK despite an
 *         ERR diagnostic (the driver ignores diag_dump's verdict, so the
 *         compile falsely succeeds; contradicts the STATUS_PARSERR
 *         recovery convention and `int x = @;` which errors).
 *  20.  error token in braces `int x = { @ };` returns STATUS_OK despite
 *         an ERR diagnostic (the lexer drops ERROR tokens, so the parser
 *         sees `{}`; coupled with 18).
 *  21.  `int x = { ; };` hangs forever (same non-advancing
 *         initializer-list loop as 13).
 *  22.  `sizeof(int (*)[10])` segfaults (parenthesized ABSTRACT
 *         declarator path; same NULL `res` family as 1-5).
 *  23.  `(int (*)(int))0` segfaults (same family as 22).
 *  24.  field designators dropped: `{ .x = 1 }` parses but the init
 *         item's `designation->designator` is NULL (the designator list
 *         built by parse_designation is never stored).
 *  25.  index designators dropped: `{ [2] = 7 }` parses but the
 *         designator is NULL (same root cause as 24).
 */
#include "parser_common.h"

#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>

/* ---- fork-isolation probe (crash/hang bugs) ----
 *
 * Parses src in a forked child with no cmocka asserts in the child
 * (cmocka uses longjmp and must not run there; its signal handlers are
 * reset to SIG_DFL so a crash really kills the child). Returns 0 and
 * sets *code_out (0 = STATUS_OK, 1 = STATUS_PARSERR) when the child
 * completes in time; 1 when the child dies by signal; 2 on timeout
 * (child is SIGKILLed); -1 on harness failure.
 */
static int child_probe(const char *src, int timeout_sec, int *code_out) {
    fflush(stdout);
    fflush(stderr);

    pid_t pid = fork();
    if (pid < 0) return -1; /* fork failed */
    if (pid == 0) {
        signal(SIGSEGV, SIG_DFL);
        signal(SIGBUS, SIG_DFL);
        signal(SIGILL, SIG_DFL);
        signal(SIGFPE, SIG_DFL);
        signal(SIGABRT, SIG_DFL);
        signal(SIGTRAP, SIG_DFL);

        arena_t arena;
        arena_t misc_arena = {0};
        buffer_t report; /* diag_t */
        buffer_t decls;  /* decl_t */
        buffer_t spans;  /* span_t */
        compile_ctx_t cctx;
        parser_t parser;

        memset(&arena, 0, sizeof arena);
        memset(&report, 0, sizeof report);
        memset(&decls, 0, sizeof decls);
        memset(&spans, 0, sizeof spans);
        memset(&cctx, 0, sizeof cctx);
        memset(&parser, 0, sizeof parser);

        if (arena_create(&arena, ARENA_DEFAULT_REGION_SIZE) != STATUS_OK)
            _exit(2);
        if (arena_create(&misc_arena, ARENA_DEFAULT_REGION_SIZE) != STATUS_OK)
            _exit(2);
        if (BUFFER_CREATE(&report, diag_t) != STATUS_OK) _exit(2);
        if (BUFFER_CREATE(&decls, decl_t) != STATUS_OK) _exit(2);
        if (BUFFER_CREATE(&spans, span_t) != STATUS_OK) _exit(2);
        if (compile_ctx_create(&cctx) != STATUS_OK) _exit(2);
        cctx.flags.std = STD_C99;
        if (parser_create(&parser, &cctx, &arena, &misc_arena) != STATUS_OK) _exit(2);

        status_t st =
            parse_mc_translation_unit(&parser, &report, &decls, &spans, src);
        _exit(st == STATUS_OK ? 0 : (st == STATUS_PARSERR ? 1 : 3));
    }

    int status = 0;
    int waited_ms = 0;
    const int step_ms = 50;
    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) break;
        if (w < 0) return -1;
        if (waited_ms >= timeout_sec * 1000) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            return 2; /* hung */
        }
        {
            struct timespec ts;
            ts.tv_sec = 0;
            ts.tv_nsec = (long)step_ms * 1000000L;
            nanosleep(&ts, NULL);
        }
        waited_ms += step_ms;
    }
    if (WIFSIGNALED(status)) return 1;  /* crashed */
    if (!WIFEXITED(status)) return -1;
    {
        int c = WEXITSTATUS(status);
        if (c != 0 && c != 1) return -1; /* harness/internal error */
        *code_out = c;
    }
    return 0;
}

/* Guard: src must parse to STATUS_OK without crashing or hanging.
 * Fails (red) while any of those bugs is present. */
static void assert_parses_clean(const char *src) {
    int code = -1;
    int r = child_probe(src, 5, &code);
    assert_int_equal(r, 0);    /* 0 = completed; 1 = crashed, 2 = hung */
    assert_int_equal(code, 0); /* STATUS_OK expected for valid C99 */
}

/* 1. parenthesized declarator: int (x); (valid C99). */
/* BUG (parser.c:3413): NULL `res` deref on the '(' branch. */
static void regression_parenthesized_declarator(void **state) {
    (void)state;
    const char *src = "int (x);";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_true(d->n == 1);
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    }
    parser_fixture_release(&fx);
}

/* 2. pointer in parens: int (*x); (valid C99). */
/* BUG (parser.c:3413): same NULL `res` deref as (1). */
static void regression_pointer_paren(void **state) {
    (void)state;
    const char *src = "int (*x);";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_true(d->n == 1);
        assert_int_equal(
            ptest_ptr_depth(d->as.init_decls[0].declarator), 1);
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    }
    parser_fixture_release(&fx);
}

/* 3. pointer-to-array: int (*x)[10]; (valid C99). */
/* BUG (parser.c:3413): paren prefix crashes before the array suffix. */
static void regression_pointer_to_array(void **state) {
    (void)state;
    const char *src = "int (*x)[10];";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        declarator_t *dec = d->as.init_decls[0].declarator;
        assert_int_equal(ptest_ptr_depth(dec), 1);
        assert_string_equal(ptest_declarator_name(dec), "x");
    }
    parser_fixture_release(&fx);
}

/* 4. pointer-to-function: int (*x)(int a); (valid C99; non-void param
 * isolates the paren crash from the (void) rejection bug). */
/* BUG (parser.c:3413): same NULL `res` deref as (1). */
static void regression_pointer_to_function(void **state) {
    (void)state;
    const char *src = "int (*x)(int a);";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        declarator_t *dec = d->as.init_decls[0].declarator;
        assert_int_equal(ptest_ptr_depth(dec), 1);
        assert_string_equal(ptest_declarator_name(dec), "x");
    }
    parser_fixture_release(&fx);
}

/* 5. array-of-func-ptr: int (*x[10])(int a); (valid C99). */
/* BUG (parser.c:3413): same NULL `res` deref as (1). */
static void regression_array_of_func_ptr(void **state) {
    (void)state;
    const char *src = "int (*x[10])(int a);";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_string_equal(
            ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    }
    parser_fixture_release(&fx);
}

/* 6. if-else (valid C99). */
/* BUG (parser.c:4111): `else_then->span` read BEFORE the assignment. */
static void regression_if_else(void **state) {
    (void)state;
    const char *src = "int f(int a){ if (a) return 1; else return 0; }";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_true(n == 2);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
        assert_non_null(items[0].as.stmt.as.if_stmt.else_then);
    }
    parser_fixture_release(&fx);
}

/* 7. if-else with block branches (valid C99). */
/* BUG (parser.c:4111): same NULL `else_then` deref as (6). */
static void regression_if_else_blocks(void **state) {
    (void)state;
    const char *src =
        "int f(int a){ if (a) { return 1; } else { return 0; } }";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    {
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_true(n == 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_IF);
        assert_non_null(items[0].as.stmt.as.if_stmt.else_then);
    }
    parser_fixture_release(&fx);
}

/* 8a. (void) parameter declaration: int f(void); means no params. */
/* BUG: rejected although valid C99 (mirrors `int f()` which parses). */
static void regression_void_param_decl(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(void);");
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_true(d->n == 1);
        assert_int_equal(
            ptest_dd_outer_kind(d->as.init_decls[0].declarator),
            DD_KIND_FUNC);
    }
    parser_fixture_release(&fx);
}

/* 8b. (void) parameter definition. */
/* BUG: same as (8a). */
static void regression_void_param_def(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(void){ return 0; }");
    assert_non_null(ptest_func_body(&fx, 0));
    parser_fixture_release(&fx);
}

/* 9. struct forward declaration (valid C99; fresh tag SFD, only here). */
static void regression_struct_forward_decl(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct SFD;");
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 10. struct tag reuse across declarations (valid C99; tag SRU10). */
static void regression_struct_tag_reuse(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct SRU10 { int a; }; struct SRU10 y;");
    assert_decl_count(&fx, 2);
    parser_fixture_release(&fx);
}

/* 11. unnamed bitfield with width (valid C99; tag SUB11). */
static void regression_unnamed_bitfield(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "struct SUB11 { int : 5; };");
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 12. triple pointer keeps all three levels: int ***x; */
static void regression_triple_pointer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int ***x;");
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_true(d->n == 1);
        assert_non_null(d->as.init_decls[0].declarator);
        assert_int_equal(
            ptest_ptr_depth(d->as.init_decls[0].declarator), 3);
    }
    parser_fixture_release(&fx);
}

/* 13. truncated brace initializer must error, never hang:
 * `int x = {1, 2;` is INVALID C99, so the correct behavior is
 * STATUS_PARSERR returned promptly (no infinite loop). */
static void regression_truncated_brace_no_hang(void **state) {
    (void)state;
    int code = -1;
    int r = child_probe("int x = {1, 2;", 5, &code);
    assert_int_equal(r, 0);    /* 0 = completed; 1 = crashed, 2 = hung */
    assert_int_equal(code, 1); /* STATUS_PARSERR expected, promptly */
}

/* 14. unnamed parameter in a prototype (valid C99). */
static void regression_unnamed_parameter(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int);");
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 15. unnamed pointer parameter in a prototype (valid C99). */
static void regression_unnamed_pointer_parameter(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int *);");
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 16. function typedef with unnamed parameters (valid C99). */
static void regression_typedef_function_unnamed(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int FRU16(int);");
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 17. trailing comma in a parameter list is INVALID C99 and must be
 * STATUS_PARSERR (currently accepted with a WARN diagnostic). */
static void regression_param_trailing_comma(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int f(int a,);");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* 18. empty braces are INVALID C99 and must be STATUS_PARSERR
 * (currently silently accepted with zero diagnostics). */
static void regression_empty_brace_initializer(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = {};");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* 19. an error token at TU scope must be STATUS_PARSERR (currently
 * STATUS_OK even though an ERR diagnostic is emitted; the driver then
 * reports a successful compile for invalid input). */
static void regression_error_token_at_tu(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "@ int x;");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* 20. an error token inside braces must be STATUS_PARSERR (currently
 * STATUS_OK with an ERR diagnostic; the lexer drops the token so the
 * parser sees `{}`, coupling this to bug 18). */
static void regression_error_token_in_braces(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_error(&fx, "int x = { @ };");
    assert_has_diagnostics(&fx);
    parser_fixture_release(&fx);
}

/* 21. a semicolon inside braces must error, never hang (same
 * non-advancing initializer-list loop as bug 13). */
static void regression_brace_semicolon_no_hang(void **state) {
    (void)state;
    int code = -1;
    int r = child_probe("int x = { ; };", 5, &code);
    assert_int_equal(r, 0);    /* 0 = completed; 1 = crashed, 2 = hung */
    assert_int_equal(code, 1); /* STATUS_PARSERR expected, promptly */
}

/* 22. parenthesized abstract declarator in sizeof (valid C99).
 * BUG: segfaults on the abstract path (same NULL `res` family as 1-5). */
static void regression_abstract_paren_sizeof(void **state) {
    (void)state;
    const char *src = "int x = sizeof(int (*)[10]);";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 23. parenthesized abstract declarator in a cast (valid C99).
 * BUG: segfaults (same family as 22). */
static void regression_abstract_paren_cast(void **state) {
    (void)state;
    const char *src = "int x = (int (*)(int))0;";
    assert_parses_clean(src);
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, src);
    assert_decl_count(&fx, 1);
    parser_fixture_release(&fx);
}

/* 24. field designators must survive in the AST: `{ .x = 1, .y = 2 }`
 * keeps DESIG_KIND_FIELD designators naming "x" and "y".
 * BUG: parse succeeds but every designator pointer is NULL. */
static void regression_field_designator_kept(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "struct SRD24 { int x; int y; } s = { .x = 1, .y = 2 };");
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_LIST);
        assert_int_equal(d->as.init_decls[0].init.nitems, 2);
        {
            init_item_t *items = d->as.init_decls[0].init.as.items;
            assert_non_null(items[0].designation);
            assert_non_null(items[0].designation->designator);
            assert_int_equal(
                (int)items[0].designation->designator->kind,
                DESIG_KIND_FIELD);
            assert_string_equal(
                items[0].designation->designator->as.field, "x");
            assert_non_null(items[1].designation);
            assert_non_null(items[1].designation->designator);
            assert_int_equal(
                (int)items[1].designation->designator->kind,
                DESIG_KIND_FIELD);
            assert_string_equal(
                items[1].designation->designator->as.field, "y");
        }
    }
    parser_fixture_release(&fx);
}

/* 25. index designators must survive in the AST: `{ [2] = 7 }` keeps
 * a DESIG_KIND_INDEX designator with index literal 2.
 * BUG: same dropped-designator root cause as 24. */
static void regression_index_designator_kept(void **state) {
    (void)state;
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int a[5] = { [2] = 7 };");
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_LIST);
        assert_int_equal(d->as.init_decls[0].init.nitems, 1);
        {
            init_item_t *item = &d->as.init_decls[0].init.as.items[0];
            assert_non_null(item->designation);
            assert_non_null(item->designation->designator);
            assert_int_equal(
                (int)item->designation->designator->kind,
                DESIG_KIND_INDEX);
            assert_non_null(
                item->designation->designator->as.index);
            assert_int_equal(
                item->designation->designator->as.index->as.literal
                    .as.integer.value,
                2);
        }
    }
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(regression_parenthesized_declarator),
        cmocka_unit_test(regression_pointer_paren),
        cmocka_unit_test(regression_pointer_to_array),
        cmocka_unit_test(regression_pointer_to_function),
        cmocka_unit_test(regression_array_of_func_ptr),
        cmocka_unit_test(regression_if_else),
        cmocka_unit_test(regression_if_else_blocks),
        cmocka_unit_test(regression_void_param_decl),
        cmocka_unit_test(regression_void_param_def),
        cmocka_unit_test(regression_struct_forward_decl),
        cmocka_unit_test(regression_struct_tag_reuse),
        cmocka_unit_test(regression_unnamed_bitfield),
        cmocka_unit_test(regression_triple_pointer),
        cmocka_unit_test(regression_truncated_brace_no_hang),
        cmocka_unit_test(regression_unnamed_parameter),
        cmocka_unit_test(regression_unnamed_pointer_parameter),
        cmocka_unit_test(regression_typedef_function_unnamed),
        cmocka_unit_test(regression_param_trailing_comma),
        cmocka_unit_test(regression_empty_brace_initializer),
        cmocka_unit_test(regression_error_token_at_tu),
        cmocka_unit_test(regression_error_token_in_braces),
        cmocka_unit_test(regression_brace_semicolon_no_hang),
        cmocka_unit_test(regression_abstract_paren_sizeof),
        cmocka_unit_test(regression_abstract_paren_cast),
        cmocka_unit_test(regression_field_designator_kept),
        cmocka_unit_test(regression_index_designator_kept),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
