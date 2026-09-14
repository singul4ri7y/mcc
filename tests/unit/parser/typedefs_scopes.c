/* Typedef and scope-visibility parser tests (strict C99, single TU per test).
 *
 * Covers typedef definitions and typedef-name uses at file scope and inside
 * function bodies: plain, pointer, array, anonymous-struct and enum forms,
 * function-local typedefs, use in nested blocks, sibling blocks with
 * distinct names, mixed decl/code ordering, chained typedefs, and
 * typedef-name uses carrying their own pointer/array declarators.
 *
 * Parser facts asserted here: typedefs arrive as DECL_KIND_TYPE with
 * STORAGE_CLASS_TYPEDEF set; typedef-name uses arrive as DECL_KIND_OBJ with
 * storage NONE, types TYPE_NONE and tdef_name set. Typedef visibility
 * follows the scope stack, so an outer typedef is usable in a nested block.
 *
 * Intentionally avoided: parenthesized declarators, (void) parameter lists
 * in parsed sources, if-with-fallthrough forms. Each TU uses fresh typedef
 * names. Shadowing a typedef name in a nested scope is not asserted as a
 * positive case: the parser reports a diagnostic there and degrades the
 * inner typedef decl, so sibling scopes use distinct names instead.
 */
#include "parser_common.h"

/* Basic typedef plus use: two decls, storage bit plus tdef_name asserts. */
static void typedef_basic_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T01; T01 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_null((void *)first->declspec.tdef_name);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T01");
    assert_int_equal(first->as.init_decls[0].init.kind, INIT_KIND_NONE);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T01");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    assert_int_equal(second->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

/* Typedef whose declarator is a pointer. */
static void typedef_pointer(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int *IP01; IP01 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_null((void *)first->declspec.tdef_name);
    dec = first->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "IP01");
    assert_int_equal(ptest_ptr_depth(dec), 1);
    assert_int_equal(first->as.init_decls[0].init.kind, INIT_KIND_NONE);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "IP01");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    assert_int_equal(
        ptest_ptr_depth(second->as.init_decls[0].declarator), 0);
    parser_fixture_release(&fx);
}

/* Typedef whose declarator is an array; use is a plain object. */
static void typedef_array(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int A01[10]; A01 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_null((void *)first->declspec.tdef_name);
    dec = first->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "A01");
    assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_ARRAY);
    assert_non_null(dec->dd->as.array.size);
    assert_int_equal(dec->dd->as.array.size->kind, EXPR_KIND_LITERAL);
    assert_int_equal(
        (int)dec->dd->as.array.size->as.literal.as.integer.value, 10);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "A01");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    assert_int_equal(
        ptest_dd_outer_kind(second->as.init_decls[0].declarator),
        DD_KIND_IDENT);
    parser_fixture_release(&fx);
}

/* Typedef of an anonymous struct plus use via the typedef name. */
static void typedef_struct_anon_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    struct_union_field_t *fields;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef struct { int a; } S01; S01 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.tag_spec.kind, TAG_KIND_STRUCT);
    assert_true(first->declspec.tag_spec.complete);
    assert_int_equal(first->declspec.tag_spec.nitems, 1);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "S01");

    fields = (struct_union_field_t *)first->declspec.tag_spec.items;
    assert_non_null((void *)fields);
    assert_string_equal(ptest_declarator_name(fields[0].declarator), "a");
    assert_int_equal(fields[0].spec.types, TYPE_INT);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "S01");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* Typedef of a named enum plus use via the typedef name. */
static void typedef_enum_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    enum_item_t *items;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef enum E11 { EA11, EB11 } T02; T02 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.tag_spec.kind, TAG_KIND_ENUM);
    assert_true(first->declspec.tag_spec.has_name);
    assert_string_equal(first->declspec.tag_spec.name, "E11");
    assert_int_equal(first->declspec.tag_spec.nitems, 2);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T02");

    items = (enum_item_t *)first->declspec.tag_spec.items;
    assert_non_null((void *)items);
    assert_string_equal(items[0].name, "EA11");
    assert_null(items[0].value);
    assert_string_equal(items[1].name, "EB11");
    assert_null(items[1].value);

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T02");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    assert_int_equal(second->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

