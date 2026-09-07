#include <stdio.h>
#include <stdbool.h>
#include <stdarg.h>
#include "ast.h"


/* Helper to render flags, specially in declaration specifier. */
#define RENDER_FLAG(flags, flag, name)     \
    if((flags) & (flag)) {                 \
        if(!first) putc(' ', stdout);      \
        fputs((name), stdout);             \
        first = false;                     \
    }


/* Forward declarations. */
static void render_decl_spec(const decl_spec_t *restrict spec, int depth);
static void render_declarator(const declarator_t *restrict decl, int depth);
static void render_expr(const expr_t *restrict expr, int depth);
static void render_decl(decl_t *restrict d, int depth);


static void render_indent(int depth) {
    while(depth--)
        fputs("  ", stdout);
}

/* Renders `depth` levels of indentation, followed by the "- " list-item
   prefix and the formatted property text, e.g.
   render_property(2, "span: %d", 10) prints "    - span: 10\n". */
static void render_property(int depth, const char *restrict fmt, ...) {
    render_indent(depth);
    fputs("- ", stdout);

    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);

    putc('\n', stdout);
}

/* Designators, e.g. '.some_field' or '[0]' in a designated initializer.
   `desig` is a reversed linked list; rendered in the order encountered. */
static void render_designator(const designator_t *restrict desig, int depth) {
    int idx = 0;

    while(desig != NULL) {
        render_indent(depth);
        printf("[%d]: !Designator\n", idx);
        render_property(depth + 1, "span: %d", desig->span);

        switch(desig->kind) {
        case DESIG_KIND_INDEX:
            render_indent(depth + 1);
            fputs("- index: ", stdout);
            render_expr(desig->as.index, depth + 2);
            break;

        case DESIG_KIND_FIELD:
            render_property(depth + 1, "field: '%s'", desig->as.field);
            break;

        default:
            break;
        }

        desig = desig->next;
        idx++;
    }
}

static void render_designation(const designation_t *restrict desg, int depth) {
    render_indent(depth);
    fputs("- !Designation\n", stdout);
    render_property(depth + 1, "span: %d", desg->span);

    if(desg->designator) {
        render_indent(depth + 1);
        fputs("- designators:\n", stdout);
        render_designator(desg->designator, depth + 2);
    }
}

static void render_initializer(const initializer_t *restrict init, int depth) {
    if(init->kind == INIT_KIND_NONE) return;

    if(init->kind == INIT_KIND_EXPR) {
        render_indent(depth);
        fputs("- init: ", stdout);
        render_expr(init->as.expr, depth + 1);
        return;
    }

    render_indent(depth);
    fputs("- init: !InitList\n", stdout);
    render_property(depth + 1, "span: %u", init->span);
    render_property(depth + 1, "nitems: %u", init->nitems);

    if(init->nitems > 0 && init->as.items) {
        render_indent(depth + 1);
        fputs("- items:\n", stdout);

        for(unsigned int i = 0; i < init->nitems; i++) {
            init_item_t *item = &init->as.items[i];

            render_indent(depth + 2);
            printf("[%u]: !InitItem\n", i);
            render_property(depth + 3, "span: %d", item->span);

            if(item->designation) {
                render_indent(depth + 3);
                fputs("- designation:\n", stdout);
                render_designation(item->designation, depth + 4);
            }

            render_initializer(&item->init, depth + 3);
        }
    }
}

static const char *get_base_name(base_t base) {
    switch(base) {
    case BASE_HEX:     return "hex";
    case BASE_DECIMAL: return "decimal";
    case BASE_OCTAL:   return "octal";
    case BASE_BINARY:  return "binary";
    default:           return "none";
    }
}

static const char *get_float_suffix_name(float_suffix_t suffix) {
    switch(suffix) {
    case FLOAT_SUFFIX_F: return "f";
    case FLOAT_SUFFIX_L: return "l";
    default:             return "none";
    }
}

static const char *get_ch_prefix_name(unsigned int prefix) {
    switch(prefix) {
    case STRING_CH_PREFIX_WIDE: return "wide";
    default:                    return "none";
    }
}

