# mcc
Material C compiler (C99)

## Test coverage

GitHub Actions measures LLVM coverage on PRs targeting `main` and pushes to `main`,
skipping documentation-only changes. Open the Coverage run for the per-file
summary, uncovered changed lines and downloadable HTML report.

PRs from `tests/` branches always get a report when coverage data is available.
Other PRs get a comment if line, function, branch or region coverage drops,
or if any changed executable line goes untested. Later runs update that comment.
Coverage percentages are informational. Test failures still fail the job.

The comparison uses GitHub's proposed merge and its first parent. A failed
base measurement leaves the comparison blank and preserves the PR result.
Comments show up to 50 uncovered lines per file across 20 files. The Actions
summary contains the full list.

The comment workflow runs from the default branch after the reporting workflow
finishes. It requires no external coverage service or repository secret.

Patch coverage counts added or modified lines mapped by LLVM in the unit-test
binaries. It excludes test drivers, generated keywords, vendored code and
`src/main.c`, which is not linked into the tests.

For a local report on Linux with matching Clang and LLVM versions, run
`bash .github/coverage/collect.sh current` in a clean checkout and open
`build-cov/html/index.html`.
