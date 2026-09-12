# MCC Parser Corpus (`tests/parser_corpus`)

## Purpose

Full-translation-unit parser stress tests, complementing the small
snippet unit tests under `tests/unit/parser/`. Each `.c` file here is
a complete translation unit fed through
`parse_mc_translation_unit()` by the runner
`tests/unit/parser/corpus.c`. The corpus optimizes for **grammar
coverage, failure localization, and maintainability**: files are
small (10–60 lines), grouped by language feature, and every file
carries a header comment stating its purpose, features, standard,
and provenance.

Runner contract:

* `valid/**/*.c` must parse with `STATUS_OK` (and no crash/hang).
* `invalid/**/*.c` must parse with `STATUS_PARSERR` (and no
  crash/hang).

Run: `ctest -R corpus` from `build/`, or
`./tests/unit/corpus` directly. Override the corpus location with
`MCC_CORPUS_DIR`.

## Layout

```text
tests/parser_corpus/
├── valid/
│   ├── declarations/   basic types, storage/qualifiers, multi-declarators, pointers+arrays
│   ├── expressions/    arithmetic, logical+bitwise, assignment+conditional, casts+sizeof
│   ├── statements/     loops, switch/case, goto+labels
│   ├── types/          builtin type inventory, qualifier placement
│   ├── initializers/   scalar+array, designated, nested
│   ├── structs_unions/ structs, unions, typedef+struct
│   ├── enums/          basic, explicit/expression values
│   ├── functions/      prototypes, definitions, variadic+K&R
│   └── mixed/          control flow, scopes+typedefs, comprehensive program, nesting stress
└── invalid/
    ├── declarations/   missing semicolon, bad declarator, bad initializer
    ├── expressions/    truncated expression, bad cast
    ├── statements/     bad if header, bad for header
    └── recovery/       recovery across declarations, recovery across functions
```

## C99 boundary

All corpus files are strict ISO C99:

* **Included C99 features:** `//`-free `/* */` comments, `inline`
  (via unit tests), `restrict`, `_Bool`, `_Complex`, `_Imaginary`,
  designated initializers, mixed declarations and code,
  `for (int i = 0; ...)` declarations, `long long`, trailing comma
  in enumerator lists, K&R definitions (accepted by the MCC grammar).
* **Excluded (never used as valid):** C11 (`_Static_assert`,
  `_Alignas`, anonymous structs/unions, `_Generic`, atomics), C23
  attributes/`nullptr`, GNU extensions (`typeof`, statement
  expressions, `__attribute__`, nested functions, vector extensions),
  MS extensions, binary literals.

## Classification

Every file was classified before inclusion; only the first two
classes live in this corpus:

| Class               | Meaning                                  | Location  |
|---------------------|------------------------------------------|-----------|
| C99-valid           | parses `STATUS_OK`, no diagnostics       | `valid/`  |
| C99-invalid         | parses `STATUS_PARSERR`, has diagnostics | `invalid/`|
| non-C99-extension   | excluded from this corpus                | —         |
| unsupported/irrelevant | excluded (preprocessing/runtime-only) | —         |

Reference compilers (GCC/Clang) were used only informally during
curation; the MCC parser verdict is authoritative here.

## Per-file table

### valid/declarations

| File | Features | Reason |
|------|----------|--------|
| `basic_types.c` | `char`…`long double`, `signed`/`unsigned`, `long long` | builtin specifier inventory |
| `storage_qualifiers.c` | `static`, `extern`, `typedef`, `const`, `volatile`, `auto`, `register` | storage class + qualifier placement |
| `multiple_declarators.c` | `int a,b,c`, per-declarator inits, `int *p, q`, arrays in list | init-declarator lists |
| `pointers_arrays.c` | `*`, `**`, `[N]`, `[N][M]`, array of pointers, string init | pointer/array declarators, no paren declarators |

### valid/expressions

| File | Features | Reason |
|------|----------|--------|
| `arithmetic.c` | `+ - * / % <<`, unary `+/-`, grouping | precedence: `*` over `+`, `+` over `<<` |
| `logical_bitwise.c` | `&& \|\| ! & \| ^ ~ << >>` | precedence boundaries (`&` over `==` family) |
| `assignment_conditional.c` | `= += -= *= /= %= <<= >>= &= ^=`, `?:` nested | right-assoc assignment/conditional (`\|=` absent: not in grammar) |
| `casts_sizeof.c` | `(int)/(double)/(long)` casts, `sizeof(type)`, `sizeof expr` | cast + sizeof prefix forms |

