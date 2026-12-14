#include "parser_common.h"

static declarator_t *proto_declarator(parser_fixture_t *fx, size_t di,
    size_t ii) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_OBJ);
    assert_true(ii < d->n);
    assert_non_null(d->as.init_decls[ii].declarator);
    return d->as.init_decls[ii].declarator;
}

static declarator_t *funcdef_declarator(parser_fixture_t *fx, size_t di) {
    decl_t *d = decl_at(fx, di);
    assert_int_equal(d->kind, DECL_KIND_FUNC);
    assert_non_null(d->as.func.declarator);
    return d->as.func.declarator;
}

static direct_declarator_t *outer_dd(declarator_t *d) {
    assert_non_null(d);
    assert_non_null(d->dd);
    return d->dd;
}

static void function_empty_params(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f();");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->n, 1);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal(ptest_dd_base_kind(dec), DD_KIND_IDENT);
        assert_int_equal(ptest_ptr_depth(dec), 0);
        assert_int_equal((int)dec->dd->as.func.nparams, 0);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
    }
    parser_fixture_release(&fx);
}

static void function_empty_params_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(){return 0;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = funcdef_declarator(&fx, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 0);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        assert_non_null(d->as.func.body);
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
    }
    parser_fixture_release(&fx);
}

static void function_single_param(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->n, 1);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 1);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_non_null(params[0].declarator);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_int_equal(ptest_dd_outer_kind(params[0].declarator),
            DD_KIND_IDENT);
        assert_int_equal(ptest_ptr_depth(params[0].declarator), 0);
    }
    parser_fixture_release(&fx);
}

static void function_single_param_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){return a;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = funcdef_declarator(&fx, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 1);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_non_null(d->as.func.body);
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
        assert_int_equal(items[0].as.stmt.as.return_stmt.expr->kind,
            EXPR_KIND_IDENT);
        assert_string_equal(
            items[0].as.stmt.as.return_stmt.expr->as.ident, "a");
    }
    parser_fixture_release(&fx);
}

static void function_multiple_params(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a,int b);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->n, 1);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_int_equal(params[1].kind, PARAM_KIND_DECL);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_string_equal(ptest_declarator_name(params[1].declarator), "b");
    }
    parser_fixture_release(&fx);
}

static void function_multiple_params_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int add(int a,int b){return a;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = funcdef_declarator(&fx, 0);
        assert_string_equal(ptest_declarator_name(dec), "add");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_string_equal(ptest_declarator_name(params[1].declarator), "b");
        assert_non_null(d->as.func.body);
    }
    parser_fixture_release(&fx);
}

static void function_variadic(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a,...);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_int_equal(params[1].kind, PARAM_KIND_VARIADIC);
    }
    parser_fixture_release(&fx);
}

static void function_variadic_multiple(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a,int b,...);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        assert_int_equal((int)dec->dd->as.func.nparams, 3);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_int_equal(params[1].kind, PARAM_KIND_DECL);
        assert_int_equal(params[2].kind, PARAM_KIND_VARIADIC);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_string_equal(ptest_declarator_name(params[1].declarator), "b");
    }
    parser_fixture_release(&fx);
}

static void kr_function_ident_list(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(a,b);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal(dec->dd->as.func.is_kr, 1);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_KR_IDENT);
        assert_int_equal(params[1].kind, PARAM_KIND_KR_IDENT);
        assert_string_equal(params[0].name, "a");
        assert_string_equal(params[1].name, "b");
    }
    parser_fixture_release(&fx);
}

static void kr_function_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(a,b) int a; int b; {return a+b;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = funcdef_declarator(&fx, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal(dec->dd->as.func.is_kr, 1);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_KR_IDENT);
        assert_int_equal(params[1].kind, PARAM_KIND_KR_IDENT);
        assert_string_equal(params[0].name, "a");
        assert_string_equal(params[1].name, "b");
        assert_int_equal(d->n, 2);
        assert_non_null(d->as.func.old_style_decl);
        assert_string_equal(
            ptest_declarator_name(d->as.func.old_style_decl[0].declarator),
            "a");
        assert_string_equal(
            ptest_declarator_name(d->as.func.old_style_decl[1].declarator),
            "b");
        assert_non_null(d->as.func.body);
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 1);
        assert_int_equal(items[0].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[0].as.stmt.as.return_stmt.expr);
        assert_int_equal(items[0].as.stmt.as.return_stmt.expr->kind,
            EXPR_KIND_BINARY);
    }
    parser_fixture_release(&fx);
}

