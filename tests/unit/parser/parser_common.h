/* Shared parser test fixture (header-only).
 *
 * Conventions:
 *  - Each test creates a local parser_fixture_t, inits it, parses, asserts,
 *    then releases it. One fixture per test keeps ASAN clean.
 *  - compile_ctx std is forced to STD_C99 for the strict C99 boundary.
 *  - Assertions focus on observable AST/diagnostic results
 */
#ifndef MCC_PARSER_COMMON_H
#define MCC_PARSER_COMMON_H

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <cmocka.h>

#include "parser.h"
#include "std.h"
#include "ast.h"
#include "status.h"
#include "mcc.h"
#include "diag.h"
#include "utils/arena.h"
#include "utils/buffer.h"

typedef struct parser_fixture {
    arena_t arena;
    arena_t misc_arena;
    buffer_t report;  /* diag_t */
    buffer_t decls;   /* decl_t */
    buffer_t spans;   /* span_t */
    compile_ctx_t cctx;
    parser_t parser;
    int inited;
} parser_fixture_t;

/* Init a fixture. Must be paired with parser_fixture_release(). */
static inline void parser_fixture_init(parser_fixture_t *fx) {
    memset(fx, 0, sizeof(*fx));
    assert_int_equal(arena_create(&fx->arena, ARENA_DEFAULT_REGION_SIZE),
        STATUS_OK);
    assert_int_equal(arena_create(&fx->misc_arena, ARENA_DEFAULT_REGION_SIZE),
        STATUS_OK);
    assert_int_equal(BUFFER_CREATE(&fx->report, diag_t), STATUS_OK);
    assert_int_equal(BUFFER_CREATE(&fx->decls, decl_t), STATUS_OK);
    assert_int_equal(BUFFER_CREATE(&fx->spans, span_t), STATUS_OK);
    assert_int_equal(compile_ctx_create(&fx->cctx), STATUS_OK);
    fx->cctx.flags.std = STD_C99;
    assert_int_equal(parser_create(&fx->parser, &fx->cctx, &fx->arena, &fx->misc_arena),
        STATUS_OK);
    fx->inited = 1;
}

/* Release a fixture. Safe to call on a non-inited or already-released one. */
static inline void parser_fixture_release(parser_fixture_t *fx) {
    if (!fx->inited) return;
    buffer_release(&fx->report);
    buffer_release(&fx->decls);
    buffer_release(&fx->spans);
    parser_release(&fx->parser);
    arena_release(&fx->arena);
    arena_release(&fx->misc_arena);
    fx->inited = 0;
}

/* Parse source, resetting buffers first so one fixture can parse twice
 * if needed (AST pointers from the first parse are invalidated). */
static inline status_t parse_source(parser_fixture_t *fx, const char *src) {
    buffer_reset(&fx->report);
    buffer_reset(&fx->decls);
    buffer_reset(&fx->spans);
    return parse_mc_translation_unit(&fx->parser, &fx->report,
        &fx->decls, &fx->spans, src);
}

/* Parse and expect success. Returns status for further asserts. */
static inline status_t parse_source_ok(parser_fixture_t *fx, const char *src) {
    status_t st = parse_source(fx, src);
    assert_int_equal(st, STATUS_OK);
    return st;
}

/* Parse and expect failure. Returns status for further asserts. */
static inline status_t parse_source_error(parser_fixture_t *fx,
    const char *src) {
    status_t st = parse_source(fx, src);
    assert_int_equal(st, STATUS_PARSERR);
    return st;
}

/* Expect no diagnostics */
static inline void assert_no_diagnostics(parser_fixture_t *fx) {
    assert_int_equal(fx->report.count, 0);
}

/* Expect diagnostics */
static inline void assert_has_diagnostics(parser_fixture_t *fx) {
    assert_true(fx->report.count > 0);
}

/* Are there n declarations in this translation unit */
static inline void assert_decl_count(parser_fixture_t *fx, size_t n) {
    assert_int_equal(fx->decls.count, n);
}

