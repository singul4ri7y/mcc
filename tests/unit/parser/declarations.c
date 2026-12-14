/* Declaration-specifier parser tests (strict C99, single TU per test).
 *
 * Covers storage classes, type qualifiers, builtin type specifiers and
 * their combinations, multiple/initialized declarators, typedef-name use,
 * inline function specifiers and qualifier placement on pointers.
 *
 * Avoids known-unrelated parser limitations on purpose: no parenthesized
 * declarators, no else, no (void) parameter lists, no reused struct tags.
 */
#include "parser_common.h"

/* ---- storage classes ---- */

static void test_storage_typedef(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    init_declarator_t *id;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_TYPE);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_null((void *)d->declspec.tdef_name);

    id = &d->as.init_decls[0];
    assert_string_equal(ptest_declarator_name(id->declarator), "T");
    assert_int_equal(id->init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_storage_extern(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "extern int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_EXTERN);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_storage_static(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "static int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_STATIC);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_storage_auto(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    decl_t *inner;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ auto int x; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(
        ptest_declarator_name(d->as.func.declarator), "f");

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 1);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);

    inner = &items[0].as.decl;
    assert_int_equal(inner->kind, DECL_KIND_OBJ);
    assert_int_equal(inner->n, 1);
    assert_int_equal(inner->declspec.storage, STORAGE_CLASS_AUTO);
    assert_int_equal(inner->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(inner->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(inner->as.init_decls[0].declarator), "x");
    assert_int_equal(inner->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_storage_register(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    decl_t *inner;
    stmt_t *body;
    block_item_t *items;
    size_t nblocks = 0;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){ register int x; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(
        ptest_declarator_name(d->as.func.declarator), "f");

    body = ptest_func_body(&fx, 0);
    items = ptest_block_items(body, &nblocks);
    assert_int_equal(nblocks, 1);
    assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);

    inner = &items[0].as.decl;
    assert_int_equal(inner->kind, DECL_KIND_OBJ);
    assert_int_equal(inner->n, 1);
    assert_int_equal(inner->declspec.storage, STORAGE_CLASS_REGISTER);
    assert_int_equal(inner->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(inner->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(inner->as.init_decls[0].declarator), "x");
    assert_int_equal(inner->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

/* ---- type qualifiers ---- */

static void test_qualifier_const(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "const int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_CONST);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_qualifier_volatile(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "volatile int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_VOLATILE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_qualifier_restrict_pointer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int * restrict p;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);

    dec = d->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "p");
    assert_int_equal(ptest_ptr_depth(dec), 1);
    assert_non_null(dec->ptr);
    assert_int_equal(dec->ptr->quals, TYPE_QUAL_RESTRICT);
    parser_fixture_release(&fx);
}

static void test_qualifier_const_volatile(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "const volatile int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals,
        TYPE_QUAL_CONST | TYPE_QUAL_VOLATILE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_qualifier_const_restrict_volatile(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "const restrict volatile int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals,
        TYPE_QUAL_CONST | TYPE_QUAL_RESTRICT | TYPE_QUAL_VOLATILE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* ---- builtin types ---- */

static void test_type_void(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_VOID);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_char(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "char x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_CHAR);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_short(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "short x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_SHORT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_int(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_type_long(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "long x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_LONG);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_long_long(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "long long x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_LONGLONG);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_float(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "float x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_FLOAT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_double(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "double x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_DOUBLE);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_signed(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "signed x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_SIGNED);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_unsigned(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "unsigned x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_UNSIGNED);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_bool(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "_Bool x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_BOOL);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_complex(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "_Complex x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_COMPLEX);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_imaginary(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "_Imaginary x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_IMAGINARY);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* ---- specifier combinations ---- */

static void test_type_unsigned_long_long(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "unsigned long long x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_UNSIGNED | TYPE_LONGLONG);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_long_double(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "long double x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_LONG | TYPE_DOUBLE);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_unsigned_int(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "unsigned int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_UNSIGNED | TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_long_long_int(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "long long int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_LONGLONG | TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_type_signed_char(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "signed char x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_SIGNED | TYPE_CHAR);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

static void test_spec_static_const(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "static const int x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_STATIC);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_CONST);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* ---- multiple / initialized declarators, typedef use ---- */

static void test_multiple_declarators(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x, y, z;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 3);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[1].declarator), "y");
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[2].declarator), "z");
    assert_int_equal(d->as.init_decls[0].init.kind, INIT_KIND_NONE);
    assert_int_equal(d->as.init_decls[1].init.kind, INIT_KIND_NONE);
    assert_int_equal(d->as.init_decls[2].init.kind, INIT_KIND_NONE);
    parser_fixture_release(&fx);
}

static void test_initialized_literal(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    expr_t *init;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = 1;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");

    init = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(init->kind, EXPR_KIND_LITERAL);
    parser_fixture_release(&fx);
}

static void test_initialized_expr(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    expr_t *init;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int x = a+b;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "x");

    init = ptest_init_expr(&fx, 0, 0);
    assert_int_equal(init->kind, EXPR_KIND_BINARY);
    assert_int_equal(init->as.binary.kind, BINARY_KIND_ADD);
    parser_fixture_release(&fx);
}

static void test_typedef_use(void **state) {
    parser_fixture_t fx;
    decl_t *first;
    decl_t *second;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "typedef int T; T x;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);

    first = decl_at(&fx, 0);
    assert_int_equal(first->kind, DECL_KIND_TYPE);
    assert_int_equal(first->n, 1);
    assert_int_equal(first->declspec.storage, STORAGE_CLASS_TYPEDEF);
    assert_int_equal(first->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(first->as.init_decls[0].declarator), "T");

    second = decl_at(&fx, 1);
    assert_int_equal(second->kind, DECL_KIND_OBJ);
    assert_int_equal(second->n, 1);
    assert_int_equal(second->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(second->declspec.types, TYPE_NONE);
    assert_non_null((void *)second->declspec.tdef_name);
    assert_string_equal(second->declspec.tdef_name, "T");
    assert_string_equal(
        ptest_declarator_name(second->as.init_decls[0].declarator), "x");
    parser_fixture_release(&fx);
}

/* ---- function specifiers and pointer qualifier placement ---- */

static void test_func_inline_definition(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "inline int f(int a){ return a; }");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_INLINE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.func.declarator), "f");
    assert_non_null(d->as.func.body);
    parser_fixture_release(&fx);
}

static void test_func_inline_declaration(void **state) {
    parser_fixture_t fx;
    decl_t *d;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "inline int f(int a);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.func_spec, FUNC_SPEC_INLINE);
    assert_int_equal(d->declspec.types, TYPE_INT);
    assert_string_equal(
        ptest_declarator_name(d->as.init_decls[0].declarator), "f");
    parser_fixture_release(&fx);
}

static void test_decl_const_pointer(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "const int * p;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_CONST);
    assert_int_equal(d->declspec.types, TYPE_INT);

    dec = d->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "p");
    assert_int_equal(ptest_ptr_depth(dec), 1);
    assert_non_null(dec->ptr);
    assert_int_equal(dec->ptr->quals, TYPE_QUAL_NONE);
    parser_fixture_release(&fx);
}

static void test_decl_pointer_const(void **state) {
    parser_fixture_t fx;
    decl_t *d;
    declarator_t *dec;

    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int * const p;");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);

    d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_int_equal(d->declspec.storage, STORAGE_CLASS_NONE);
    assert_int_equal(d->declspec.type_quals, TYPE_QUAL_NONE);
    assert_int_equal(d->declspec.types, TYPE_INT);

    dec = d->as.init_decls[0].declarator;
    assert_string_equal(ptest_declarator_name(dec), "p");
    assert_int_equal(ptest_ptr_depth(dec), 1);
    assert_non_null(dec->ptr);
    assert_int_equal(dec->ptr->quals, TYPE_QUAL_CONST);
    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_storage_typedef),
        cmocka_unit_test(test_storage_extern),
        cmocka_unit_test(test_storage_static),
        cmocka_unit_test(test_storage_auto),
        cmocka_unit_test(test_storage_register),
        cmocka_unit_test(test_qualifier_const),
        cmocka_unit_test(test_qualifier_volatile),
        cmocka_unit_test(test_qualifier_restrict_pointer),
        cmocka_unit_test(test_qualifier_const_volatile),
        cmocka_unit_test(test_qualifier_const_restrict_volatile),
        cmocka_unit_test(test_type_void),
        cmocka_unit_test(test_type_char),
        cmocka_unit_test(test_type_short),
        cmocka_unit_test(test_type_int),
        cmocka_unit_test(test_type_long),
        cmocka_unit_test(test_type_long_long),
        cmocka_unit_test(test_type_float),
        cmocka_unit_test(test_type_double),
        cmocka_unit_test(test_type_signed),
        cmocka_unit_test(test_type_unsigned),
        cmocka_unit_test(test_type_bool),
        cmocka_unit_test(test_type_complex),
        cmocka_unit_test(test_type_imaginary),
        cmocka_unit_test(test_type_unsigned_long_long),
        cmocka_unit_test(test_type_long_double),
        cmocka_unit_test(test_type_unsigned_int),
        cmocka_unit_test(test_type_long_long_int),
        cmocka_unit_test(test_type_signed_char),
        cmocka_unit_test(test_spec_static_const),
        cmocka_unit_test(test_multiple_declarators),
        cmocka_unit_test(test_initialized_literal),
        cmocka_unit_test(test_initialized_expr),
        cmocka_unit_test(test_typedef_use),
        cmocka_unit_test(test_func_inline_definition),
        cmocka_unit_test(test_func_inline_declaration),
        cmocka_unit_test(test_decl_const_pointer),
        cmocka_unit_test(test_decl_pointer_const),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
