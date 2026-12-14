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
        self.assertIn("full list", report.details(preview, 1475))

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

    @patch("comment.api")
    def test_build_failure_replaces_stale_report(self, api):
        previous = dict(id=4, body=comment.MARKER, user={"login": "github-actions[bot]"})
        api.side_effect = [self.pr, [[previous]], {}]
        self.run["conclusion"] = "failure"
        comment.publish(self.run, {"number": 29, "unavailable": True})
        self.assertEqual(api.call_args.args[:3], ("issues/comments/4", "-X", "PATCH"))
        self.assertIn("Coverage unavailable", api.call_args.args[-1])
        self.assertNotIn("%", api.call_args.args[-1])