static const char *get_unary_kind_name(unary_kind_t kind) {
    switch(kind) {
    case UNARY_KIND_ADDR:    return "&";
    case UNARY_KIND_DEREF:   return "*";
    case UNARY_KIND_POS:     return "+";
    case UNARY_KIND_NEG:     return "-";
    case UNARY_KIND_BITNOT:  return "~";
    case UNARY_KIND_LOGNOT:  return "!";
    case UNARY_KIND_PRE_INC: return "++";
    case UNARY_KIND_PRE_DEC: return "--";
    default:                 return "?";
    }
}

static const char *get_binary_kind_name(binary_kind_t kind) {
    switch(kind) {
    case BINARY_KIND_MUL:    return "*";
    case BINARY_KIND_DIV:    return "/";
    case BINARY_KIND_MOD:    return "%";
    case BINARY_KIND_ADD:    return "+";
    case BINARY_KIND_SUB:    return "-";
    case BINARY_KIND_SHL:    return "<<";
    case BINARY_KIND_SHR:    return ">>";
    case BINARY_KIND_LT:     return "<";
    case BINARY_KIND_LE:     return "<=";
    case BINARY_KIND_GT:     return ">";
    case BINARY_KIND_GE:     return ">=";
    case BINARY_KIND_EQ:     return "==";
    case BINARY_KIND_NE:     return "!=";
    case BINARY_KIND_BITAND: return "&";
    case BINARY_KIND_BITXOR: return "^";
    case BINARY_KIND_BITOR:  return "|";
    case BINARY_KIND_LOGAND: return "&&";
    case BINARY_KIND_LOGOR:  return "||";
    default:                 return "?";
    }
}

static const char *get_assign_kind_name(assign_kind_t kind) {
    switch(kind) {
    case ASSIGN_KIND_ASGN: return "=";
    case ASSIGN_KIND_ADD:  return "+=";
    case ASSIGN_KIND_SUB:  return "-=";
    case ASSIGN_KIND_MUL:  return "*=";
    case ASSIGN_KIND_DIV:  return "/=";
    case ASSIGN_KIND_MOD:  return "%=";
    case ASSIGN_KIND_SHL:  return "<<=";
    case ASSIGN_KIND_SHR:  return ">>=";
    case ASSIGN_KIND_AND:  return "&=";
    case ASSIGN_KIND_XOR:  return "^=";
    case ASSIGN_KIND_OR:   return "|=";
    default:               return "?";
    }
}

static void render_literal(const literal_t *restrict lit, int depth) {
    printf("!Literal\n");
    render_property(depth + 1, "span: %d", lit->span);

    switch(lit->kind) {
    case LITERAL_KIND_INT:
        render_property(depth + 1, "kind: int");
        render_property(depth + 1, "value: %llu",
            (unsigned long long) lit->as.integer.value);
        render_property(depth + 1, "base: %s",
            get_base_name(lit->as.integer.base));
        render_property(depth + 1, "unsigned: %s",
            lit->as.integer.is_unsigned ? "true" : "false");
        render_property(depth + 1, "long rank: %u", lit->as.integer.long_rank);
        if(lit->as.integer.overflow)
            render_property(depth + 1, "overflow: true");
        break;

    case LITERAL_KIND_FLOAT:
        render_property(depth + 1, "kind: float");
        render_property(depth + 1, "value: %Lg", lit->as.real.value);
        render_property(depth + 1, "suffix: %s",
            get_float_suffix_name(lit->as.real.suffix));
        if(lit->as.real.is_hex)
            render_property(depth + 1, "hex: true");
        break;

    case LITERAL_KIND_CHAR:
        render_property(depth + 1, "kind: char");
        render_property(depth + 1, "value: %u", lit->as.ch.value);
        render_property(depth + 1, "prefix: %s",
            get_ch_prefix_name(lit->as.ch.prefix));
        if(lit->as.ch.multi)
            render_property(depth + 1, "multi: true");
        if(lit->as.ch.malformed)
            render_property(depth + 1, "malformed: true");
        break;

    case LITERAL_KIND_STRING:
        render_property(depth + 1, "kind: string");
        render_property(depth + 1, "len: %zu", lit->as.str.len);
        render_property(depth + 1, "prefix: %s",
            get_ch_prefix_name(lit->as.str.prefix));
        if(lit->as.str.malformed)
            render_property(depth + 1, "malformed: true");
        break;

    default:
        break;
    }
}

static void render_type_name(const type_name_t *restrict tn, int depth) {
    printf("!TypeName\n");
    render_property(depth + 1, "span: %d", tn->span);
    putc('\n', stdout);
    render_decl_spec(&tn->spec, depth + 1);

    if(tn->abstract_declarator) {
        putc('\n', stdout);
        render_declarator(tn->abstract_declarator, depth + 1);
    }
}

