# Parser tests (`tests/unit/parser/`)

## Strategy

- One TU per test, strict C99 (`STD_C99` forced in the fixture).
  Everything goes through the public API `parse_mc_translation_unit()`.
- Each test asserts status (`STATUS_OK` / `STATUS_PARSERR`),
  diagnostics (absent / present), and AST shape (kinds, then fields).
- Green suites pin correct C99 behavior. The only red suite is
  `regression.c`: known parser bugs asserted as *correct* behavior,
  so each flips green when its bug is fixed, with no test edits.
- No snapshots, golden files, or test-only printers: hand-written
  structural asserts, so a failure points at the exact node/field.
- The AST is not checked by ast printer string matching, instead the possible memory structure is walked through. 

## Layout

- `parser_common.h` : fixture plus helpers (parse, status/diag/decl
  accessors, declarator/pointer/expression/statement walkers).
- Feature files, one per grammar area: `translation_unit`,
  `declarations`, `declarators`, `expressions`, `precedence`,
  `statements` (+`_edge`), `functions`, `params`, `types` (+`_edge`),
  `aggregates_edge`, `initializers`, `structs_unions`, `enums`,
  `typedefs_scopes`, `diagnostics`, `recovery`, `spans`.
- `stress.c`: scale/nesting limits (depths, counts, large TUs).
- `edge_inputs.c`: language-boundary inputs (error tokens, stray
  `;`, `#` lines, empty aggregate bodies).
- `regression.c`: honest-red bug tests. Crash/hang inputs parse in
  a forked child (POSIX-only) with a 5 second timeout; the parent records
  `completed` / `crashed` / `hung`.
- `corpus.c`: runner over `tests/parser_corpus/` (below).

## Corpus (`tests/parser_corpus/`)
_planing to make a big corpus soon... Confusius_
- `valid/**/*.c` must parse `STATUS_OK`; `invalid/**/*.c` must parse
  `STATUS_PARSERR`. No crashes/hangs. Run: `ctest -R corpus`.
  Override location: `MCC_CORPUS_DIR`.
- Strict C99 only; all files are original works authored for MCC.
- Later when we move to C\<later versions\> I plan to make directories where we'll be testing additive features of them.
- `valid/` deliberately avoids known-bug constructs (full list in
  the `regression.c` header); each is covered by a regression test.
- Layout: `valid/{declarations,expressions,statements,types,
  initializers,structs_unions,enums,functions,mixed}`,
  `invalid/{declarations,expressions,statements,recovery}`.

## Conventions

- Fresh fixture per test, always released (ASAN/LSAN clean).
- Fresh tags and typedef names per test (tag reuse is a known bug).
- Prototypes are `DECL_KIND_OBJ` (declarator under `init_decls[0]`);
  only `{`-bodies are `DECL_KIND_FUNC`.
- Typedefs and bare tag definitions are `DECL_KIND_TYPE`
  (`type_decl_candidacy` rule); uses stay `OBJ`.
- Assert only probed behavior. Parser fix proposals live in
  `suggestions.md` at the repo root.

## Known limits

- Fork guards don't build on MSVC/`_WIN32`.
- For-loop tests assert the desugar shape (`FOR→[init, WHILE]`,
  inner `[body, step]`); they churn if the lowering changes.
- No coverage gating and no compiler differential oracle (yet).