static void function_array_param(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int h(int x[10]);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "h");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 1);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        declarator_t *pd = params[0].declarator;
        assert_non_null(pd);
        assert_string_equal(ptest_declarator_name(pd), "x");
        assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
        assert_int_equal(outer_dd(pd)->as.array.quals, TYPE_QUAL_NONE);
        assert_int_equal(outer_dd(pd)->as.array.has_static, 0);
        assert_int_equal(outer_dd(pd)->as.array.has_vla, 0);
        assert_non_null(outer_dd(pd)->as.array.size);
        assert_int_equal(outer_dd(pd)->as.array.size->kind,
            EXPR_KIND_LITERAL);
        assert_int_equal(
            (int)outer_dd(pd)->as.array.size->as.literal.as.integer.value,
            10);
    }
    parser_fixture_release(&fx);
}

static void function_static_array_param(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void g(int arr[static 10]);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->declspec.types, TYPE_VOID);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "g");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 1);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        declarator_t *pd = params[0].declarator;
        assert_non_null(pd);
        assert_string_equal(ptest_declarator_name(pd), "arr");
        assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
        assert_int_equal(outer_dd(pd)->as.array.has_static, 1);
        assert_non_null(outer_dd(pd)->as.array.size);
        assert_int_equal(
            (int)outer_dd(pd)->as.array.size->as.literal.as.integer.value,
            10);
    }
    parser_fixture_release(&fx);
}

static void function_qual_array_param(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "void g(int arr[const 10]);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "g");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 1);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        declarator_t *pd = params[0].declarator;
        assert_non_null(pd);
        assert_string_equal(ptest_declarator_name(pd), "arr");
        assert_int_equal(ptest_dd_outer_kind(pd), DD_KIND_ARRAY);
        assert_true((outer_dd(pd)->as.array.quals & TYPE_QUAL_CONST) != 0);
        assert_int_equal(outer_dd(pd)->as.array.has_static, 0);
        assert_non_null(outer_dd(pd)->as.array.size);
    }
    parser_fixture_release(&fx);
}

static void function_prototype_vs_definition(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a); int f(int a){return a;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    {
        decl_t *proto = decl_at(&fx, 0);
        decl_t *defn = decl_at(&fx, 1);
        assert_int_equal(proto->kind, DECL_KIND_OBJ);
        assert_int_equal(proto->n, 1);
        assert_string_equal(
            ptest_declarator_name(proto->as.init_decls[0].declarator), "f");
        assert_int_equal(
            ptest_dd_outer_kind(proto->as.init_decls[0].declarator),
            DD_KIND_FUNC);
        assert_int_equal(
            (int)proto->as.init_decls[0].declarator->dd->as.func.nparams, 1);
        assert_int_equal(
            proto->as.init_decls[0].declarator->dd->as.func.is_kr, 0);
        assert_int_equal(defn->kind, DECL_KIND_FUNC);
        assert_string_equal(
            ptest_declarator_name(defn->as.func.declarator), "f");
        assert_int_equal(
            ptest_dd_outer_kind(defn->as.func.declarator), DD_KIND_FUNC);
        assert_int_equal(
            (int)defn->as.func.declarator->dd->as.func.nparams, 1);
        assert_non_null(defn->as.func.body);
    }
    parser_fixture_release(&fx);
}

static void function_multiple_in_one_tu(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){return a;} int g(int b){return b;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 2);
    {
        decl_t *d0 = decl_at(&fx, 0);
        decl_t *d1 = decl_at(&fx, 1);
        assert_int_equal(d0->kind, DECL_KIND_FUNC);
        assert_int_equal(d1->kind, DECL_KIND_FUNC);
        assert_string_equal(
            ptest_declarator_name(d0->as.func.declarator), "f");
        assert_string_equal(
            ptest_declarator_name(d1->as.func.declarator), "g");
        assert_int_equal(
            (int)d0->as.func.declarator->dd->as.func.nparams, 1);
        assert_int_equal(
            (int)d1->as.func.declarator->dd->as.func.nparams, 1);
        assert_non_null(d0->as.func.body);
        assert_non_null(d1->as.func.body);
        parameter_t *p0 =
            (parameter_t *)d0->as.func.declarator->dd->as.func.params;
        parameter_t *p1 =
            (parameter_t *)d1->as.func.declarator->dd->as.func.params;
        assert_non_null(p0);
        assert_non_null(p1);
        assert_string_equal(ptest_declarator_name(p0[0].declarator), "a");
        assert_string_equal(ptest_declarator_name(p1[0].declarator), "b");
    }
    parser_fixture_release(&fx);
}

