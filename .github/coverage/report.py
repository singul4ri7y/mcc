"""Build the Actions summary and a bounded payload for the PR comment."""
from bisect import bisect_right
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


def ratio(hits, total):
    return hits / total if total else None


def cell(pair):
    hits, total = pair
    if not total:
        return "—"
    missed = total - hits
    if not missed:
        return "100.00%"
    return f"{100 * hits / total:.2f}% ({missed:,} miss)"


def change(current, base):
    hits, total = current
    old, size = base
    if not total or not size:
        return None
    return round(100 * (hits * size - old * total) / (total * size), 2) or 0.0


def delta_badge(diff):
    if diff is None:
        return "—"
    icon = "🔴" if diff < 0 else ("🟢" if diff > 0 else "⚪")
    return f"{icon} {diff:+.2f} pp"


def file_risk(metrics):
    """Classify a file by execution coverage and branch completeness."""
    lines_hits, lines_total = metrics["lines"]
    br_hits, br_total = metrics["branches"]
    if lines_hits == 0:
        return 3, "⚪"
    line_rate = ratio(lines_hits, lines_total) or 0.0
    br_rate = ratio(br_hits, br_total)
    if line_rate < 0.50 or (br_rate is not None and br_rate < 0.50):
        return 0, "🔴"
    if line_rate < 0.85 or (br_rate is not None and br_rate < 0.80):
        return 1, "🟡"
    return 2, "🟢"


MAX_FILES, MAX_LINES = 20, 50
MAX_FUNC_ROWS, MAX_FUNC_LINES = 40, 8


def safe_path(path):
    return (isinstance(path, str) and bool(re.fullmatch(r"[A-Za-z0-9_./-]{1,200}", path))
            and not path.startswith("/") and ".." not in path.split("/") and path != ".")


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
    rows = ["## Code coverage", "", "| Metric | Base | Current | Change | Missed |",
            "| --- | ---: | ---: | ---: | ---: |"]
    for key in METRICS:
        hits, total = current[key]
        missed = f"{total - hits:,} / {total:,}" if total else "—"
        rows.append(
            f"| {key.title()} | {percent(base[key])} | {percent(current[key])} "
            f"| {delta_badge(change(current[key], base[key]))} | {missed} |"
        )
    if patch[1]:
        missed = patch[1] - patch[0]
        icon = "🟢" if not missed else ("🟡" if patch[0] * 2 >= patch[1] else "🔴")
        suffix = f" — {missed:,} missed" if missed else ""
        rows.append(f"\n{icon} **Patch coverage** {percent(patch)} ({patch[0]}/{patch[1]} executable lines{suffix})")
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


def _finalize_record(path, fn_lines, fn_hits, branches, functions_by_file):
    if not path or not fn_lines:
        return
    ordered = sorted(fn_lines)
    starts = [start for start, _ in ordered]
    br_total = [0] * len(ordered)
    br_hits = [0] * len(ordered)
    missed_lines = [set() for _ in ordered]
    for br_line, count in branches:
        idx = bisect_right(starts, br_line) - 1
        if idx >= 0:
            br_total[idx] += 1
            if count:
                br_hits[idx] += 1
            else:
                missed_lines[idx].add(br_line)
    base_name = os.path.basename(path) + ":"
    entries = []
    for idx, (start, raw_name) in enumerate(ordered):
        name = raw_name[len(base_name):] if raw_name.startswith(base_name) else raw_name
        entries.append(dict(
            path=path, line=start, name=name, calls=fn_hits.get(raw_name, 0),
            branches=[br_hits[idx], br_total[idx]], missed_lines=sorted(missed_lines[idx]),
        ))
    functions_by_file[path] = entries


def parse_lcov(root, lcov, changed=None):
    """Collect patch coverage and per-function call/branch stats from lcov.info."""
    changed = changed or {}
    hits = total = 0
    missing = {}
    functions_by_file = {}
    path = None
    lines = set()
    fn_lines, fn_hits, branches = [], {}, []

    for line in lcov:
        line = line.strip()
        if line.startswith("SF:"):
            _finalize_record(path, fn_lines, fn_hits, branches, functions_by_file)
            path = os.path.relpath(line[3:].strip(), root)
            lines = changed.get(path, set())
            fn_lines, fn_hits, branches = [], {}, []
        elif line.startswith("FN:"):
            start, name = line[3:].split(",", 1)
            fn_lines.append((int(start), name))
        elif line.startswith("FNDA:"):
            count, name = line[5:].split(",", 1)
            fn_hits[name] = fn_hits.get(name, 0) + int(count)
        elif line.startswith("DA:"):
            number, count = map(int, line[3:].split(",")[:2])
            if number in lines:
                total += 1
                if count:
                    hits += 1
                else:
                    missing.setdefault(path, []).append(number)
        elif line.startswith("BRDA:"):
            parts = line[5:].split(",")
            br_line = int(parts[0])
            count = 0 if parts[3] == "-" else int(parts[3])
            branches.append((br_line, count))
        elif line == "end_of_record":
            _finalize_record(path, fn_lines, fn_hits, branches, functions_by_file)
            path = None
            lines = set()
            fn_lines, fn_hits, branches = [], {}, []

    _finalize_record(path, fn_lines, fn_hits, branches, functions_by_file)
    return [hits, total], missing, functions_by_file