static void render_expr(const expr_t *restrict expr, int depth) {
    if(!expr) return;

    switch(expr->kind) {
    case EXPR_KIND_IDENT:
        printf("!Ident '%s'\n", expr->as.ident);
        render_property(depth + 1, "span: %d", expr->span);
        break;

    case EXPR_KIND_LITERAL:
        render_literal(&expr->as.literal, depth);
        break;

    case EXPR_KIND_GROUP:
        printf("!GroupExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- inner: ", stdout);
        render_expr(expr->as.grouping.inner, depth + 2);
        break;

    case EXPR_KIND_COMPOUND_LITERAL:
        printf("!CompoundLiteral\n");
        render_property(depth + 1, "span: %d", expr->span);
        putc('\n', stdout);
        render_indent(depth + 1);
        fputs("- type: ", stdout);
        render_type_name(&expr->as.compound.type, depth + 2);
        putc('\n', stdout);
        render_initializer(&expr->as.compound.init, depth + 1);
        break;

    case EXPR_KIND_CALL:
        printf("!CallExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_property(depth + 1, "nargs: %u", (unsigned int) expr->n);
        render_indent(depth + 1);
        fputs("- callee: ", stdout);
        render_expr(expr->as.call.callee, depth + 2);

        if(expr->as.call.args) {
            render_indent(depth + 1);
            fputs("- args: ", stdout);
            render_expr(expr->as.call.args, depth + 2);
        }
        break;

    case EXPR_KIND_INDEX:
        printf("!IndexExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- buffer: ", stdout);
        render_expr(expr->as.index.buffer, depth + 2);
        render_indent(depth + 1);
        fputs("- index: ", stdout);
        render_expr(expr->as.index.idx, depth + 2);
        break;

    case EXPR_KIND_MEMBER:
        printf("!MemberExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_property(depth + 1, "field: '%s'", expr->as.member.field);
        render_property(depth + 1, "arrow: %s",
            expr->as.member.arrow ? "true" : "false");
        render_indent(depth + 1);
        fputs("- object: ", stdout);
        render_expr(expr->as.member.obj, depth + 2);
        break;

    case EXPR_KIND_POST_INC:
    case EXPR_KIND_POST_DEC:
        printf("!%sExpr\n", expr->kind == EXPR_KIND_POST_INC ? "PostInc" : "PostDec");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- operand: ", stdout);
        render_expr(expr->as.inner, depth + 2);
        break;

    case EXPR_KIND_UNARY:
        printf("!UnaryExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_property(depth + 1, "op: '%s'",
            get_unary_kind_name(expr->as.unary.kind));
        render_indent(depth + 1);
        fputs("- operand: ", stdout);
        render_expr(expr->as.unary.expr, depth + 2);
        break;

    case EXPR_KIND_SIZEOF_EXPR:
        printf("!SizeofExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- operand: ", stdout);
        render_expr(expr->as.inner, depth + 2);
        break;

    case EXPR_KIND_SIZEOF_TYPE:
        printf("!SizeofType\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- type: ", stdout);
        render_type_name(&expr->as.sizeof_type.type, depth + 2);
        break;

    case EXPR_KIND_CAST:
        printf("!CastExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- type: ", stdout);
        render_type_name(&expr->as.cast.type, depth + 2);
        render_indent(depth + 1);
        fputs("- operand: ", stdout);
        render_expr(expr->as.cast.expr, depth + 2);
        break;

    case EXPR_KIND_BINARY:
        printf("!BinaryExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_property(depth + 1, "op: '%s'",
            get_binary_kind_name(expr->as.binary.kind));
        render_indent(depth + 1);
        fputs("- lhs: ", stdout);
        render_expr(expr->as.binary.lhs, depth + 2);
        render_indent(depth + 1);
        fputs("- rhs: ", stdout);
        render_expr(expr->as.binary.rhs, depth + 2);
        break;

    case EXPR_KIND_COND:
        printf("!CondExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- cond: ", stdout);
        render_expr(expr->as.conditional.cond, depth + 2);
        render_indent(depth + 1);
        fputs("- then: ", stdout);
        render_expr(expr->as.conditional.then, depth + 2);
        render_indent(depth + 1);
        fputs("- otherwise: ", stdout);
        render_expr(expr->as.conditional.otherwise, depth + 2);
        break;

    case EXPR_KIND_ASSIGN:
        printf("!AssignExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_property(depth + 1, "op: '%s'",
            get_assign_kind_name(expr->as.assign.kind));
        render_indent(depth + 1);
        fputs("- lhs: ", stdout);
        render_expr(expr->as.assign.lhs, depth + 2);
        render_indent(depth + 1);
        fputs("- rhs: ", stdout);
        render_expr(expr->as.assign.rhs, depth + 2);
        break;

    case EXPR_KIND_COMMA:
        printf("!CommaExpr\n");
        render_property(depth + 1, "span: %d", expr->span);
        render_indent(depth + 1);
        fputs("- lhs: ", stdout);
        render_expr(expr->as.comma.lhs, depth + 2);
        render_indent(depth + 1);
        fputs("- rhs: ", stdout);
        render_expr(expr->as.comma.rhs, depth + 2);
        break;

    default:
        printf("!UnknownExpr\n");
        break;
    }
}

static void render_stmt(const stmt_t *restrict stmt, int depth) {
    if(!stmt) return;

    switch(stmt->kind) {
    case STMT_KIND_EMPTY:
        printf("!EmptyStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        break;

    case STMT_KIND_EXPR:
        printf("!ExprStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);

        if(stmt->as.expr) {
            render_indent(depth + 1);
            fputs("- expr: ", stdout);
            render_expr(stmt->as.expr, depth + 2);
        }
        break;

    case STMT_KIND_BLOCK: {
        size_t nblocks = stmt->as.block_stmt.nblocks;

        printf("!BlockStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_property(depth + 1, "nblocks: %zu", nblocks);

        if(nblocks > 0 && stmt->as.block_stmt.blocks) {
            render_indent(depth + 1);
            fputs("- items:\n", stdout);

            for(size_t i = 0; i < nblocks; i++) {
                block_item_t *item = &stmt->as.block_stmt.blocks[i];

                render_indent(depth + 2);
                printf("[%zu]: ", i);

                /* Declarations render themselves (own indent + header), so
                   they get a fresh line; statements continue inline like
                   any other embedded expr/stmt property. */
                if(item->kind == BLOCK_ITEM_KIND_DECL) {
                    putc('\n', stdout);
                    render_decl(&item->as.decl, depth + 3);
                } else {
                    render_stmt(&item->as.stmt, depth + 2);
                }
            }
        }
        break;
    }

    case STMT_KIND_LABEL:
        printf("!LabelStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_property(depth + 1, "name: '%s'", stmt->as.label.name);
        render_indent(depth + 1);
        fputs("- stmt: ", stdout);
        render_stmt(stmt->as.label.stmt, depth + 2);
        break;

    case STMT_KIND_CASE:
        printf("!CaseStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_indent(depth + 1);
        fputs("- expr: ", stdout);
        render_expr(stmt->as.case_stmt.expr, depth + 2);
        render_indent(depth + 1);
        fputs("- stmt: ", stdout);
        render_stmt(stmt->as.case_stmt.stmt, depth + 2);
        break;

    case STMT_KIND_DEFAULT:
        printf("!DefaultStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);

        if(stmt->as.default_stmt) {
            render_indent(depth + 1);
            fputs("- stmt: ", stdout);
            render_stmt(stmt->as.default_stmt, depth + 2);
        }
        break;

    case STMT_KIND_IF:
        printf("!IfStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_indent(depth + 1);
        fputs("- cond: ", stdout);
        render_expr(stmt->as.if_stmt.cond, depth + 2);
        render_indent(depth + 1);
        fputs("- then: ", stdout);
        render_stmt(stmt->as.if_stmt.then, depth + 2);

        if(stmt->as.if_stmt.else_then) {
            render_indent(depth + 1);
            fputs("- else: ", stdout);
            render_stmt(stmt->as.if_stmt.else_then, depth + 2);
        }
        break;

    case STMT_KIND_SWITCH:
        printf("!SwitchStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_indent(depth + 1);
        fputs("- cond: ", stdout);
        render_expr(stmt->as.switch_stmt.cond, depth + 2);
        render_indent(depth + 1);
        fputs("- body: ", stdout);
        render_stmt(stmt->as.switch_stmt.on, depth + 2);
        break;

    case STMT_KIND_WHILE:
        printf("!WhileStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_indent(depth + 1);
        fputs("- cond: ", stdout);
        render_expr(stmt->as.while_stmt.cond, depth + 2);
        render_indent(depth + 1);
        fputs("- body: ", stdout);
        render_stmt(stmt->as.while_stmt.loop, depth + 2);
        break;

    case STMT_KIND_DO_WHILE:
        printf("!DoWhileStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_indent(depth + 1);
        fputs("- body: ", stdout);
        render_stmt(stmt->as.do_while.loop, depth + 2);
        render_indent(depth + 1);
        fputs("- cond: ", stdout);
        render_expr(stmt->as.do_while.cond, depth + 2);
        break;

    case STMT_KIND_FOR:
        /* NOTE: stmt_t::as (ast.h) has no member for the for-loop's
           init/cond/post clauses yet, so only the span can be rendered. */
        printf("!ForStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        break;

    case STMT_KIND_GOTO:
        printf("!GotoStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        render_property(depth + 1, "label: '%s'", stmt->as.goto_stmt.label);
        break;

    case STMT_KIND_CONTINUE:
        printf("!ContinueStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        break;

    case STMT_KIND_BREAK:
        printf("!BreakStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);
        break;

    case STMT_KIND_RETURN:
        printf("!ReturnStmt\n");
        render_property(depth + 1, "span: %d", stmt->span);

        if(stmt->as.return_stmt.expr) {
            render_indent(depth + 1);
            fputs("- expr: ", stdout);
            render_expr(stmt->as.return_stmt.expr, depth + 2);
        }
        break;

    case STMT_KIND_INVALID:
    default:
        printf("!InvalidStmt\n");
        break;
    }
}

static inline const char *get_name_from_dd(
    const direct_declarator_t *restrict dd
) {
    const char *res = NULL;
    if(dd == NULL) goto out;

    switch(dd->kind) {
    case DD_KIND_ARRAY:
    case DD_KIND_FUNC:
        res = get_name_from_dd(dd->base);  /* dd chain */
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

static void render_tag_spec(const tag_spec_t *restrict tag, int depth) {
    if(tag->kind == TAG_KIND_NONE) goto end;


    if(tag->complete) {
        render_indent(depth);
        fputs("- !TagSpec\n", stdout);
    } else fputs("!TagSpec [type/opaque]", stdout);

    render_indent(depth + 1);
    printf("- span: %d\n", tag->span);

    render_indent(depth + 1);
    fputs("- type: ", stdout);
    switch(tag->kind) {
    case TAG_KIND_STRUCT: fputs("struct", stdout); break;
    case TAG_KIND_UNION:  fputs("union", stdout); break;
    case TAG_KIND_ENUM:   fputs("enum", stdout); break;
    default: break;
    }
    putc('\n', stdout);

    if(tag->has_name && tag->name) {
        render_indent(depth + 1);
        printf("- name: %s", tag->name);
    }

    putc('\n', stdout);
    if(tag->complete && tag->items != NULL) {
        render_indent(depth + 1);
        fputs("- items:\n", stdout);

        if(tag->kind == TAG_KIND_ENUM) {
            enum_item_t *items = (enum_item_t *)tag->items;
            for(unsigned int i = 0; i < tag->nitems; i++) {
                render_indent(depth + 2);
                printf("[%u]: !Enumerator\n", i);
                render_indent(depth + 3);
                printf("- name: '%s'\n", items[i].name);

                if(items[i].value) {
                    render_indent(depth + 3);
                    fputs("- value: ", stdout);
                    render_expr(items[i].value, depth + 4);
                }

                putc('\n', stdout);
            }

            goto end;
        }

        struct_union_field_t *fields = (struct_union_field_t *)tag->items;
        for(unsigned int i = 0; i < tag->nitems; i++) {
            render_indent(depth + 2);
            printf("[%u]: !Field\n", i);

            render_decl_spec(&fields[i].spec, depth + 3);

            if(fields[i].declarator) {
                putc('\n', stdout);
                render_declarator(fields[i].declarator, depth + 3);
            }

            if(fields[i].bit_width) {
                putc('\n', stdout);
                render_indent(depth + 3);
                fputs("- bitwidth:\n", stdout);
                render_expr(fields[i].bit_width, depth + 4);
            }
        }
    }

end:
    return;
}

static void render_decl_spec(const decl_spec_t *restrict spec, int depth) {
    render_indent(depth);
    fputs("- !DeclSpec\n", stdout);
    render_indent(depth + 1);
    printf("- span: %d\n", spec->span);

    if(spec->tag_spec.kind != TAG_KIND_NONE) {
        if(!spec->tag_spec.complete) {
            render_indent(depth + 1);
            fputs("- tag: ", stdout);
        }

        render_tag_spec(&spec->tag_spec, depth + 1);
        goto end;
    }

    bool first = true;
    if(spec->storage != STORAGE_CLASS_NONE) {
        render_indent(depth + 1);
        fputs("- storage class: ", stdout);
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

        render_indent(depth + 1);
        fputs("- type qualifier: ", stdout);
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_CONST,    "const");
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_RESTRICT, "restrict");
        RENDER_FLAG(spec->type_quals, TYPE_QUAL_VOLATILE, "volatile");
    }

    if(spec->func_spec != FUNC_SPEC_NONE) {
        if(first == false) {
            putc('\n', stdout);
            first = true;
        }

        render_indent(depth + 1);
        fputs("- function specifier: ", stdout);
        RENDER_FLAG(spec->func_spec, FUNC_SPEC_INLINE, "inline");
    }

    if(spec->types != TYPE_NONE) {
        if(first == false) {
            putc('\n', stdout);
            first = true;
        }

        render_indent(depth + 1);
        fputs("- type specifier: ", stdout);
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
        render_indent(depth + 1);
        printf("- type specifier: %s [typedef]", spec->tdef_name);
    }

end:
    putc('\n', stdout);
}

static void render_ptr(const pointer_t *restrict ptr, int depth) {
    if(ptr == NULL) goto end;

    render_indent(depth);
    fputs("- !Ptr\n", stdout);
    render_indent(depth + 1);
    printf("- span: %d\n\n", ptr->span);

    int idx = 0;
    while(ptr != NULL) {

        render_indent(depth + 1);
        printf("[%d]: *", idx);

        bool first = true;
        RENDER_FLAG(ptr->quals, TYPE_QUAL_CONST,    "const");
        RENDER_FLAG(ptr->quals, TYPE_QUAL_RESTRICT, "restrict");
        RENDER_FLAG(ptr->quals, TYPE_QUAL_VOLATILE, "volatile");

        putc('\n', stdout);
        ptr = ptr->next;
        idx++;
    }

end:
    return;
}

static void render_direct_declarator(
    const direct_declarator_t *restrict dd,
    int depth
) {
    if(!dd || dd->kind == DD_KIND_NONE) goto end;

    printf("!DirectDeclarator\n");

    render_indent(depth + 1);
    printf("- span: %d\n", dd->span);
    render_indent(depth + 1);
    printf("- kind: ");

    switch(dd->kind) {
    case DD_KIND_EMPTY:
        printf("empty [abstract]\n");
        break;

    case DD_KIND_IDENT:
        printf("identifier '%s'\n", dd->as.ident);
        break;

    case DD_KIND_PAREN:
        printf("( <declarator> )\n");
        render_declarator(dd->as.paren, depth + 2);
        break;

    case DD_KIND_ARRAY: {
        printf("array\n");

        if(dd->as.array.quals != TYPE_QUAL_NONE) {
            render_indent(depth + 2);
            printf("- qualifiers:");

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
        }

        render_indent(depth + 2);
        printf("- static: %s\n",
            dd->as.array.has_static ? "true" : "false");

        render_indent(depth + 2);
        printf("- vla: %s\n",
            dd->as.array.has_vla ? "true" : "false");

        if(dd->as.array.size) {
            render_indent(depth + 2);
            printf("- size: ");
            render_expr(dd->as.array.size, depth);
        }
        break;
    }

    default:
        printf("unknown\n");
        break;
    }

    if(dd->base) {
        render_indent(depth + 1);
        printf("  base:\n");
        render_direct_declarator(dd->base, depth + 2);
    }

end:
    return;
}

static void render_declarator(const declarator_t *restrict decl, int depth) {
    if(!decl) return;

    render_indent(depth);
    printf("- !Declarator\n");

    render_indent(depth + 1);
    printf("  span: %d\n", decl->span);

    if(decl->ptr != NULL) {
        putc('\n', stdout);
        render_ptr(decl->ptr, depth + 1);
    }

    if(decl->dd != NULL) {
        putc('\n', stdout);
        render_indent(depth + 1);
        fputs("- ", stdout);
        render_direct_declarator(decl->dd, depth + 1);
    }
}

static void render_func_decl(const decl_t *restrict d) {
    fputs("!FuncDecl\n", stdout);
    render_indent(1);
    printf("- span: %d\n", d->span);
    render_indent(1);
    printf("- name: '%s'\n", get_name_from_dd(d->as.func.declarator->dd));
    render_indent(1);
    printf("- K&R: %s\n",
        d->as.func.declarator->dd->as.func.is_kr ? "true" : "false");
    putc('\n', stdout);

    render_decl_spec(&d->declspec, 1);

    if(d->as.func.declarator->ptr != NULL) {
        putc('\n', stdout);
        render_ptr(d->as.func.declarator->ptr, 1);
    }

    const parameter_t *params = d->as.func.declarator->dd->as.func.params;
    const size_t nparams = (size_t) d->as.func.declarator->dd->as.func.nparams;

    if(nparams != 0) {
        putc('\n', stdout);
        render_indent(1);
        fputs("- params:\n", stdout);
    }

    for(size_t i = 0; i < nparams; i++) {
        const parameter_t *p = params + i;

        render_indent(2);
        printf("[%d]: !Param\n", (int) i);

        render_indent(3);
        printf("- span: %d\n", p->span);
        render_indent(3);
        if(p->kind == PARAM_KIND_VARIADIC) {
            fputs("- VARIADIC (...)\n", stdout);
            continue;
        }

        printf("- name: '%s'\n", (p->name == NULL) ? "<null>" : p->name);
        putc('\n', stdout);
        render_decl_spec(&p->decl_spec, 3);
        putc('\n', stdout);
        render_declarator(p->declarator, 3);

        putc('\n', stdout);
    }

    render_indent(1);
    fputs("- body: ", stdout);
    render_stmt(d->as.func.body, 2);
}

/* Renders the `init_decls` list shared by object and typedef/tag
   declarations (DECL_KIND_OBJ / DECL_KIND_TYPE both use `as.init_decls`). */
static void render_init_decls_list(
    uint64_t n,
    init_declarator_t *decls,
    int depth
) {
    if(n == 0 || decls == NULL) return;

    putc('\n', stdout);
    render_indent(depth);
    fputs("- init_decls:\n", stdout);

    for(uint64_t i = 0; i < n; i++) {
        render_indent(depth + 1);
        printf("[%d]: !InitDeclarator\n", (int) i);
        init_declarator_t *init_decl = &decls[i];

        render_property(depth + 2, "span: %d", init_decl->span);

        if(init_decl->declarator) {
            putc('\n', stdout);
            render_declarator(init_decl->declarator, depth + 2);
        }

        if(init_decl->init.kind != INIT_KIND_NONE) {
            putc('\n', stdout);
            render_initializer(&init_decl->init, depth + 2);
        }
    }
}

static void render_var_decl(decl_t *restrict d, int depth) {
    render_indent(depth);
    fputs("!VarDecl\n", stdout);
    render_property(depth + 1, "span: %d", d->span);
    putc('\n', stdout);

    render_decl_spec(&d->declspec, depth + 1);
    render_init_decls_list(d->n, d->as.init_decls, depth + 1);
}

static void render_type_decl(decl_t *restrict d, int depth) {
    render_indent(depth);
    fputs("!TypeDecl\n", stdout);
    render_property(depth + 1, "span: %d", d->span);
    putc('\n', stdout);

    render_decl_spec(&d->declspec, depth + 1);
    render_init_decls_list(d->n, d->as.init_decls, depth + 1);
}

static void render_decl(decl_t *restrict d, int depth) {
    render_indent(depth);
    switch(d->kind) {
    case DECL_KIND_FUNC:
        render_func_decl(d);
        break;

    case DECL_KIND_OBJ:
        render_var_decl(d, depth);
        break;

    case DECL_KIND_TYPE:
        render_type_decl(d, depth);
        break;

    default:
        printf("!%sDeclaration", depth == 0 ? "External" : "");
    }
}


/* Prints an entire translation unit AST. */
void ast_dump_mc_translation_unit(buffer_t *restrict decls) {
    BUFFER_FOREACH(decls, decl_t, d) {
        render_decl(d, 0);
        fputs("\n\n", stdout);
    }
}
