import io
import json
import zipfile
import unittest
from unittest.mock import patch

import comment
import report


class CoverageTests(unittest.TestCase):
    def test_only_added_executable_lines_count(self):
        diff = """diff --git a/a.c b/a.c
--- a/a.c
+++ b/a.c
@@ -1 +1,3 @@
@@ -7 +9 @@
@@ -12 +14,0 @@
"""
        lcov = ["SF:/repo/a.c", "DA:1,1", "DA:3,0", "DA:4,0", "DA:9,0", "DA:14,0",
                "SF:/repo/b.c", "DA:1,0"]
        self.assertEqual(report.patch_counts("/repo", diff, lcov), ([1, 3], {"a.c": [3, 9]}))

    def setUp(self):
        totals = {key: [1, 2] for key in report.METRICS}
        self.data = dict(number=29, missing={}, current_failed=False, current=totals.copy(), base=totals, patch=[0, 0])
        self.run = dict(head_branch="feature/example", head_repository={"id": 1}, head_sha="abc",
                        conclusion="success", html_url="https://example.org/run")
        self.pr = dict(state="open", head=dict(ref="feature/example", repo={"id": 1}, sha="abc"),
                       base={"sha": "new-main", "ref": "main"})

    def test_rules(self):
        current, base = self.data["current"], self.data["base"]
        self.assertTrue(comment.should_comment("tests/map", current, base, [0, 0]))
        self.assertFalse(comment.should_comment("fix/map", current, base, [2, 2]))
        self.assertTrue(comment.should_comment("feature/map", current, base, [1, 2]))
        current["branches"] = [1, 3]
        self.assertTrue(comment.should_comment("fix/map", current, base, [0, 0]))

    @patch("comment.api")
    def test_create_then_update_after_recovery(self, api):
        previous = dict(id=4, body=comment.MARKER, user={"login": "github-actions[bot]"})
        api.side_effect = [self.pr, [[]], {}, self.pr, [[previous]], {}]
        self.data["patch"] = [1, 2]
        comment.publish(self.run, self.data)
        self.assertEqual(api.call_args.args[:3], ("issues/29/comments", "-X", "POST"))
        self.data["patch"] = [2, 2]
        comment.publish(self.run, self.data)
        self.assertEqual(api.call_args.args[:3], ("issues/comments/4", "-X", "PATCH"))
        self.assertIn("100.00%", api.call_args.args[-1])
        self.assertNotIn("\n\n\n", api.call_args.args[-1])

    @patch("comment.api")
    def test_clean_pr_stays_quiet(self, api):
        api.side_effect = [self.pr, [[]]]
        comment.publish(self.run, self.data)
        self.assertEqual(api.call_count, 2)

    @patch("comment.api")
    def test_stale_run_ignored(self, api):
        api.return_value = self.pr
        self.run["head_sha"] = "old"
        comment.publish(self.run, self.data)
        api.assert_called_once_with("pulls/29")

    def test_reject_invalid_metrics(self):
        self.data["patch"] = ["@someone", 2]
        with self.assertRaises(ValueError):
            comment.render(self.data, "tests/map", None)

    def test_small_change_matches_display(self):
        current, base = self.data["current"], self.data["base"]
        current["lines"], base["lines"] = [49999, 100000], [50000, 100000]
        self.assertFalse(comment.should_comment("fix/map", current, base, [0, 0]))
        self.assertNotIn("-0.00", report.table(current, base, [0, 0]))

    @patch("comment.api")
    def test_missing_base_and_deleted_user(self, api):
        api.side_effect = [self.pr, [[{"user": None}, {"user": {}, "body": None}]], {}]
        self.data.update(base={key: [0, 0] for key in report.METRICS},
                         patch=[0, 2], missing={"src/utils/map.c": [12, 15]})
        comment.publish(self.run, self.data)
        body = api.call_args.args[-1]
        self.assertIn("Base coverage unavailable", body)
        self.assertIn("`src/utils/map.c` — 12, 15", body)
        self.assertNotIn("PR coverage run failed", body)

    @patch("comment.api")
    def test_failed_tests_on_tests_branch(self, api):
        api.side_effect = [self.pr, [[]], {}]
        self.run["head_branch"] = self.pr["head"]["ref"] = "tests/map"
        self.data["current_failed"] = True
        comment.publish(self.run, self.data)
        self.assertIn("PR coverage run failed", api.call_args.args[-1])

    def test_reject_bad_line_details(self):
        for missing in ({"../file.c": [1]}, {"@name": [1]}, {"a.c": [True]},
                        {"a.c": ["1"]}, {"a.c": [-1]}, {"a.c": [1] * 51}):
            with self.subTest(missing=missing), self.assertRaises(ValueError):
                comment.validate_missing(missing, 100)

    def test_truncated_details(self):
        missing = {f"src/{i}.c": list(range(1, 60)) for i in range(25)}
        preview = report.preview(missing)
        comment.validate_missing(preview, 1475)
        self.assertEqual(len(preview), 20)
        self.assertEqual(len(preview["src/0.c"]), 50)
        self.assertIn("\n\n… See", report.details(preview, 1475))

    @patch("comment.subprocess.check_output")
    @patch("comment.api")
    def test_attempt_specific_archive(self, api, download):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w") as archive:
            archive.writestr("metrics.json", json.dumps(self.data))
        download.return_value = buf.getvalue()
        api.return_value = {"artifacts": [{"id": 42, "size_in_bytes": len(download.return_value)}]}
        self.assertEqual(comment.read_metrics({"id": 13, "run_attempt": 2}), self.data)
        api.assert_called_once_with("actions/runs/13/artifacts?name=coverage-metrics-2")

    def test_table_includes_risk_and_missed_counts(self):
        current = dict(lines=[1, 4], functions=[1, 2], branches=[1, 4], regions=[2, 2])
        base = dict(lines=[2, 4], functions=[1, 2], branches=[0, 4], regions=[2, 2])
        rendered = report.table(current, base, [1, 4])
        self.assertIn("🔴 -25.00 pp", rendered)
        self.assertIn("🟢 +25.00 pp", rendered)
        self.assertIn("⚪ +0.00 pp", rendered)
        self.assertIn("3 / 4", rendered)
        self.assertIn("🔴 **Patch coverage** 25.00% (1/4 executable lines — 3 missed)", rendered)

    def test_file_report_sorts_by_risk_and_skips_empty(self):
        files = [
            {"filename": "/repo/include/empty.h", "summary": {
                k: {"covered": 0, "count": 0} for k in report.METRICS}},
            {"filename": "/repo/src/good.c", "summary": dict(
                lines={"covered": 9, "count": 10}, functions={"covered": 1, "count": 1},
                branches={"covered": 9, "count": 10}, regions={"covered": 9, "count": 10})},
            {"filename": "/repo/src/untested.c", "summary": dict(
                lines={"covered": 0, "count": 50}, functions={"covered": 0, "count": 5},
                branches={"covered": 0, "count": 20}, regions={"covered": 0, "count": 40})},
            {"filename": "/repo/src/risky.c", "summary": dict(
                lines={"covered": 2, "count": 10}, functions={"covered": 1, "count": 2},
                branches={"covered": 1, "count": 8}, regions={"covered": 2, "count": 10})},
        ]
        out = report.file_report(files, "/repo", {"src/untested.c": set()})
        self.assertNotIn("empty.h", out)
        rows = [line for line in out.splitlines() if line.startswith("| ⚪") or line.startswith("| 🔴") or line.startswith("| 🟢")]
        self.assertIn("`src/untested.c` *(changed)*", rows[0])
        self.assertIn("| 🔴 | `src/risky.c` |", rows[1])
        self.assertIn("| 🟢 | `src/good.c` |", rows[2])

    def test_function_report_from_lcov_handles_unsorted_fn_and_dash_branches(self):
        lcov = [
            "SF:/repo/src/active.c",
            "FN:30,helper_called",
            "FN:10,active.c:static_uncalled",
            "FNDA:4,helper_called",
            "FNDA:0,active.c:static_uncalled",
            "BRDA:12,0,0,-",
            "BRDA:12,0,1,-",
            "BRDA:32,0,0,4",
            "BRDA:32,0,1,0",
            "end_of_record",
            "SF:/repo/src/untouched.c",
            "FN:5,never_run",
            "FNDA:0,never_run",
            "BRDA:6,0,0,-",
            "BRDA:6,0,1,-",
            "end_of_record",
        ]
        patch, missing, funcs = report.parse_lcov("/repo", lcov, {"src/active.c": {32}})
        self.assertEqual(patch, [0, 0])
        self.assertEqual(missing, {})
        out = report.function_report(funcs, {})
        self.assertIn("🔴 Untested | `static_uncalled` | `src/active.c:10` | 0 | 0/2 (0.00%) | 12", out)
        self.assertIn("🟡 Partial | `helper_called` | `src/active.c:30` | 4 | 1/2 (50.00%) | 32", out)
        self.assertNotIn("never_run", out)