### valid/statements

| File | Features | Reason |
|------|----------|--------|
| `loops.c` | `while`, `do`-`while`, `for` expr + decl forms, `break`, `continue`, `i++` | iteration-statement coverage |
| `switch_case.c` | `switch`, `case`, `default`, `break`, return-in-arm | labeled + selection statements |
| `goto_labels.c` | `goto`, forward/backward labels | jump + labeled statements, no `else` |

### valid/types

| File | Features | Reason |
|------|----------|--------|
| `builtin_types.c` | all type specifiers incl. `_Bool`, `_Complex`, `_Imaginary`, `void *` | type-specifier inventory |
| `qualifiers.c` | `const`/`volatile`/`restrict` on objects and pointers | qualifier placement incl. `*const`, `*restrict` |

### valid/initializers

| File | Features | Reason |
|------|----------|--------|
| `scalar_array.c` | scalar, braced, string, partial, 2-D, trailing comma | initializer shapes |
| `designated.c` | `.field`, multi-field, mixed positional, `[i]`, `.f[i]` (fresh tag per decl) | C99 designators, one-decl define+init |
| `nested.c` | 2-D/3-D arrays, struct-with-array, nested struct | nested initializer lists |

### valid/structs_unions

| File | Features | Reason |
|------|----------|--------|
| `structs.c` | define+declare, nested struct, named bitfields, array/pointer/multi members | struct coverage, fresh tags |
| `unions.c` | define+declare, nested struct member, named bitfields, typedef alias | union coverage, fresh tags |
| `typedef_struct.c` | `typedef struct`, typedef-name use, array typedef | typedef + tag interaction |

### valid/enums

| File | Features | Reason |
|------|----------|--------|
| `basic.c` | enumerator lists, enum object, typedef of enum | enum definition + use |
| `values.c` | explicit values, value expressions, negative, trailing comma | enumerator forms |

### valid/functions

| File | Features | Reason |
|------|----------|--------|
| `prototypes.c` | varied params, `()` empty form, array param, `static`/`extern` | prototypes (never `(void)`) |
| `definitions.c` | bodies, locals, `while`, helper call | function definitions |
| `variadic_kr.c` | `...` prototypes, K&R definition, multi-arg call | variadic + old-style definitions |

### valid/mixed

| File | Features | Reason |
|------|----------|--------|
| `control_flow.c` | if-without-`else`, switch, while combined | statement interaction |
| `scopes_typedefs.c` | typedef across scopes, shadowing, local typedef | scope/typedef-name tracking |
| `comprehensive.c` | typedef + struct + enum + globals + loop + switch + call | realistic small program |
| `nesting_stress.c` | deep grouping, unary chains, 3-D init, nested blocks, 8-case switch, expr bitfield, enum back-reference, fn typedef, qualified params | scale/nesting limits |

### invalid/*

| File | Features | Reason |
|------|----------|--------|
| `declarations/missing_semicolon.c` | `int x int y;` | separator error, both names recovered |
| `declarations/bad_declarator.c` | `int = 3;` | missing declarator |
| `declarations/bad_initializer.c` | `int x = ;` | empty initializer |
| `expressions/truncated_expr.c` | `1 + ;` | dangling binary operator |
| `expressions/bad_cast.c` | `(int);` | cast missing operand |
| `statements/bad_if_header.c` | `if (a {` | unclosed header, no crash |
| `statements/bad_for_header.c` | `for (int i = ;` | empty init decl, no crash |
| `recovery/recover_decl.c` | `int x = ; int y; int z;` | `PARSERR`, y/z preserved |
| `recovery/recover_func.c` | `int = ;` + full function | `PARSERR`, function preserved |

## Provenance

