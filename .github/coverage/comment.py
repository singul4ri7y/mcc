"""Publish only validated coverage data from the matching PR run, never artifact Markdown."""
import io
import json
import os
import subprocess
import zipfile
from pathlib import Path

from report import MAX_FILES, MAX_LINES, METRICS, change, details, safe_path, table

MARKER = "<!-- mcc-llvm-coverage -->"


def api(path, *args):
    return json.loads(subprocess.check_output(["gh", "api", f"repos/{{owner}}/{{repo}}/{path}", *args]))


def read_metrics(run):
    name = f"coverage-metrics-{run['run_attempt']}"
    artifacts = api(f"actions/runs/{run['id']}/artifacts?name={name}")["artifacts"]
    if not artifacts:
        print("No metrics available for this run attempt.")
        return None
    artifact, = artifacts
    if artifact["size_in_bytes"] > 32768:
        raise ValueError("Oversized coverage artifact")
    raw = subprocess.check_output(["gh", "api", f"repos/{{owner}}/{{repo}}/actions/artifacts/{artifact['id']}/zip"])
    with zipfile.ZipFile(io.BytesIO(raw)) as archive:
        with archive.open("metrics.json") as stream:
            raw = stream.read(16385)
            if len(raw) > 16384:
                raise ValueError("Oversized coverage data")
            return json.loads(raw)


def validate(pair):
    hits, total = pair
    if type(hits) is not int or type(total) is not int or not 0 <= hits <= total <= 10**9:
        raise ValueError("Invalid coverage counts")


def should_comment(branch, current, base, patch):
    if branch.startswith("tests/") or patch[0] < patch[1]:
        return True
    return any((change(current[key], base[key]) or 0) < 0 for key in METRICS)


def validate_missing(missing, missed):
    if not isinstance(missing, dict) or len(missing) > MAX_FILES:
        raise ValueError("Invalid file list")
    for path, numbers in missing.items():
        if (not safe_path(path) or not isinstance(numbers, list) or not 1 <= len(numbers) <= MAX_LINES
                or any(type(n) is not int or not 1 <= n <= 10**7 for n in numbers)):
            raise ValueError("Invalid uncovered lines")
    if sum(map(len, missing.values())) > missed:
        raise ValueError("More uncovered lines than reported")


def publish(run, data):
    number = data["number"]
    if type(number) is not int or number <= 0:
        raise ValueError("Invalid PR number")
    pr = api(f"pulls/{number}")
    head = pr["head"]
    if (pr["state"] != "open" or head["sha"] != run["head_sha"]
            or head["ref"] != run["head_branch"] or not head["repo"]
            or head["repo"]["id"] != run["head_repository"]["id"]
            or pr["base"]["ref"] != "main"):
        return

    endpoint = f"issues/{number}/comments"
    pages = api(endpoint, "--paginate", "--slurp")
    previous = next((c for page in pages for c in page
                     if (c.get("user") or {}).get("login") == "github-actions[bot]"
                     and (c.get("body") or "").startswith(MARKER)), None)
    if data.get("unavailable") is True:
        if run["conclusion"] != "failure" or not (previous or head["ref"].startswith("tests/")):
            return
        body = MARKER + "\n## Code coverage\n\n⚠️ Coverage unavailable. Check the failed workflow step."
    else:
        body = render(data, head["ref"], previous)
        if not body:
            return
    body += f"\n\n[Coverage run and reports]({run['html_url']}) · `{head['sha'][:7]}`"
    if previous:
        api(f"issues/comments/{previous['id']}", "-X", "PATCH", "-f", f"body={body}")
    else:
        api(endpoint, "-X", "POST", "-f", f"body={body}")


def render(data, branch, previous):
    current, base, patch = data["current"], data["base"], data["patch"]
    for key in METRICS:
        validate(current[key])
        validate(base[key])
    validate(patch)
    if type(data["current_failed"]) is not bool:
        raise ValueError("Invalid test status")
    missed = patch[1] - patch[0]
    validate_missing(data["missing"], missed)
    if not should_comment(branch, current, base, patch) and not previous:
        return

    body = MARKER + "\n" + table(current, base, patch)
    body += "\n" + details(data["missing"], missed)
    if not any(base[key][1] for key in METRICS):
        body += "\n\nBase coverage unavailable."
    if data["current_failed"]:
        body += "\n\n⚠️ PR coverage run failed. Results may be partial."
    return body


if __name__ == "__main__":
    run = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())["workflow_run"]
    data = read_metrics(run)
    if data:
        publish(run, data)
