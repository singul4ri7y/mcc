#include <stdio.h>
#include <stdbool.h>
#include <stdarg.h>
#include "ast.h"
#include "diag.h"

#define RENDER_FLAG(flags, flag, name)    \
    if((flags) & (flag)) {                \
        if(!first) putc(' ', stdout);     \
        fputs((name), stdout);            \
        first = false;                    \
    }


static void render_decl_spec(
    const decl_spec_t *restrict spec,
    int depth,
    buffer_t *restrict spans
);
static void render_declarator(
    const declarator_t *restrict decl,
    int depth,
    buffer_t *restrict spans
);
static void render_expr(
    const expr_t *restrict expr,
    int depth,
    buffer_t *restrict spans
);
static void render_decl(
    decl_t *restrict d,
    int depth,
    buffer_t *restrict spans
);

static void render_indent(int depth) {
    while(depth--)
        fputs("  ", stdout);
}

/* Renders one AST property without a trailing newline. */
static void render_property(int depth, const char *restrict fmt, ...) {
    render_indent(depth);
    fputs("- ", stdout);

    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

static void render_span(
    buffer_t *restrict spans,
    int index,
    int depth
) {

    render_indent(depth);
    fputs("- !Span", stdout);
    if(index < 0) fputs(" [-1]", stdout);
    putc('\n', stdout);

    const span_t *span = BUFFER_GET(spans, span_t, index);
    render_property(depth + 1, "start: %lu:%lu\n",
        (unsigned long) span->start.row,
        (unsigned long) span->start.col);
    render_property(depth + 1, "end: %lu:%lu\n",
        (unsigned long) span->end.row,
        (unsigned long) span->end.col);
}

/* Renders a designator list in source order. */
static void render_designator(
    const designator_t *restrict desig,
    int depth,
    buffer_t *restrict spans
) {
    int idx = 0;
    while(desig != NULL) {
        render_indent(depth);
        printf("[%d]: !Designator\n", idx);
        render_span(spans, desig->span, depth + 1);

        switch(desig->kind) {
        case DESIG_KIND_INDEX:
            putc('\n', stdout);
            render_property(depth + 1, "index: ");
            render_expr(desig->as.index, depth + 2, spans);
            break;

        case DESIG_KIND_FIELD:
            putc('\n', stdout);
            render_property(depth + 1, "field: '%s'\n", desig->as.field);
            break;

        default:
            break;
        }

        desig = desig->next;
        if(desig) putc('\n', stdout);
        idx++;
    }
}

static void render_designation(
    const designation_t *restrict desg,
    int depth,
    buffer_t *restrict spans
) {
    render_property(depth, "!Designation\n");
    render_span(spans, desg->span, depth + 1);

    if(desg->designator) {
        putc('\n', stdout);
        render_property(depth + 1, "designators: ");
        putc('\n', stdout);
        render_designator(desg->designator, depth + 2, spans);
    }
}

static void render_initializer(
    const initializer_t *restrict init,
    int depth,
    buffer_t *restrict spans
) {
    if(init->kind == INIT_KIND_NONE) goto end;

    if(init->kind == INIT_KIND_EXPR) {
        render_expr(init->as.expr, depth + 1, spans);
        goto end;
    }

    printf("!InitList <%u>", init->nitems);
    putc('\n', stdout);
    render_span(spans, init->span, depth + 1);

    if(init->nitems > 0 && init->as.items) {
        putc('\n', stdout);
        render_property(depth + 1, "items: ");
        putc('\n', stdout);

        for(unsigned int i = 0; i < init->nitems; i++) {
            init_item_t *item = &init->as.items[i];

            render_indent(depth + 2);
            printf("[%u]: !InitItem\n", i);
            render_span(spans, item->span, depth + 3);

            if(item->designation) {
                putc('\n', stdout);
                render_designation(item->designation, depth + 3, spans);
            }

            if(item->init.kind != INIT_KIND_NONE) {
                putc('\n', stdout);
                render_indent(depth + 3);
                fputs("- ", stdout);
                render_initializer(&item->init, depth + 3, spans);
            }

            if(i + 1 < init->nitems) putc('\n', stdout);
        }
    }

end:
    return;
}

static const char *get_base_name(base_t base) {
    const char *res = NULL;

    switch(base) {
    case BASE_HEX:     res = "hex";     goto end;
    case BASE_DECIMAL: res = "decimal"; goto end;
    case BASE_OCTAL:   res = "octal";   goto end;
    case BASE_BINARY:  res = "binary";  goto end;
    default:           res = "none";    goto end;
    }

end:
    return res;
}

static const char *get_float_suffix_name(float_suffix_t suffix) {
    const char *res = NULL;

    switch(suffix) {
    case FLOAT_SUFFIX_F: res = "f";    goto end;
    case FLOAT_SUFFIX_L: res = "l";    goto end;
    default:             res = "none"; goto end;
    }

end:
    return res;
}

static const char *get_ch_prefix_name(unsigned int prefix) {
    const char *res = NULL;

    switch(prefix) {
    case STRING_CH_PREFIX_WIDE: res = "wide"; goto end;
    default:                    res = "none"; goto end;
    }

end:
    return res;
}

static const char *get_unary_kind_name(unary_kind_t kind) {
    const char *res = NULL;

    switch(kind) {
    case UNARY_KIND_ADDR:    res = "&";  goto end;
    case UNARY_KIND_DEREF:   res = "*";  goto end;
    case UNARY_KIND_POS:     res = "+";  goto end;
    case UNARY_KIND_NEG:     res = "-";  goto end;
    case UNARY_KIND_BITNOT:  res = "~";  goto end;
    case UNARY_KIND_LOGNOT:  res = "!";  goto end;
    case UNARY_KIND_PRE_INC: res = "++"; goto end;
    case UNARY_KIND_PRE_DEC: res = "--"; goto end;
    default:                 res = "?";  goto end;
    }

end:
    return res;
}

static const char *get_binary_kind_name(binary_kind_t kind) {
    const char *res = NULL;

    switch(kind) {
    case BINARY_KIND_MUL:    res = "*";  goto end;
    case BINARY_KIND_DIV:    res = "/";  goto end;
    case BINARY_KIND_MOD:    res = "%";  goto end;
    case BINARY_KIND_ADD:    res = "+";  goto end;
    case BINARY_KIND_SUB:    res = "-";  goto end;
    case BINARY_KIND_SHL:    res = "<<"; goto end;
    case BINARY_KIND_SHR:    res = ">>"; goto end;
    case BINARY_KIND_LT:     res = "<";  goto end;
    case BINARY_KIND_LE:     res = "<="; goto end;
    case BINARY_KIND_GT:     res = ">";  goto end;
    case BINARY_KIND_GE:     res = ">="; goto end;
    case BINARY_KIND_EQ:     res = "=="; goto end;
    case BINARY_KIND_NE:     res = "!="; goto end;
    case BINARY_KIND_BITAND: res = "&";  goto end;
    case BINARY_KIND_BITXOR: res = "^";  goto end;
    case BINARY_KIND_BITOR:  res = "|";  goto end;
    case BINARY_KIND_LOGAND: res = "&&"; goto end;
    case BINARY_KIND_LOGOR:  res = "||"; goto end;
    default:                 res = "?";  goto end;
    }

end:
    return res;
}

static const char *get_assign_kind_name(assign_kind_t kind) {
    const char *res = NULL;

    switch(kind) {
    case ASSIGN_KIND_ASGN: res = "=";   goto end;
    case ASSIGN_KIND_ADD:  res = "+=";  goto end;
    case ASSIGN_KIND_SUB:  res = "-=";  goto end;
    case ASSIGN_KIND_MUL:  res = "*=";  goto end;
    case ASSIGN_KIND_DIV:  res = "/=";  goto end;
    case ASSIGN_KIND_MOD:  res = "%=";  goto end;
    case ASSIGN_KIND_SHL:  res = "<<="; goto end;
    case ASSIGN_KIND_SHR:  res = ">>="; goto end;
    case ASSIGN_KIND_AND:  res = "&=";  goto end;
    case ASSIGN_KIND_XOR:  res = "^=";  goto end;
    case ASSIGN_KIND_OR:   res = "|=";  goto end;
    default:               res = "?";   goto end;
    }

end:
    return res;
}

static void render_literal(
    const literal_t *restrict lit,
    int depth,
    buffer_t *restrict spans
) {
    switch(lit->kind) {
    case LITERAL_KIND_INT:
        fputs("!IntLiteral\n", stdout);
        break;

    case LITERAL_KIND_FLOAT:
        fputs("!FloatLiteral\n", stdout);
        break;

    case LITERAL_KIND_STRING:
        fputs("!StringLiteral\n", stdout);
        break;

    case LITERAL_KIND_CHAR:
        fputs("!CharLiteral\n", stdout);
        break;

    default:
        fputs("!Literal\n", stdout);
        break;
    }
    render_span(spans, lit->span, depth + 1);

    switch(lit->kind) {
    case LITERAL_KIND_INT:
        putc('\n', stdout);
        render_property(depth + 1, "value: %llu\n",
            (unsigned long long) lit->as.integer.value);
        render_property(depth + 1, "base: %s\n",
            get_base_name(lit->as.integer.base));
        render_property(depth + 1, "unsigned: %s\n",
            lit->as.integer.is_unsigned ? "true" : "false");
        render_property(depth + 1, "long rank: %u\n", lit->as.integer.long_rank);
        if(lit->as.integer.overflow)
            render_property(depth + 1, "overflow: true\n");
        break;

    case LITERAL_KIND_FLOAT:
        putc('\n', stdout);
        render_property(depth + 1, "value: %Lg\n", lit->as.real.value);
        render_property(depth + 1, "suffix: %s\n",
            get_float_suffix_name(lit->as.real.suffix));
        if(lit->as.real.is_hex)
            render_property(depth + 1, "hex: true\n");
        break;

    case LITERAL_KIND_CHAR:
        putc('\n', stdout);
        render_property(depth + 1, "value: %u\n", lit->as.ch.value);
        render_property(depth + 1, "prefix: %s\n",
            get_ch_prefix_name(lit->as.ch.prefix));
        if(lit->as.ch.multi)
            render_property(depth + 1, "multi: true\n");
        if(lit->as.ch.malformed)
            render_property(depth + 1, "malformed: true\n");
        break;

    case LITERAL_KIND_STRING:
        putc('\n', stdout);
        render_property(depth + 1, "len: %zu\n", lit->as.str.len);
        render_property(depth + 1, "prefix: %s\n",
            get_ch_prefix_name(lit->as.str.prefix));
        if(lit->as.str.malformed)
            render_property(depth + 1, "malformed: true\n");
        break;

    default:
        break;
    }
}

static void render_type_name(
    const type_name_t *restrict tn,
    int depth,
    buffer_t *restrict spans
) {
    fputs("!TypeName\n", stdout);
    render_span(spans, tn->span, depth + 1);

    putc('\n', stdout);
    render_decl_spec(&tn->spec, depth + 1, spans);

    if(tn->abstract_declarator) {
        putc('\n', stdout);
        render_declarator(tn->abstract_declarator, depth + 1, spans);
    }
}

static void render_expr(
    const expr_t *restrict expr,
    int depth,
    buffer_t *restrict spans
) {
    if(!expr) goto end;

    switch(expr->kind) {
    case EXPR_KIND_IDENT:
        printf("!Ident '%s'\n", expr->as.ident);
        render_span(spans, expr->span, depth + 1);
        break;

    case EXPR_KIND_LITERAL:
        render_literal(&expr->as.literal, depth, spans);
        break;

    case EXPR_KIND_GROUP:
        fputs("!GroupExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_expr(expr->as.grouping.inner, depth + 2, spans);
        break;

    case EXPR_KIND_COMPOUND_LITERAL:
        fputs("!CompoundLiteral\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_type_name(&expr->as.compound.type, depth + 2, spans);
        putc('\n', stdout);
        render_indent(depth + 1);
        fputs("- ", stdout);
        render_initializer(&expr->as.compound.init, depth + 1, spans);
        break;

    case EXPR_KIND_CALL:
        fputs("!CallExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "nargs: %u\n", (unsigned int) expr->n);
        render_property(depth + 1, "callee: ");
        render_expr(expr->as.call.callee, depth + 2, spans);

        if(expr->as.call.args) {
            putc('\n', stdout);
            render_property(depth + 1, "args:\n");

            for(uint64_t i = 0; i < expr->n; i++) {
                render_indent(depth + 2);
                printf("[%lu]: ", i);
                render_expr(expr->as.call.args, depth + 2, spans);

                if(i + 1 < expr->n) putc('\n', stdout);
            }
        }
        break;

    case EXPR_KIND_INDEX:
        fputs("!IndexExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "buffer: ");
        render_expr(expr->as.index.buffer, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "index: ");
        render_expr(expr->as.index.idx, depth + 2, spans);
        break;

    case EXPR_KIND_MEMBER:
        fputs("!MemberExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "field: '%s'\n", expr->as.member.field);
        render_property(depth + 1, "arrow: %s\n",
            expr->as.member.arrow ? "true" : "false");
        putc('\n', stdout);
        render_property(depth + 1, "object: ");
        render_expr(expr->as.member.obj, depth + 2, spans);
        break;

    case EXPR_KIND_POST_INC:
    case EXPR_KIND_POST_DEC: {
        const char *kind = expr->kind == EXPR_KIND_POST_INC
            ? "PostInc"
            : "PostDec";
        printf("!%sExpr\n", kind);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_expr(expr->as.inner, depth + 2, spans);
        break;
    }

    case EXPR_KIND_UNARY:
        fputs("!UnaryExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "op: '%s'\n",
            get_unary_kind_name(expr->as.unary.kind));
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_expr(expr->as.unary.expr, depth + 2, spans);
        break;

    case EXPR_KIND_SIZEOF_EXPR:
        fputs("!SizeofExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_expr(expr->as.inner, depth + 2, spans);
        break;

    case EXPR_KIND_SIZEOF_TYPE:
        fputs("!SizeofType\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_type_name(&expr->as.sizeof_type.type, depth + 2, spans);
        break;

    case EXPR_KIND_CAST:
        fputs("!CastExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_type_name(&expr->as.cast.type, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_expr(expr->as.cast.expr, depth + 2, spans);
        break;

    case EXPR_KIND_BINARY:
        fputs("!BinaryExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "op: '%s'\n",
            get_binary_kind_name(expr->as.binary.kind));
        putc('\n', stdout);
        render_property(depth + 1, "lhs: ");
        render_expr(expr->as.binary.lhs, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "rhs: ");
        render_expr(expr->as.binary.rhs, depth + 2, spans);
        break;

    case EXPR_KIND_COND:
        fputs("!CondExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(expr->as.conditional.cond, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "then: ");
        render_expr(expr->as.conditional.then, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "otherwise: ");
        render_expr(expr->as.conditional.otherwise, depth + 2, spans);
        break;

    case EXPR_KIND_ASSIGN:
        fputs("!AssignExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "op: '%s'",
            get_assign_kind_name(expr->as.assign.kind));
        putc('\n', stdout);
        render_property(depth + 1, "lhs: ");
        render_expr(expr->as.assign.lhs, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "rhs: ");
        render_expr(expr->as.assign.rhs, depth + 2, spans);
        break;

    case EXPR_KIND_COMMA:
        fputs("!CommaExpr\n", stdout);
        render_span(spans, expr->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "lhs: ");
        render_expr(expr->as.comma.lhs, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "rhs: ");
        render_expr(expr->as.comma.rhs, depth + 2, spans);
        break;

    default:
        fputs("!UnknownExpr\n", stdout);
        break;
    }

end:
    return;
}

static void render_stmt(
    const stmt_t *restrict stmt,
    int depth,
    buffer_t *restrict spans
) {
    if(!stmt) goto end;
    switch(stmt->kind) {
    case STMT_KIND_EMPTY:
        fputs("!EmptyStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        break;

    case STMT_KIND_EXPR:
        fputs("!ExprStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);

        if(stmt->as.expr) {
            putc('\n', stdout);
            render_property(depth + 1, "");
            render_expr(stmt->as.expr, depth + 2, spans);
        }
        break;

    case STMT_KIND_BLOCK: {
        size_t nblocks = stmt->as.block_stmt.nblocks;

        printf("!BlockStmt <%lu>\n", nblocks);
        render_span(spans, stmt->span, depth + 1);

        if(nblocks > 0 && stmt->as.block_stmt.blocks) {
            putc('\n', stdout);
            render_property(depth + 1, "items:");
            putc('\n', stdout);

            for(size_t i = 0; i < nblocks; i++) {
                block_item_t *item = &stmt->as.block_stmt.blocks[i];

                render_indent(depth + 2);
                printf("[%zu]: ", i);
                if(item->kind == BLOCK_ITEM_KIND_DECL)
                    render_decl(&item->as.decl, depth + 2, spans);
                else render_stmt(&item->as.stmt, depth + 2, spans);

                if(i + 1 < nblocks) putc('\n', stdout);
            }
        }
        break;
    }

    case STMT_KIND_LABEL:
        printf("!LabelStmt '%s'\n", stmt->as.label.name);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_stmt(stmt->as.label.stmt, depth + 2, spans);
        break;

    case STMT_KIND_CASE:
        fputs("!CaseStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(stmt->as.case_stmt.expr, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "stmt: ");
        render_stmt(stmt->as.case_stmt.stmt, depth + 2, spans);
        break;

    case STMT_KIND_DEFAULT:
        fputs("!DefaultStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_stmt(stmt->as.default_stmt, depth + 2, spans);
        break;

    case STMT_KIND_IF:
        fputs("!IfStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(stmt->as.if_stmt.cond, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "then: ");
        render_stmt(stmt->as.if_stmt.then, depth + 2, spans);

        if(stmt->as.if_stmt.else_then) {
            putc('\n', stdout);
            render_property(depth + 1, "else: ");
            render_stmt(stmt->as.if_stmt.else_then, depth + 2, spans);
        }
        break;

    case STMT_KIND_SWITCH:
        fputs("!SwitchStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(stmt->as.switch_stmt.cond, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "body: ");
        render_stmt(stmt->as.switch_stmt.on, depth + 2, spans);
        break;

    case STMT_KIND_WHILE:
        fputs("!WhileStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(stmt->as.while_stmt.cond, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "loop: ");
        render_stmt(stmt->as.while_stmt.loop, depth + 2, spans);
        break;

    case STMT_KIND_DO_WHILE:
        fputs("!DoWhileStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        putc('\n', stdout);
        render_property(depth + 1, "loop: ");
        render_stmt(stmt->as.do_while.loop, depth + 2, spans);
        putc('\n', stdout);
        render_property(depth + 1, "cond: ");
        render_expr(stmt->as.do_while.cond, depth + 2, spans);
        break;

    case STMT_KIND_FOR: {
        printf("!ForStmt [desugared]\n");
        render_span(spans, stmt->span, depth + 1);

        size_t nblocks = stmt->as.block_stmt.nblocks;
        if(nblocks > 0 && stmt->as.block_stmt.blocks) {
            putc('\n', stdout);
            render_property(depth + 1, "items:\n");

            for(size_t i = 0; i < nblocks; i++) {
                block_item_t *item = &stmt->as.block_stmt.blocks[i];

                render_indent(depth + 2);
                printf("[%zu]: ", i);

                if(item->kind == BLOCK_ITEM_KIND_DECL)
                    render_decl(&item->as.decl, depth + 2, spans);
                else
                    render_stmt(&item->as.stmt, depth + 2, spans);

                putc('\n', stdout);
            }
        }
        break;
    }

    case STMT_KIND_GOTO:
        printf("!GotoStmt '%s'\n", stmt->as.goto_stmt.label);
        render_span(spans, stmt->span, depth + 1);
        break;

    case STMT_KIND_CONTINUE:
        fputs("!ContinueStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        break;

    case STMT_KIND_BREAK:
        fputs("!BreakStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);
        break;

    case STMT_KIND_RETURN:
        fputs("!ReturnStmt\n", stdout);
        render_span(spans, stmt->span, depth + 1);

        if(stmt->as.return_stmt.expr) {
            putc('\n', stdout);
            render_property(depth + 1, "");
            render_expr(stmt->as.return_stmt.expr, depth + 2, spans);
        }
        break;

    case STMT_KIND_INVALID:
    default:
        fputs("!InvalidStmt\n", stdout);
        break;
    }

end:
    return;
}

static inline const char *
get_name_from_dd(const direct_declarator_t *restrict dd) {
    const char *res = NULL;
    if(dd == NULL) goto out;

    switch(dd->kind) {
    case DD_KIND_ARRAY:
    case DD_KIND_FUNC:
        res = get_name_from_dd(dd->base);
        goto out;

    case DD_KIND_PAREN:
        if(dd->as.paren == NULL) goto out;
        res = get_name_from_dd(dd->as.paren->dd);
        goto out;

    case DD_KIND_IDENT:
        res = dd->as.ident;
        goto out;

    case DD_KIND_EMPTY:
    default: goto out;
    }

out:
    return res;
}

static void render_tag_spec(
    const tag_spec_t *restrict tag,
    int depth,
    buffer_t *restrict spans
) {
    if(tag->kind == TAG_KIND_NONE) goto end;

    if(tag->complete) {
        render_property(depth, "!TagSpec");
        putc('\n', stdout);
    } else fputs("!TagSpec [type/opaque]\n", stdout);

    render_span(spans, tag->span, depth + 1);

    putc('\n', stdout);
    render_property(depth + 1, "type: ");
    switch(tag->kind) {
    case TAG_KIND_STRUCT: fputs("struct", stdout); break;
    case TAG_KIND_UNION:  fputs("union", stdout); break;
    case TAG_KIND_ENUM:   fputs("enum", stdout); break;
    default: break;
    }
    putc('\n', stdout);

    if(tag->has_name && tag->name) {
        render_property(depth + 1, "name: %s", tag->name);
        putc('\n', stdout);
    }

    putc('\n', stdout);
    if(tag->complete && tag->items != NULL) {
        render_property(depth + 1, "items: ");
        putc('\n', stdout);

        if(tag->kind == TAG_KIND_ENUM) {
            enum_item_t *items = (enum_item_t *)tag->items;
            for(unsigned int i = 0; i < tag->nitems; i++) {
                render_indent(depth + 2);
                printf("[%u]: !Enumerator\n", i);
                render_property(depth + 3, "name: '%s'", items[i].name);
                putc('\n', stdout);

                if(items[i].value) {
                    render_property(depth + 3, "value: ");
                    render_expr(items[i].value, depth + 4, spans);
                }

                if(i + 1 < tag->nitems) putc('\n', stdout);
            }

            goto end;
        }

        struct_union_field_t *fields = (struct_union_field_t *)tag->items;
        for(unsigned int i = 0; i < tag->nitems; i++) {
            render_indent(depth + 2);
            printf("[%u]: !Field\n", i);

            render_decl_spec(&fields[i].spec, depth + 3, spans);

            if(fields[i].declarator) {
                putc('\n', stdout);
                render_declarator(fields[i].declarator, depth + 3, spans);
            }

            if(fields[i].bit_width) {
                putc('\n', stdout);
                render_property(depth + 3, "bitwidth: ");
                render_expr(fields[i].bit_width, depth + 4, spans);
            }

            if(i + 1 < tag->nitems) putc('\n', stdout);
        }
    }

end:
    return;
}

static void render_decl_spec(
    const decl_spec_t *restrict spec,
    int depth,
    buffer_t *restrict spans
) {
    render_property(depth, "!DeclSpec");
    putc('\n', stdout);
    render_span(spans, spec->span, depth + 1);
    putc('\n', stdout);

    if(spec->tag_spec.kind != TAG_KIND_NONE) {
        if(!spec->tag_spec.complete) {
            render_property(depth + 1, "tag: ");
        }

        render_tag_spec(&spec->tag_spec, depth + 1, spans);
        goto end;
    }

    bool first = true;
    if(spec->storage != STORAGE_CLASS_NONE) {
        render_property(depth + 1, "storage class: ");
        RENDER_FLAG(spec->storage, STORAGE_CLASS_TYPEDEF,  "typedef");
        RENDER_FLAG(spec->storage, STORAGE_CLASS_STATIC,   "static");
        RENDER_FLAG(spec->storage, STORAGE_CLASS_EXTERN,   "extern");
        RENDER_FLAG(spec->storage, STORAGE_CLASS_AUTO,     "auto");
        RENDER_FLAG(spec->storage, STORAGE_CLASS_REGISTER, "register");
    }

    if(spec->type_quals != TYPE_QUAL_NONE) {
        if(first == false) {
            putc('\n', stdout);
            first = true;
        }

        render_property(depth + 1, "type qualifier: ");
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_CONST,    "const");
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_RESTRICT, "restrict");
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_VOLATILE, "volatile");
    }

    if(spec->func_spec != FUNC_SPEC_NONE) {
        if(first == false) {
            putc('\n', stdout);
            first = true;
        }

        render_property(depth + 1, "function specifier: ");
        RENDER_FLAG(spec->func_spec, FUNC_SPEC_INLINE, "inline");
    }

    if(spec->types != TYPE_NONE) {
        if(first == false) {
            putc('\n', stdout);
            first = true;
        }

        render_property(depth + 1, "type specifier: ");
        RENDER_FLAG(spec->types, TYPE_VOID,      "void");
        RENDER_FLAG(spec->types, TYPE_CHAR,      "char");
        RENDER_FLAG(spec->types, TYPE_SHORT,     "short");
        RENDER_FLAG(spec->types, TYPE_INT,       "int");
        RENDER_FLAG(spec->types, TYPE_LONG,      "long");
        RENDER_FLAG(spec->types, TYPE_LONGLONG,  "long long");
        RENDER_FLAG(spec->types, TYPE_FLOAT,     "float");
        RENDER_FLAG(spec->types, TYPE_DOUBLE,    "double");
        RENDER_FLAG(spec->types, TYPE_SIGNED,    "signed");
        RENDER_FLAG(spec->types, TYPE_UNSIGNED,  "unsigned");
        RENDER_FLAG(spec->types, TYPE_BOOL,      "_Bool");
        RENDER_FLAG(spec->types, TYPE_COMPLEX,   "_Complex");
        RENDER_FLAG(spec->types, TYPE_IMAGINARY, "_Imaginary");
    }
    else if(spec->tdef_name) {
        if(first == false)
            putc('\n', stdout);
        render_property(depth + 1, "type specifier: %s [typedef]",
            spec->tdef_name);
    }

end:
    putc('\n', stdout);
}

static void render_ptr(
    const pointer_t *restrict ptr,
    int depth,
    buffer_t *restrict spans
) {
    if(ptr == NULL) goto end;

    render_property(depth, "!Ptr");
    putc('\n', stdout);

    int idx = 0;
    while(ptr != NULL) {
        render_indent(depth + 1);
        printf("[%d]: *", idx);

        bool first = true;
        RENDER_FLAG(ptr->quals, TYPE_QUAL_CONST,    "const");
        RENDER_FLAG(ptr->quals, TYPE_QUAL_RESTRICT, "restrict");
        RENDER_FLAG(ptr->quals, TYPE_QUAL_VOLATILE, "volatile");

        putc('\n', stdout);
        render_span(spans, ptr->span, depth + 2);

        ptr = ptr->next;
        if(ptr != NULL) putc('\n', stdout);
        idx++;
    }

end:
    return;
}

static void render_params(
    const parameter_t *restrict params,
    size_t nparams,
    int depth,
    buffer_t *restrict spans
) {
    if(nparams == 0 || params == NULL) goto end;

    render_property(depth, "params:");
    putc('\n', stdout);

    for(size_t i = 0; i < nparams; i++) {
        const parameter_t *p = params + i;

        render_indent(depth + 1);
        printf("[%d]: !Param", (int) i);
        if(p->name) printf(" '%s'\n", p->name);
        else fputs(" [abstract]\n", stdout);

        render_span(spans, p->span, depth + 2);

        if(p->kind == PARAM_KIND_VARIADIC) {
            putc('\n', stdout);
            render_property(depth + 2, "VARIADIC (...)\n");
            continue;
        }

        if(p->kind == PARAM_KIND_KR_IDENT) {
            if(i + 1 < nparams) putc('\n', stdout);
            continue;
        }

        putc('\n', stdout);
        render_decl_spec(&p->decl_spec, depth + 2, spans);
        putc('\n', stdout);
        render_declarator(p->declarator, depth + 2, spans);

        if(i + 1 < nparams) putc('\n', stdout);
    }

end:
    return;
}

static void render_direct_declarator(
    const direct_declarator_t *restrict dd,
    int depth,
    buffer_t *restrict spans
) {
    if(!dd || dd->kind == DD_KIND_NONE) goto end;

    fputs("!DirectDeclarator\n", stdout);
    render_span(spans, dd->span, depth + 1);
    putc('\n', stdout);
    render_property(depth + 1, "kind: ");

    switch(dd->kind) {
    case DD_KIND_EMPTY:
        fputs("empty [abstract]\n", stdout);
        break;

    case DD_KIND_IDENT:
        printf("identifier '%s'\n", dd->as.ident);
        break;

    case DD_KIND_PAREN:
        fputs("( <declarator> )\n", stdout);
        render_declarator(dd->as.paren, depth + 2, spans);
        break;

    case DD_KIND_ARRAY: {
        fputs("array\n", stdout);

        if(dd->as.array.quals != TYPE_QUAL_NONE) {
            render_property(depth + 2, "qualifiers: ");

            bool first = true;
            RENDER_FLAG(
                dd->as.array.quals,
                TYPE_QUAL_CONST,
                "const"
            );
            RENDER_FLAG(
                dd->as.array.quals,
                TYPE_QUAL_RESTRICT,
                "restrict"
            );
            RENDER_FLAG(
                dd->as.array.quals,
                TYPE_QUAL_VOLATILE,
                "volatile"
            );
            putc('\n', stdout);
        }

        render_property(depth + 2, "static: %s",
            dd->as.array.has_static ? "true" : "false");
        putc('\n', stdout);

        render_property(depth + 2, "vla: %s",
            dd->as.array.has_vla ? "true" : "false");
        putc('\n', stdout);

        if(dd->as.array.size) {
            render_property(depth + 2, "size: ");
            render_expr(dd->as.array.size, depth + 2, spans);
        }
        break;
    }

    case DD_KIND_FUNC: {
        fputs("function\n", stdout);

        render_property(depth + 2, "K&R: %s",
            dd->as.func.is_kr ? "true" : "false");
        putc('\n', stdout);

        render_property(depth + 2, "variadic: %s",
            dd->as.func.is_variadic ? "true" : "false");
        putc('\n', stdout);

        render_property(depth + 2, "nparams: %lu",
            (unsigned long) dd->as.func.nparams);
        putc('\n', stdout);

        const parameter_t *params =
            (const parameter_t *) dd->as.func.params;

        if(dd->as.func.nparams > 0 && params) {
            putc('\n', stdout);
            render_params(
                params,
                (size_t) dd->as.func.nparams,
                depth + 2,
                spans
            );
        }
        break;
    }

    default:
        fputs("unknown\n", stdout);
        break;
    }

    if(dd->base) {
        putc('\n', stdout);
        render_property(depth + 1, "base: ");
        render_direct_declarator(dd->base, depth + 1, spans);
    }

end:
    return;
}

static void render_declarator(
    const declarator_t *restrict decl,
    int depth,
    buffer_t *restrict spans
) {
    if(!decl) return;

    render_property(depth, "!Declarator");
    putc('\n', stdout);

    render_span(spans, decl->span, depth + 1);

    if(decl->ptr != NULL) {
        putc('\n', stdout);
        render_ptr(decl->ptr, depth + 1, spans);
    }

    if(decl->dd != NULL) {
        putc('\n', stdout);
        render_property(depth + 1, "");
        render_direct_declarator(decl->dd, depth + 1, spans);
    }
}

static void render_func_decl(
    const decl_t *restrict d,
    buffer_t *restrict spans
) {
    printf("!FuncDecl '%s'\n", get_name_from_dd(d->as.func.declarator->dd));
    render_span(spans, d->span, 1);
    putc('\n', stdout);
    render_property(1, "K&R: %s\n",
        d->as.func.declarator->dd->as.func.is_kr ? "true" : "false");

    if(!d->as.func.declarator->dd->as.func.is_kr) {
        putc('\n', stdout);
        render_decl_spec(&d->declspec, 1, spans);
    }

    if(d->as.func.declarator->ptr != NULL) {
        putc('\n', stdout);
        render_ptr(d->as.func.declarator->ptr, 1, spans);
    }

    const parameter_t *params = (const parameter_t *)
        d->as.func.declarator->dd->as.func.params;
    const size_t nparams = (size_t) d->as.func.declarator->dd->as.func.nparams;

    if(nparams != 0) {
        putc('\n', stdout);
        render_params(params, nparams, 1, spans);
    }

    if(d->as.func.declarator->dd->as.func.is_kr && d->n != 0) {
        putc('\n', stdout);
        render_property(1, "old_style_decl:");
        putc('\n', stdout);

        render_params(d->as.func.old_style_decl, (size_t) d->n, 1, spans);
    }

    putc('\n', stdout);
    render_property(1, "body: ");
    render_stmt(d->as.func.body, 2, spans);
}

static void render_init_decls_list(
    uint64_t n,
    init_declarator_t *decls,
    int depth,
    buffer_t *restrict spans
) {
    if(n == 0 || decls == NULL) return;

    putc('\n', stdout);
    render_property(depth, "init_decls: ");
    putc('\n', stdout);

    for(uint64_t i = 0; i < n; i++) {
        render_indent(depth + 1);
        init_declarator_t *init_decl = &decls[i];
        printf("[%zu]: !InitDeclarator '%s'\n", (size_t) i,
            get_name_from_dd(init_decl->declarator->dd));

        render_span(spans, init_decl->span, depth + 2);

        if(init_decl->declarator) {
            putc('\n', stdout);
            render_declarator(init_decl->declarator, depth + 2, spans);
        }

        if(init_decl->init.kind != INIT_KIND_NONE) {
            putc('\n', stdout);
            render_property(depth + 2, "initializer: ");
            render_initializer(&init_decl->init, depth + 2, spans);
        }
    }
}

static void render_var_decl(
    decl_t *restrict d,
    int depth,
    buffer_t *restrict spans
) {
    fputs("!VarDecl\n", stdout);
    render_span(spans, d->span, depth + 1);

    putc('\n', stdout);
    render_decl_spec(&d->declspec, depth + 1, spans);
    render_init_decls_list(d->n, d->as.init_decls, depth + 1, spans);
}

static void render_type_decl(
    decl_t *restrict d,
    int depth,
    buffer_t *restrict spans
) {
    fputs("!TypeDecl\n", stdout);
    render_span(spans, d->span, depth + 1);

    putc('\n', stdout);
    render_decl_spec(&d->declspec, depth + 1, spans);
    render_init_decls_list(d->n, d->as.init_decls, depth + 1, spans);
}

static void render_decl(
    decl_t *restrict d,
    int depth,
    buffer_t *restrict spans
) {
    switch(d->kind) {
    case DECL_KIND_FUNC:
        render_indent(depth);
        render_func_decl(d, spans);
        break;

    case DECL_KIND_OBJ:
        render_var_decl(d, depth, spans);
        break;

    case DECL_KIND_TYPE:
        render_type_decl(d, depth, spans);
        break;

    case DECL_KIND_EMPTY:
        render_indent(depth);
        puts("!EmptyDeclaration");
        break;

    default:
        render_indent(depth);
        printf("!%sDeclaration", depth == 0 ? "External" : "");
        break;
    }
}

/* Prints the complete translation unit AST. */
void ast_dump_mc_translation_unit(
    buffer_t *restrict decls,
    buffer_t *restrict spans
) {
    BUFFER_FOREACH(decls, decl_t, d) {
        render_decl(d, 0, spans);
        fputs("\n\n", stdout);
    }
}