/* Typedef declared inside a function body and used in the same block. */
static void typedef_inside_function(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ typedef int T03; T03 y; return y; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d->as.func.declarator), "f");

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal((int)nblocks, 3);

    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(items[0].as.decl.kind, DECL_KIND_TYPE);
    assert_int_equal(items[0].as.decl.declspec.storage,
        STORAGE_CLASS_TYPEDEF);
    assert_int_equal(items[0].as.decl.declspec.types, TYPE_INT);
    assert_null((void *)items[0].as.decl.declspec.tdef_name);
    assert_string_equal(
        ptest_declarator_name(items[0].as.decl.as.init_decls[0].declarator),
        "T03");

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(items[1].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(items[1].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(items[1].as.decl.declspec.types, TYPE_NONE);
    assert_non_null((void *)items[1].as.decl.declspec.tdef_name);
    assert_string_equal(items[1].as.decl.declspec.tdef_name, "T03");
    assert_string_equal(
        ptest_declarator_name(items[1].as.decl.as.init_decls[0].declarator),
        "y");

    assert_int_equal(items[2].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[2].as.stmt.kind, STMT_KIND_RETURN);
    assert_non_null(items[2].as.stmt.as.return_stmt.expr);
    parser_fixture_release(&fx);
}

/* File-scope typedef is visible inside a nested block. */
static void typedef_visible_in_nested_scope(void **state) {
    parser_fixture_t fx;
    decl_t *tdef;
    decl_t *func;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    stmt_t *inner;
    size_t ninner = 0;
    block_item_t *in;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "typedef int T04; int f(int a){ { T04 x; } return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    tdef = decl_at(&fx, 0);
    assert_int_equal(tdef->kind, DECL_KIND_TYPE);
    assert_int_equal(tdef->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(tdef->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(tdef->as.init_decls[0].declarator), "T04");

    func = decl_at(&fx, 1);
    assert_int_equal(func->kind, DECL_KIND_FUNC);
    assert_string_equal(
        ptest_declarator_name(func->as.func.declarator), "f");

    body = ptest_func_body(&fx, 1);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal((int)nblocks, 2);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_BLOCK);

    inner = &items[0].as.stmt;
    in = ptest_block_items(inner, &ninner);
    assert_int_equal((int)ninner, 1);
    assert_int_equal(in[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(in[0].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(in[0].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(in[0].as.decl.declspec.types, TYPE_NONE);
    assert_non_null((void *)in[0].as.decl.declspec.tdef_name);
    assert_string_equal(in[0].as.decl.declspec.tdef_name, "T04");
    assert_string_equal(
        ptest_declarator_name(in[0].as.decl.as.init_decls[0].declarator),
        "x");

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_RETURN);
    assert_non_null(items[1].as.stmt.as.return_stmt.expr);
    parser_fixture_release(&fx);
}

/* Sibling nested blocks each declare and use their own typedef name. */
static void typedef_sequential_scopes(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;
    stmt_t *first;
    stmt_t *second;
    size_t nfirst = 0;
    size_t nsecond = 0;
    block_item_t *fi;
    block_item_t *si;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ { typedef int T05; T05 y; } { typedef float U05; U05 z; } return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal((int)nblocks, 3);

    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[0].as.stmt.kind, STMT_KIND_BLOCK);
    first = &items[0].as.stmt;
    fi = ptest_block_items(first, &nfirst);
    assert_int_equal((int)nfirst, 2);
    assert_int_equal(fi[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(fi[0].as.decl.kind, DECL_KIND_TYPE);
    assert_int_equal(fi[0].as.decl.declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(fi[0].as.decl.declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(fi[0].as.decl.as.init_decls[0].declarator),
        "T05");
    assert_int_equal(fi[1].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(fi[1].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(fi[1].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(fi[1].as.decl.declspec.types, TYPE_NONE);
    assert_non_null((void *)fi[1].as.decl.declspec.tdef_name);
    assert_string_equal(fi[1].as.decl.declspec.tdef_name, "T05");
    assert_string_equal(
        ptest_declarator_name(fi[1].as.decl.as.init_decls[0].declarator),
        "y");

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[1].as.stmt.kind, STMT_KIND_BLOCK);
    second = &items[1].as.stmt;
    si = ptest_block_items(second, &nsecond);
    assert_int_equal((int)nsecond, 2);
    assert_int_equal(si[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(si[0].as.decl.kind, DECL_KIND_TYPE);
    assert_int_equal(si[0].as.decl.declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(si[0].as.decl.declspec.types, TYPE_FLOAT);
    assert_string_equal(
        ptest_declarator_name(si[0].as.decl.as.init_decls[0].declarator),
        "U05");
    assert_int_equal(si[1].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(si[1].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(si[1].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(si[1].as.decl.declspec.types, TYPE_NONE);
    assert_non_null((void *)si[1].as.decl.declspec.tdef_name);
    assert_string_equal(si[1].as.decl.declspec.tdef_name, "U05");
    assert_string_equal(
        ptest_declarator_name(si[1].as.decl.as.init_decls[0].declarator),
        "z");

    assert_int_equal(items[2].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[2].as.stmt.kind, STMT_KIND_RETURN);
    assert_non_null(items[2].as.stmt.as.return_stmt.expr);
    parser_fixture_release(&fx);
}

/* Typedef declared between code lines inside one function block. */
static void typedef_mixed_decl_code(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "int f(int a){ int x = a; typedef int T06; T06 y = x; return y; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d->as.func.declarator), "f");

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal((int)nblocks, 4);

    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(items[0].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(items[0].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(items[0].as.decl.declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(items[0].as.decl.as.init_decls[0].declarator),
        "x");
    assert_int_equal(items[0].as.decl.as.init_decls[0].init.kind,
        INIT_KIND_EXPR);
    assert_non_null(items[0].as.decl.as.init_decls[0].init.as.expr);

    assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(items[1].as.decl.kind, DECL_KIND_TYPE);
    assert_int_equal(items[1].as.decl.declspec.storage,
        STORAGE_CLASS_TYPEDEF);
    assert_int_equal(items[1].as.decl.declspec.types, TYPE_INT);
    assert_null((void *)items[1].as.decl.declspec.tdef_name);
    assert_string_equal(
        ptest_declarator_name(items[1].as.decl.as.init_decls[0].declarator),
        "T06");
    assert_int_equal(items[1].as.decl.as.init_decls[0].init.kind,
        INIT_KIND_NONE);

    assert_int_equal(items[2].kind, BLOCK_ITEM_KIND_DECL);
    assert_int_equal(items[2].as.decl.kind, DECL_KIND_OBJ);
    assert_int_equal(items[2].as.decl.declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(items[2].as.decl.declspec.types, TYPE_NONE);
    assert_non_null((void *)items[2].as.decl.declspec.tdef_name);
    assert_string_equal(items[2].as.decl.declspec.tdef_name, "T06");
    assert_string_equal(
        ptest_declarator_name(items[2].as.decl.as.init_decls[0].declarator),
        "y");
    assert_int_equal(items[2].as.decl.as.init_decls[0].init.kind,
        INIT_KIND_EXPR);
    assert_non_null(items[2].as.decl.as.init_decls[0].init.as.expr);

    assert_int_equal(items[3].kind, BLOCK_ITEM_KIND_STMT);
    assert_int_equal(items[3].as.stmt.kind, STMT_KIND_RETURN);
    assert_non_null(items[3].as.stmt.as.return_stmt.expr);
    parser_fixture_release(&fx);
}

/* Two typedefs plus one use each in a single TU. */
static void typedef_multiple_in_one_tu(void **state) {
    parser_fixture_t fx;
    decl_t *d0;
    decl_t *d1;
    decl_t *d2;
    decl_t *d3;

    parser_fixture_init(&fx);
    parse_source_ok(&fx,
        "typedef int T07; typedef float T08; T07 x; T08 y;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 4);

    d0 = decl_at(&fx, 0);
    assert_int_equal(d0->kind, DECL_KIND_TYPE);
    assert_int_equal(d0->n, 1);
    assert_int_equal(d0->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d0->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d0->as.init_decls[0].declarator), "T07");

    d1 = decl_at(&fx, 1);
    assert_int_equal(d1->kind, DECL_KIND_TYPE);
    assert_int_equal(d1->n, 1);
    assert_int_equal(d1->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d1->declspec.types, TYPE_FLOAT);
    assert_string_equal(
        ptest_declarator_name(d1->as.init_decls[0].declarator), "T08");

    d2 = decl_at(&fx, 2);
    assert_int_equal(d2->kind, DECL_KIND_OBJ);
    assert_int_equal(d2->n, 1);
    assert_int_equal(d2->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d2->declspec.types, TYPE_NONE);
    assert_non_null((void *)d2->declspec.tdef_name);
    assert_string_equal(d2->declspec.tdef_name, "T07");
    assert_string_equal(
        ptest_declarator_name(d2->as.init_decls[0].declarator), "x");

    d3 = decl_at(&fx, 3);
    assert_int_equal(d3->kind, DECL_KIND_OBJ);
    assert_int_equal(d3->n, 1);
    assert_int_equal(d3->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d3->declspec.types, TYPE_NONE);
    assert_non_null((void *)d3->declspec.tdef_name);
    assert_string_equal(d3->declspec.tdef_name, "T08");
    assert_string_equal(
        ptest_declarator_name(d3->as.init_decls[0].declarator), "y");
    parser_fixture_release(&fx);
}

/* A typedef defined from an earlier typedef name, then used. */
static void typedef_chained(void **state) {
    parser_fixture_t fx;
    decl_t *d0;
    decl_t *d1;
    decl_t *d2;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T09; typedef T09 T10; T10 x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 3);

    d0 = decl_at(&fx, 0);
    assert_int_equal(d0->kind, DECL_KIND_TYPE);
    assert_int_equal(d0->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d0->declspec.types, TYPE_INT);
    assert_null((void *)d0->declspec.tdef_name);
    assert_string_equal(
        ptest_declarator_name(d0->as.init_decls[0].declarator), "T09");

    d1 = decl_at(&fx, 1);
    assert_int_equal(d1->kind, DECL_KIND_TYPE);
    assert_int_equal(d1->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d1->declspec.types, TYPE_NONE);
    assert_non_null((void *)d1->declspec.tdef_name);
    assert_string_equal(d1->declspec.tdef_name, "T09");
    assert_string_equal(
        ptest_declarator_name(d1->as.init_decls[0].declarator), "T10");

    d2 = decl_at(&fx, 2);
    assert_int_equal(d2->kind, DECL_KIND_OBJ);
    assert_int_equal(d2->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d2->declspec.types, TYPE_NONE);
    assert_non_null((void *)d2->declspec.tdef_name);
    assert_string_equal(d2->declspec.tdef_name, "T10");
    assert_string_equal(
        ptest_declarator_name(d2->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* Typedef-name use carrying its own pointer declarator. */
static void typedef_pointer_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T11; T11 *p;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T11");

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T11");
    dec = second->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "p");
    assert_int_equal(ptest_ptr_depth(dec), 1);
    assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_IDENT);
    parser_fixture_release(&fx);
}

/* Typedef-name use carrying its own array declarator. */
static void typedef_array_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T12; T12 a[10];");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T12");

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T12");
    dec = second->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "a");
    assert_int_equal(ptest_ptr_depth(dec), 0);
    assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_ARRAY);
    assert_non_null(dec->dd->as.array.size);
    assert_int_equal(dec->dd->as.array.size->kind, EXPR_KIND_LITERAL);
    assert_int_equal(
        (int)dec->dd->as.array.size->as.literal.as.integer.value, 10);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(typedef_basic_use),
        cmocka_unit_test(typedef_pointer),
        cmocka_unit_test(typedef_array),
        cmocka_unit_test(typedef_struct_anon_use),
        cmocka_unit_test(typedef_enum_use),
        cmocka_unit_test(typedef_inside_function),
        cmocka_unit_test(typedef_visible_in_nested_scope),
        cmocka_unit_test(typedef_sequential_scopes),
        cmocka_unit_test(typedef_mixed_decl_code),
        cmocka_unit_test(typedef_multiple_in_one_tu),
        cmocka_unit_test(typedef_chained),
        cmocka_unit_test(typedef_pointer_use),
        cmocka_unit_test(typedef_array_use),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