def patch_counts(root, diff, lcov):
    patch, missing, _ = parse_lcov(root, lcov, added_lines(diff))
    return patch, missing


def format_lines(numbers):
    if not numbers:
        return "—"
    shown = ", ".join(map(str, numbers[:MAX_FUNC_LINES]))
    if len(numbers) > MAX_FUNC_LINES:
        shown += f" (+{len(numbers) - MAX_FUNC_LINES} more)"
    return shown


def function_report(functions_by_file, changed):
    """List untested or partially-branched functions in changed or active files."""
    risky = []
    for path, entries in functions_by_file.items():
        if path not in changed and not any(entry["calls"] > 0 for entry in entries):
            continue
        for entry in entries:
            br_hits, br_total = entry["branches"]
            br_missed = br_total - br_hits
            if entry["calls"] == 0 or br_missed > 0:
                risky.append((path not in changed, -br_missed, entry["calls"] > 0, path, entry["line"], entry))
    if not risky:
        return ""
    risky.sort(key=lambda r: r[:-1])
    rows = [
        "\n### Untested & partially-branched functions",
        "\nFunctions in PR-changed or partially covered files with `0` calls or missed branches:\n",
        "| Risk | Function | Location | Calls | Branches | Missed branch lines |",
        "| --- | --- | --- | ---: | ---: | --- |",
    ]
    for _, _, _, path, _, entry in risky[:MAX_FUNC_ROWS]:
        br_hits, br_total = entry["branches"]
        badge = "🔴 Untested" if entry["calls"] == 0 else "🟡 Partial"
        br_text = f"{br_hits}/{br_total} ({percent(entry['branches'])})" if br_total else "—"
        rows.append(
            f"| {badge} | `{entry['name']}` | `{path}:{entry['line']}` | {entry['calls']:,} "
            f"| {br_text} | {format_lines(entry['missed_lines'])} |"
        )
    if len(risky) > MAX_FUNC_ROWS:
        rows.append(f"\nShowing top {MAX_FUNC_ROWS} of {len(risky)} risky functions.")
    return "\n".join(rows)


def file_report(files, root, changed):
    rows_data = []
    for file in files:
        path = os.path.relpath(file["filename"], root)
        metrics = counts(file["summary"])
        if not any(total for _, total in metrics.values()):
            continue
        tier, badge = file_risk(metrics)
        br_missed = metrics["branches"][1] - metrics["branches"][0]
        ln_missed = metrics["lines"][1] - metrics["lines"][0]
        rows_data.append((path not in changed, tier, -br_missed, -ln_missed, path, badge, metrics))
    rows_data.sort(key=lambda r: r[:-2])
    rows = [
        "\n### File coverage by risk",
        "\n`🔴` active `<50%` lines or branches · `🟡` active `<85%` lines or `<80%` branches · `🟢` well-covered · `⚪` `0%` untested\n",
        "| Risk | File | Lines | Functions | Branches | Regions |",
        "| :---: | --- | ---: | ---: | ---: | ---: |",
    ]
    for _, _, _, _, path, badge, metrics in rows_data:
        label = f"`{path}`" + (" *(changed)*" if path in changed else "")
        values = " | ".join(map(cell, metrics.values()))
        rows.append(f"| {badge} | {label} | {values} |")
    return "\n".join(rows)


def load_report(path):
    return json.loads(path.read_text())["data"][0]


def main():
    root = Path("current").resolve()
    data = load_report(root / "build-cov/coverage.json")
    current = counts(data["totals"])
    base = {key: [0, 0] for key in METRICS}
    patch, missing, changed, functions_by_file = [0, 0], {}, {}, {}
    is_pr = os.environ.get("GITHUB_EVENT_NAME") == "pull_request"

    if is_pr:
        pr = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())["pull_request"]
        diff = subprocess.check_output(
            ["git", "-c", "core.quotePath=false", "diff", "--no-color", "-U0", "HEAD^1", "HEAD"],
            cwd=root, text=True, errors="replace")
        changed = added_lines(diff)
        baseline = Path("baseline.json")
        if baseline.is_file():
            base = counts(load_report(baseline)["totals"])
        else:
            print("Base measurement failed. Coverage changes are unavailable.\n")

    lcov_path = root / "build-cov/lcov.info"
    if lcov_path.is_file():
        with lcov_path.open() as lines:
            patch, missing, functions_by_file = parse_lcov(root, lines, changed)

    if is_pr:
        payload = dict(number=pr["number"], current=current, base=base, patch=patch,
                       missing=preview(missing), current_failed=os.environ["CURRENT_OUTCOME"] == "failure")
        Path("metrics.json").write_text(json.dumps(payload))

    print(table(current, base, patch))
    print(details(missing, patch[1] - patch[0]))
    print(file_report(data["files"], root, changed))
    if fn_section := function_report(functions_by_file, changed):
        print(fn_section)


if __name__ == "__main__":
    main()
