import unittest

from software_signoff import REQUIRED_JOBS, approval_template, check_approval, check_ci


class SoftwareSignoffTests(unittest.TestCase):
    def setUp(self):
        self.repo = "example/test-repo"
        self.revision = "a" * 40
        self.identity = {"file": "fixture.zip", "version": "0.9.4-dev", "sha256": "b" * 64}
        self.url = f"https://github.com/{self.repo}/actions/runs/123"
        self.run = {
            "url": self.url,
            "headSha": self.revision,
            "workflowName": "WildBoar Link CI",
            "event": "push",
            "status": "completed",
            "conclusion": "success",
            "jobs": [{"name": name, "status": "completed", "conclusion": "success"} for name in REQUIRED_JOBS],
        }
        self.approval = approval_template(self.identity, self.revision, self.url)

    def check_ci(self):
        return check_ci(self.run, self.repo, self.revision)

    def check_approval(self):
        return check_approval(self.approval, self.identity, self.revision, self.url)

    def test_successful_ci_fixture(self):
        self.run["jobs"][2]["name"] = "flipper (official, 1.5.1, https://example.invalid/sdk.zip, hash)"
        self.assertEqual(self.check_ci(), [])

    def test_wrong_revision_and_run_failure(self):
        self.run.update(headSha="c" * 40, conclusion="failure")
        self.assertEqual(
            self.check_ci(), ["CI commit differs from the package source revision", "CI run did not complete successfully"]
        )

    def test_missing_and_failed_jobs(self):
        self.run["jobs"].pop(2)
        self.run["jobs"][2]["conclusion"] = "cancelled"
        self.assertEqual(self.check_ci(), [
            "CI job flipper (official): expected one result, found 0",
            "CI job flipper (momentum): did not complete successfully",
        ])

    def test_wrong_repository(self):
        self.run["url"] = "https://github.com/example/another-repo/actions/runs/123"
        self.assertEqual(self.check_ci(), [f"CI run URL does not identify a run in {self.repo}"])

    def test_duplicate_job(self):
        self.run["jobs"].append(self.run["jobs"][0].copy())
        self.assertEqual(self.check_ci(), ["CI job host: expected one result, found 2"])

    def test_blank_owner_approval_fails(self):
        self.assertEqual(len(self.check_approval()), 3)

    def test_completed_approval_matches_exact_artifact_and_run(self):
        self.approval.update(owner="Example owner fixture", approved_at="2026-12-06T00:00:00+00:00",
                             publication_approved=True)
        self.assertEqual(self.check_approval(), [])
        self.approval["package"] = {**self.identity, "sha256": "c" * 64}
        self.approval["ci_run"] = self.url + "0"
        self.assertEqual(self.check_approval(), [
            "Owner approval refers to a different package",
            "Owner approval refers to a different CI run",
        ])


if __name__ == "__main__":
    unittest.main()