All files in this directory are **original works authored for MCC**.
Public suites (**c-testsuite**, the **GCC C testsuite/torture**
collection, **CSmith**) were used only as **conceptual guidance**
for which language features deserve coverage. **No third-party code
was copied** into this corpus, so no external license encumbrance
applies (MCC's own `LICENSE` governs).

## Known-parser-limitation exclusions

The parser has documented bugs (see
`tests/unit/parser/regression_known_bugs.c`). Valid corpus files
deliberately avoid these constructs so the runner stays green;
each is covered by a regression test instead:

* **Parenthesized declarators segfault** (`(x)`, `(*x)`,
  `(*x)[N]`, `(*x)(...)`): no occurrences in `valid/`.
* **Any `else` segfaults**: `valid/` uses if-without-`else` only.
* **`(void)` parameter lists rejected**: `valid/` uses `()` or
  named parameters.
* **Same struct/union/enum tag twice in one TU rejected**
  (incl. forward declarations): every `valid/` file uses fresh
  tags, each defined-and-declared once, never re-mentioned.
* **Unnamed bitfield alone rejected**: only named bitfields
  (`name : width`) appear in `valid/`.
* **Brace-semicolon hang** (`{1, 2;`, `{;` unclosed): never
  present; all brace initializers are well-formed.
* **`|=` not in grammar**: absent from `valid/` by design.
* **Triple-pointer truncation** (`int ***x` parses with depth 2):
  `valid/` uses at most `**`.
* **Unnamed/abstract parameters rejected** (`int f(int);`,
  `typedef int F(int);`): all `valid/` prototypes and typedefs use
  named parameters only.
* **Trailing comma in parameter lists accepted** (`int f(int a,);`),
  **empty braces accepted** (`int x = {};`), **error tokens dropped
  with `STATUS_OK`** (`@`): none of these invalid inputs appear in
  `valid/`; they are covered by regression tests 17-20 instead.
* **Parenthesized abstract declarators segfault**
  (`sizeof(int (*)[10])`, `(int (*)(int))0`): no occurrences in
  `valid/`; covered by regression tests 22-23.

## Grammar coverage matrix (`grammar.txt` → corpus files)

| Production | Valid files | Invalid files |
|------------|-------------|---------------|
| translation-unit, external-declaration | all valid (each file is a TU) | `recovery/*` |
| declaration, init-declarator | `declarations/*`, `types/*` | `declarations/*`, `recovery/recover_decl.c` |
| storage-class-specifier | `declarations/storage_qualifiers.c`, `functions/prototypes.c` | — |
| type-qualifier | `declarations/storage_qualifiers.c`, `types/qualifiers.c` | — |
| type-specifier (builtins) | `types/builtin_types.c`, `declarations/basic_types.c` | — |
| declarator, pointer | `declarations/pointers_arrays.c`, `declarations/multiple_declarators.c` | `declarations/bad_declarator.c` |
| direct-declarator (array, function) | `declarations/pointers_arrays.c`, `functions/prototypes.c` | — |
| parameter-type, `...` | `functions/prototypes.c`, `functions/variadic_kr.c`, `mixed/nesting_stress.c` | — |
| function-definition (incl. K&R) | `functions/definitions.c`, `functions/variadic_kr.c`, `statements/*`, `mixed/*` | `recovery/recover_func.c` |
| compound-statement, block-item | `statements/*`, `functions/definitions.c`, `mixed/*` | `statements/*` |
| expression-statement | `statements/loops.c`, `mixed/*` | — |
| conditional-statement (`if`, `switch`) | `statements/switch_case.c`, `mixed/control_flow.c`, `mixed/comprehensive.c` | `statements/bad_if_header.c` |
| labeled-statement (`case`, `default`, label) | `statements/switch_case.c`, `statements/goto_labels.c`, `mixed/nesting_stress.c` | — |
| iteration-statement | `statements/loops.c`, `mixed/comprehensive.c` | `statements/bad_for_header.c` |
| jump-statement | `statements/switch_case.c`, `statements/goto_labels.c`, all function bodies | — |
| initializer, initializer-list | `initializers/*`, `structs_unions/*`, `mixed/nesting_stress.c` | `declarations/bad_initializer.c` |
| designation, designator | `initializers/designated.c` | — |
| assignment-expression, cond-expr | `expressions/assignment_conditional.c` | `expressions/truncated_expr.c` |
| logical/bitwise/equality/relational/shift/additive/multiplicative | `expressions/arithmetic.c`, `expressions/logical_bitwise.c` | — |
| cast-expression | `expressions/casts_sizeof.c` | `expressions/bad_cast.c` |
| unary-expression (`sizeof`, unary ops) | `expressions/casts_sizeof.c`, `expressions/arithmetic.c`, `statements/loops.c`, `mixed/nesting_stress.c` | — |
| postfix-expression (call, index) | `functions/definitions.c`, `functions/variadic_kr.c` | — |
| primary-expression (grouping) | `expressions/arithmetic.c`, `mixed/nesting_stress.c` | — |
| struct/union specifier, bitfields | `structs_unions/*`, `initializers/*`, `mixed/comprehensive.c` | — |
| enum-specifier, enumerators | `enums/*`, `mixed/comprehensive.c` | — |
| typedef-name use, scope nesting | `mixed/scopes_typedefs.c`, `structs_unions/typedef_struct.c`, `mixed/comprehensive.c` | — |