/* Get the i'th declaration in this translation unit */
static inline decl_t *decl_at(parser_fixture_t *fx, size_t i) {
    assert_true(i < fx->decls.count);
    return BUFFER_GET(&fx->decls, decl_t, (int)i);
}

/* Get the span table entry at idx. Rejects sentinel (-1) and OOB indices. */
static inline span_t *span_at(parser_fixture_t *fx, int idx) {
    assert_true(idx >= 0);
    assert_true((size_t)idx < fx->spans.count);
    return BUFFER_GET(&fx->spans, span_t, idx);
}

/* ---- declarator helpers (mirror parser's private name extraction) ---- */

/* Declared spelling of a direct-declarator chain; NULL for abstract ones. */
static inline const char *ptest_dd_name(direct_declarator_t *dd) {
    if (dd == NULL) return NULL;
    switch (dd->kind) {
    case DD_KIND_ARRAY:
    case DD_KIND_FUNC:
        return ptest_dd_name(dd->base);
    case DD_KIND_PAREN:
        if (dd->as.paren == NULL) return NULL;
        return ptest_dd_name(dd->as.paren->dd);
    case DD_KIND_IDENT:
        return dd->as.ident;
    default:
        return NULL;
    }
}

/* Declared spelling of a full declarator (unwraps pointer/DD chain). */
static inline const char *ptest_declarator_name(declarator_t *d) {
    if (d == NULL) return NULL;
    return ptest_dd_name(d->dd);
}

/* Outermost direct-declarator kind (e.g. ARRAY for "int x[10]",
 * FUNC for "int f(int a)"). Follows base chain to the outermost node. */
static inline int ptest_dd_outer_kind(declarator_t *d) {
    if (d == NULL || d->dd == NULL) return DD_KIND_EMPTY;
    return (int)d->dd->kind;
}

/* Innermost (base) direct-declarator kind; usually IDENT. */
static inline int ptest_dd_base_kind(declarator_t *d) {
    if (d == NULL || d->dd == NULL) return DD_KIND_EMPTY;
    direct_declarator_t *dd = d->dd;
    while (dd->base != NULL) dd = dd->base;
    return (int)dd->kind;
}

/* Depth of the direct-declarator chain (IDENT alone == 1). */
static inline int ptest_dd_depth(declarator_t *d) {
    int depth = 0;
    direct_declarator_t *dd = d ? d->dd : NULL;
    while (dd) { depth++; dd = dd->base; }
    return depth;
}

/* Pointer depth (number of '*' nodes). */
static inline int ptest_ptr_depth(declarator_t *d) {
    int depth = 0;
    pointer_t *p = d ? d->ptr : NULL;
    while (p) { depth++; p = p->next; }
    return depth;
}

/* ---- expression / statement helpers ---- */

/* Initializer expression of decl[di].init_decls[ii]; asserts kinds. */
static inline expr_t *ptest_init_expr(parser_fixture_t *fx, size_t di,
    size_t ii) {
    decl_t *d = decl_at(fx, di);
    assert_true(ii < d->n);
    init_declarator_t *id = &d->as.init_decls[ii];
    assert_int_equal(id->init.kind, INIT_KIND_EXPR);
    assert_non_null(id->init.as.expr);
    return id->init.as.expr;
}

/* Function body statement of decl[di] (must be DECL_KIND_FUNC). */
static inline stmt_t *ptest_func_body(parser_fixture_t *fx, size_t di) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_non_null(d->as.func.body);
    return d->as.func.body;
}

/* Block items of a compound-statement body; optionally returns the count. */
static inline block_item_t *ptest_block_items(stmt_t *body, size_t *n) {
    assert_int_equal(body->kind, STMT_KIND_BLOCK);
    if (n) *n = body->as.block_stmt.nblocks;
    return body->as.block_stmt.blocks;
}

#endif /* MCC_PARSER_COMMON_H */
