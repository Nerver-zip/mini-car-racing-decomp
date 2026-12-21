"""packaging/release-notes.py on a disposable Git history."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("release_notes", ROOT / "packaging/release-notes.py")
notes = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(notes)
PULL = f"https://github.com/{notes.REPOSITORY}/pull/"


class History(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.repo = Path(folder.name)
        self.git("init", "-q", "-b", "main")
        self.commit("chore: start")
        self.git("tag", "v0.1.0")

    def git(self, *arguments):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                               "-c", "commit.gpgsign=false", "-c", "tag.gpgsign=false",
                               *arguments], cwd=self.repo, check=True, text=True,
                              capture_output=True).stdout

    def commit(self, message):
        self.git("commit", "-q", "--allow-empty", "-m", message)
        return self.git("rev-parse", "HEAD").strip()

    def merge(self, number, title, *branch_commits):
        self.git("checkout", "-q", "-b", f"pr{number}")
        for message in branch_commits:
            self.commit(message)
        self.git("checkout", "-q", "main")
        self.git("merge", "-q", "--no-ff", f"pr{number}", "-m",
                 f"Merge pull request #{number} from someone/pr{number}\n\n{title}")

    def render(self, version, ref="HEAD", log=""):
        return notes.render(version, ref, self.repo, log)

    def test_groups_pull_requests_and_direct_commits(self):
        self.merge(7, "feat(lan): race on analog pads", "wip", "fix typo")
        sha = self.commit("fix(launcher): keep the save")
        self.commit("docs: explain it")
        self.commit("refactor(core)!: rename the rules")
        self.commit("Update README")
        text = self.render("0.2.0")
        self.assertIn("Everything since [v0.1.0]", text)
        self.assertIn(f"/compare/v0.1.0...v0.2.0", text)
        self.assertIn(f"### 🚀 Features\n\n- **lan:** race on analog pads ([#7]({PULL}7))", text)
        self.assertIn(f"### 🐛 Fixes\n\n- **launcher:** keep the save ([{sha[:7]}]", text)
        self.assertIn("### 💥 Breaking changes\n\n- **core:** rename the rules", text)
        self.assertIn("### 📝 Documentation\n\n- explain it", text)
        self.assertIn("### 🧹 Other changes\n\n- Update README", text)
        # Commits inside a merged pull request are not listed again.
        self.assertNotIn("wip", text)
        self.assertNotIn("start", text)
        self.assertLess(text.index("Breaking changes"), text.index("Features"))

    def test_changelog_comes_first(self):
        self.commit("feat: thing")
        log = "# Changelog\n\n## 0.2.0\n\nWords for *players*.\n\n## 0.1.0\n\nOld.\n"
        text = self.render("0.2.0", log=log)
        self.assertTrue(text.startswith("Words for *players*.\n\n## What changed"))
        self.assertNotIn("Old.", text)

    def test_stable_release_spans_its_prereleases(self):
        self.commit("feat: early")
        self.git("tag", "v0.2.0-beta.1")
        self.commit("fix: late")
        stable = self.render("0.2.0")
        self.assertIn("[v0.1.0]", stable)
        self.assertIn("early", stable)
        beta = self.render("0.2.0-beta.2")
        self.assertIn("[v0.2.0-beta.1]", beta)
        self.assertNotIn("early", beta)
        self.assertIn("late", beta)

    def test_tag_order_and_reachability(self):
        self.commit("feat: ten")
        self.git("tag", "v0.10.0")
        self.git("tag", "v0.9.0", "HEAD~1")
        self.commit("feat: eleven")
        self.assertEqual(notes.previous_release("0.11.0", "HEAD", self.repo), "v0.10.0")
        self.assertEqual(notes.previous_release("0.10.0", "HEAD", self.repo), "v0.9.0")
        # A tag on another line of history is not "previous".
        self.git("checkout", "-q", "-b", "side", "v0.1.0")
        self.commit("fix: side")
        self.git("tag", "v0.10.1")
        self.git("checkout", "-q", "main")
        self.assertEqual(notes.previous_release("0.11.0", "HEAD", self.repo), "v0.10.0")

    def test_first_release_and_empty_range(self):
        self.assertIn("No changes since the previous release.", self.render("0.1.1"))
        first = notes.render("0.1.0", "v0.1.0", self.repo, "")
        self.assertNotIn("Everything since", first)
        self.assertIn("- start", first)

    def test_launcher_summary(self):
        self.merge(3, "feat(enhanced): pads", "work")
        self.commit("fix: saves")
        self.commit("docs: words")
        self.assertEqual(notes.summary("0.2.0", "HEAD", self.repo), "enhanced: pads; saves.")
        for n in range(60):
            self.commit(f"feat: feature number {n}")
        long = notes.summary("0.2.0", "HEAD", self.repo)
        self.assertLessEqual(len(long), 420)
        self.assertTrue(long.endswith("; and more."))
        self.assertEqual(notes.summary("0.1.0", "v0.1.0", self.repo), "")


class ThisRepository(unittest.TestCase):
    def test_current_version_renders(self):
        line = next(text for text in (ROOT / "CMakeLists.txt").read_text().splitlines()
                    if text.startswith("project("))
        version = line.split("VERSION ")[1].split()[0]
        try:
            text = notes.render(version)
        except subprocess.CalledProcessError:
            self.skipTest("not a Git checkout")
        self.assertIn("## What changed", text)


if __name__ == "__main__":
    unittest.main()