static void function_body_block_items(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(int a){int x; x = 1; return x;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_string_equal(
            ptest_declarator_name(d->as.func.declarator), "f");
        assert_int_equal(
            (int)d->as.func.declarator->dd->as.func.nparams, 1);
        stmt_t *body = ptest_func_body(&fx, 0);
        size_t n = 0;
        block_item_t *items = ptest_block_items(body, &n);
        assert_int_equal((int)n, 3);
        assert_int_equal(items[0].kind, BLOCK_ITEM_KIND_DECL);
        assert_int_equal(items[0].as.decl.kind, DECL_KIND_OBJ);
        assert_string_equal(
            ptest_declarator_name(items[0].as.decl.as.init_decls[0].declarator),
            "x");
        assert_int_equal(items[1].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[1].as.stmt.kind, STMT_KIND_EXPR);
        assert_non_null(items[1].as.stmt.as.expr);
        assert_int_equal(items[1].as.stmt.as.expr->kind, EXPR_KIND_ASSIGN);
        assert_int_equal(items[2].kind, BLOCK_ITEM_KIND_STMT);
        assert_int_equal(items[2].as.stmt.kind, STMT_KIND_RETURN);
        assert_non_null(items[2].as.stmt.as.return_stmt.expr);
        assert_int_equal(items[2].as.stmt.as.return_stmt.expr->kind,
            EXPR_KIND_IDENT);
        assert_string_equal(
            items[2].as.stmt.as.return_stmt.expr->as.ident, "x");
    }
    parser_fixture_release(&fx);
}

static void function_inline(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "inline int f(int a){return a;}");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_FUNC);
        assert_int_equal(d->declspec.func_spec, FUNC_SPEC_INLINE);
        assert_int_equal(d->declspec.types, TYPE_INT);
        assert_string_equal(
            ptest_declarator_name(d->as.func.declarator), "f");
        assert_int_equal(
            ptest_dd_outer_kind(d->as.func.declarator), DD_KIND_FUNC);
        assert_int_equal(
            (int)d->as.func.declarator->dd->as.func.nparams, 1);
        assert_int_equal(
            d->as.func.declarator->dd->as.func.is_kr, 0);
        parameter_t *params =
            (parameter_t *)d->as.func.declarator->dd->as.func.params;
        assert_non_null(params);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_non_null(d->as.func.body);
    }
    parser_fixture_release(&fx);
}

static void function_param_names_types(void **state) {
    parser_fixture_t fx;
    parser_fixture_init(&fx);
    parse_source_ok(&fx, "int f(char a,float b);");
    assert_no_diagnostics(&fx);
    assert_decl_count(&fx, 1);
    {
        decl_t *d = decl_at(&fx, 0);
        assert_int_equal(d->kind, DECL_KIND_OBJ);
        assert_int_equal(d->declspec.types, TYPE_INT);
        declarator_t *dec = proto_declarator(&fx, 0, 0);
        assert_string_equal(ptest_declarator_name(dec), "f");
        assert_int_equal(ptest_dd_outer_kind(dec), DD_KIND_FUNC);
        assert_int_equal((int)dec->dd->as.func.nparams, 2);
        assert_int_equal(dec->dd->as.func.is_kr, 0);
        parameter_t *params = (parameter_t *)dec->dd->as.func.params;
        assert_non_null(params);
        assert_int_equal(params[0].kind, PARAM_KIND_DECL);
        assert_int_equal(params[1].kind, PARAM_KIND_DECL);
        assert_string_equal(ptest_declarator_name(params[0].declarator), "a");
        assert_string_equal(ptest_declarator_name(params[1].declarator), "b");
        assert_int_equal(ptest_ptr_depth(params[0].declarator), 0);
        assert_int_equal(ptest_ptr_depth(params[1].declarator), 0);
        assert_int_equal(ptest_dd_outer_kind(params[0].declarator),
            DD_KIND_IDENT);
        assert_int_equal(ptest_dd_outer_kind(params[1].declarator),
            DD_KIND_IDENT);
    }
    parser_fixture_release(&fx);
}

int main() {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(function_empty_params),
        cmocka_unit_test(function_empty_params_definition),
        cmocka_unit_test(function_single_param),
        cmocka_unit_test(function_single_param_definition),
        cmocka_unit_test(function_multiple_params),
        cmocka_unit_test(function_multiple_params_definition),
        cmocka_unit_test(function_variadic),
        cmocka_unit_test(function_variadic_multiple),
        cmocka_unit_test(kr_function_ident_list),
        cmocka_unit_test(kr_function_definition),
        cmocka_unit_test(function_array_param),
        cmocka_unit_test(function_static_array_param),
        cmocka_unit_test(function_qual_array_param),
        cmocka_unit_test(function_prototype_vs_definition),
        cmocka_unit_test(function_multiple_in_one_tu),
        cmocka_unit_test(function_body_block_items),
        cmocka_unit_test(function_inline),
        cmocka_unit_test(function_param_names_types),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
