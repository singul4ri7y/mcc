#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include "parser_common.h"

/* Empty translation unit produces no declarations. */
static void empty_translation_unit(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "");
    assert_decl_count(&fx, 0);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* A lone semicolon is an empty declaration, not an error. */
static void lone_semicolon_is_empty_declaration(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, ";");
    assert_decl_count(&fx, 1);
    assert_int_equal(decl_at(&fx, 0)->kind, DECL_KIND_EMPTY);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* A single global object declaration. */
static void single_object_declaration(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x;");
    assert_decl_count(&fx, 1);

    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_int_equal(d->n, 1);
    assert_string_equal(ptest_declarator_name(d->as.init_decls[0].declarator),
        "x");
    assert_int_equal(ptest_dd_outer_kind(d->as.init_decls[0].declarator),
        DD_KIND_IDENT);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* Several global objects each become their own declaration. */
static void multiple_object_declarations(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x; float y; char z;");
    assert_decl_count(&fx, 3);

    decl_t *d0 = decl_at(&fx, 0);
    decl_t *d1 = decl_at(&fx, 1);
    decl_t *d2 = decl_at(&fx, 2);
    assert_int_equal(d0->kind, DECL_KIND_OBJ);
    assert_int_equal(d1->kind, DECL_KIND_OBJ);
    assert_int_equal(d2->kind, DECL_KIND_OBJ);
    assert_string_equal(ptest_declarator_name(d0->as.init_decls[0].declarator),
        "x");
    assert_string_equal(ptest_declarator_name(d1->as.init_decls[0].declarator),
        "y");
    assert_string_equal(ptest_declarator_name(d2->as.init_decls[0].declarator),
        "z");
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* Objects mixed with a function definition in one TU. */
static void mixed_objects_and_function_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int x; int f(int a) { return a; }");
    assert_decl_count(&fx, 2);

    decl_t *d0 = decl_at(&fx, 0);
    decl_t *d1 = decl_at(&fx, 1);
    assert_int_equal(d0->kind, DECL_KIND_OBJ);
    assert_int_equal(d1->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d0->as.init_decls[0].declarator),
        "x");
    assert_string_equal(ptest_declarator_name(d1->as.func.declarator), "f");
    assert_non_null(d1->as.func.body);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* A prototype (object-kind decl) followed by its definition (func-kind). */
static void function_prototype_then_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(int a); int f(int a) { return a; }");
    assert_decl_count(&fx, 2);

    decl_t *proto = decl_at(&fx, 0);
    decl_t *defn = decl_at(&fx, 1);

    /* Prototypes are stored as object-kind declarations with a function
     * declarator and no body. */
    assert_int_equal(proto->kind, DECL_KIND_OBJ);
    assert_int_equal(proto->n, 1);
    assert_string_equal(
        ptest_declarator_name(proto->as.init_decls[0].declarator), "f");
    assert_int_equal(
        ptest_dd_outer_kind(proto->as.init_decls[0].declarator),
        DD_KIND_FUNC);

    assert_int_equal(defn->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(defn->as.func.declarator), "f");
    assert_non_null(defn->as.func.body);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* Global objects may appear both before and after a function definition. */
static void global_objects_before_and_after_function(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int before; int f(int a) { return a; } int after;");
    assert_decl_count(&fx, 3);

    decl_t *d0 = decl_at(&fx, 0);
    decl_t *d1 = decl_at(&fx, 1);
    decl_t *d2 = decl_at(&fx, 2);
    assert_int_equal(d0->kind, DECL_KIND_OBJ);
    assert_int_equal(d1->kind, DECL_KIND_FUNC);
    assert_int_equal(d2->kind, DECL_KIND_OBJ);
    assert_string_equal(ptest_declarator_name(d0->as.init_decls[0].declarator),
        "before");
    assert_string_equal(ptest_declarator_name(d1->as.func.declarator), "f");
    assert_non_null(d1->as.func.body);
    assert_string_equal(ptest_declarator_name(d2->as.init_decls[0].declarator),
        "after");
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* Global typedefs declare a name usable by later declarations. */
static void global_typedef_declaration_and_use(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "typedef int myint; myint x;");
    assert_decl_count(&fx, 2);

    decl_t *tdef = decl_at(&fx, 0);
    decl_t *use = decl_at(&fx, 1);
    /* The parser keeps typedefs as object-kind decls with the typedef
     * storage bit set. */
    assert_int_equal(tdef->kind, DECL_KIND_OBJ);
    assert_true((tdef->declspec.storage & STORAGE_CLASS_TYPEDEF) != 0);
    assert_string_equal(
        ptest_declarator_name(tdef->as.init_decls[0].declarator), "myint");

    assert_int_equal(use->kind, DECL_KIND_OBJ);
    assert_string_equal(ptest_declarator_name(use->as.init_decls[0].declarator),
        "x");
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* A definition with an empty parameter list parses as a function. */
static void function_definition_empty_parameter_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f() { return 0; }");
    assert_decl_count(&fx, 1);

    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d->as.func.declarator), "f");
    assert_non_null(d->as.func.body);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

/* Old-style K&R function definition with separate parameter declarations. */
static void kr_function_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);

    parse_source_ok(&fx, "int f(a, b) int a; int b; { return a+b; }");
    assert_decl_count(&fx, 1);

    decl_t *d = decl_at(&fx, 0);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_string_equal(ptest_declarator_name(d->as.func.declarator), "f");
    /* Two old-style (K&R) parameter declarations: int a; int b; */
    assert_int_equal(d->n, 2);
    assert_true(d->as.func.declarator->dd->as.func.is_kr);
    assert_non_null(d->as.func.body);
    assert_no_diagnostics(&fx);

    parser_fixture_release(&fx);
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(empty_translation_unit),
        cmocka_unit_test(lone_semicolon_is_empty_declaration),
        cmocka_unit_test(single_object_declaration),
        cmocka_unit_test(multiple_object_declarations),
        cmocka_unit_test(mixed_objects_and_function_definition),
        cmocka_unit_test(function_prototype_then_definition),
        cmocka_unit_test(global_objects_before_and_after_function),
        cmocka_unit_test(global_typedef_declaration_and_use),
        cmocka_unit_test(function_definition_empty_parameter_list),
        cmocka_unit_test(kr_function_definition),
    };

    return cmocka_run_group_tests(tests, NULL, NULL);
}
