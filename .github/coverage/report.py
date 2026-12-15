"""Build the Actions summary and a bounded payload for the PR comment."""
import json
import os
import re
import subprocess
from pathlib import Path

METRICS = ("lines", "functions", "branches", "regions")


def counts(summary):
    return {key: [summary[key]["covered"], summary[key]["count"]] for key in METRICS}


def percent(pair):
    hits, total = pair
    return f"{100 * hits / total:.2f}%" if total else "—"


def change(current, base):
    hits, total = current
    old, size = base
    if not total or not size:
        return None
    return round(100 * (hits * size - old * total) / (total * size), 2) or 0.0


MAX_FILES, MAX_LINES = 20, 50


def safe_path(path):
    return (re.fullmatch(r"[A-Za-z0-9_./-]{1,200}", path)
            and not path.startswith("/") and ".." not in path)


def preview(missing):
    paths = sorted(path for path in missing if safe_path(path))
    return {path: missing[path][:MAX_LINES] for path in paths[:MAX_FILES]}


def details(missing, missed):
    if not missed:
        return ""
    rows = ["", "<details><summary>Uncovered changed lines</summary>", ""]
    for path, numbers in sorted(missing.items()):
        rows.append(f"- `{path}` — {', '.join(map(str, numbers))}")
    if sum(map(len, missing.values())) < missed:
        rows.append("\n… See the run summary for the full list.")
    return "\n".join([*rows, "", "</details>"])


def table(current, base, patch):
    rows = ["## Code coverage", "", "| Metric | Base | Current | Change |",
            "| --- | ---: | ---: | ---: |"]
    for key in METRICS:
        diff = change(current[key], base[key])
        delta = f"{diff:+.2f} pp" if diff is not None else "—"
        rows.append(f"| {key.title()} | {percent(base[key])} | {percent(current[key])} | {delta} |")
    if patch[1]:
        rows.append(f"\n**Patch coverage** {percent(patch)} ({patch[0]}/{patch[1]} executable lines)")
    return "\n".join(rows)


def added_lines(diff):
    changed = {}
    path = None
    for line in diff.splitlines():
        if line.startswith("diff --git "):
            path = None
        elif line.startswith("+++ b/") and path is None:
            path = line[6:].rstrip("\t")
        elif path and (match := re.match(r"@@ -[0-9,]+ \+(\d+)(?:,(\d+))? @@", line)):
            start, length = map(int, match.groups("1"))
            changed.setdefault(path, set()).update(range(start, start + length))
    return changed


def patch_counts(root, diff, lcov):
    changed = added_lines(diff)
    hits = total = 0
    missing = {}
    for line in lcov:
        if line.startswith("SF:"):
            path = os.path.relpath(line[3:].strip(), root)
            lines = changed.get(path, set())
        elif line.startswith("DA:"):
            number, count = map(int, line[3:].split(",")[:2])
            if number in lines:
                total += 1
                if count:
                    hits += 1
                else:
                    missing.setdefault(path, []).append(number)
    return [hits, total], missing


def load_report(path):
    return json.loads(path.read_text())["data"][0]


def main():
    root = Path("current").resolve()
    data = load_report(root / "build-cov/coverage.json")
    current = counts(data["totals"])
    base = {key: [0, 0] for key in METRICS}
    patch, missing = [0, 0], {}
    if os.environ["GITHUB_EVENT_NAME"] == "pull_request":
        pr = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())["pull_request"]
        diff = subprocess.check_output(
            ["git", "-c", "core.quotePath=false", "diff", "--no-color", "-U0", "HEAD^1", "HEAD"],
            cwd=root, text=True, errors="replace")
        with (root / "build-cov/lcov.info").open() as lines:
            patch, missing = patch_counts(root, diff, lines)
        baseline = Path("baseline.json")
        if baseline.is_file():
            base = counts(load_report(baseline)["totals"])
        else:
            print("Base measurement failed. Coverage changes are unavailable.\n")
        payload = dict(number=pr["number"], current=current, base=base, patch=patch,
                       missing=preview(missing), current_failed=os.environ["CURRENT_OUTCOME"] == "failure")
        Path("metrics.json").write_text(json.dumps(payload))

    print(table(current, base, patch))
    print(details(missing, patch[1] - patch[0]))
    print("\n| File | Lines | Functions | Branches | Regions |\n| --- | ---: | ---: | ---: | ---: |")
    for file in data["files"]:
        path = os.path.relpath(file["filename"], root)
        metrics = counts(file["summary"])
        if not any(total for hits, total in metrics.values()):
            continue
        values = " | ".join(map(percent, metrics.values()))
        print(f"| `{path}` | {values} |")


if __name__ == "__main__":
    main()
