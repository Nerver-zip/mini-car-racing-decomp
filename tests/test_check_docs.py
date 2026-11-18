"""Tests for analysis/scripts/check_docs.py (documentation validator)."""

import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "check_docs", ROOT / "analysis" / "scripts" / "check_docs.py")
check_docs = importlib.util.module_from_spec(SPEC)
sys.modules["check_docs"] = check_docs
SPEC.loader.exec_module(check_docs)


def doc(title="T", body="# H\n", status="current", category="guide",
        summary="A sufficiently descriptive summary for the test."):
    return (f'---\ntitle: "{title}"\nsummary: "{summary}"\n'
            f"category: {category}\nstatus: {status}\ntags:\n  - x\n---\n\n{body}")


class Repo(tempfile.TemporaryDirectory):
    def write(self, name, text):
        path = Path(self.name) / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")


def good_repo():
    r = Repo()
    r.write("docs/INDEX.md", doc(body="# Index\n\n[a](A.md) [r](../README.md)\n",
                                 category="index"))
    r.write("docs/A.md", doc(body="# A\n\nSee [index](INDEX.md#index).\n"))
    r.write("README.md", "# R\n")
    return r


class CheckDocsTest(unittest.TestCase):
    def test_valid_repo_passes(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        self.assertEqual(check_docs.check(Path(r.name)), [])

    def test_lowercase_filename_rejected(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/notes.md", doc())
        errors = check_docs.check(Path(r.name))
        self.assertTrue(any("uppercase" in e and "notes.md" in e for e in errors))

    def test_missing_frontmatter_rejected(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/A.md", "# A\n")
        errors = check_docs.check(Path(r.name))
        self.assertTrue(any("missing YAML frontmatter" in e for e in errors))

    def test_vocabulary_and_fields_enforced(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/A.md", doc(category="bogus", status="nope"))
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("category 'bogus'", errors)
        self.assertIn("status 'nope'", errors)

    def test_missing_field_and_unknown_field(self):
        errors = check_docs.validate_frontmatter(
            "X.md", '---\ntitle: "T"\nowner: me\n---\n')
        text = "\n".join(errors)
        self.assertIn("missing frontmatter field 'summary'", text)
        self.assertIn("unknown frontmatter field 'owner'", text)

    def test_broken_link_and_case_sensitivity(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/A.md", doc(body="# A\n\n[bad](a.md) [gone](MISSING.md)\n"))
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("broken link 'a.md'", errors)
        self.assertIn("broken link 'MISSING.md'", errors)

    def test_anchor_checked(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/A.md", doc(body="# A\n\n[x](INDEX.md#no-such)\n"))
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("anchor '#no-such'", errors)

    def test_links_in_code_are_ignored(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/A.md", doc(body="# A\n\n```\n[x](NOPE.md)\n```\n`[y](NOPE.md)`\n"))
        self.assertEqual(check_docs.check(Path(r.name)), [])

    def test_root_documents_must_not_have_frontmatter(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("README.md", doc(body="# R\n"))
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("README.md: repository-root documents must not have frontmatter", errors)

    def test_index_must_list_every_document(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write("docs/ORPHAN.md", doc())
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("does not link to docs/ORPHAN.md", errors)

    def test_valid_skill_md_and_reference_passes(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write(
            ".agents/skills/demo-skill/SKILL.md",
            "---\n"
            "name: demo-skill\n"
            "description: >-\n"
            "  Run deterministic checks and compare traces across builds.\n"
            "metadata:\n"
            "  author: test\n"
            "---\n\n# Demo\n\nSee [schema](references/SCHEMA.md).\n",
        )
        r.write(
            ".agents/skills/demo-skill/references/SCHEMA.md",
            doc(title="Schema", category="specification", body="# Schema\n"),
        )
        self.assertEqual(check_docs.check(Path(r.name)), [])

    def test_skill_md_name_mismatch_fails(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write(
            ".agents/skills/demo-skill/SKILL.md",
            "---\n"
            "name: wrong-name\n"
            'description: "Long enough description for testing directory mismatch."\n'
            "---\n\n# Demo\n",
        )
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("must match directory 'demo-skill'", errors)

    def test_skill_md_missing_description_fails(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write(
            ".agents/skills/demo-skill/SKILL.md",
            "---\nname: demo-skill\n---\n\n# Demo\n",
        )
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("missing skill frontmatter field 'description'", errors)

    def test_skill_md_unknown_field_fails(self):
        r = good_repo()
        self.addCleanup(r.cleanup)
        r.write(
            ".agents/skills/demo-skill/SKILL.md",
            "---\n"
            "name: demo-skill\n"
            'description: "Valid description length for skill validation tests."\n'
            "category: guide\n"
            "---\n\n# Demo\n",
        )
        errors = "\n".join(check_docs.check(Path(r.name)))
        self.assertIn("unknown skill frontmatter field 'category'", errors)


if __name__ == "__main__":
    unittest.main()
