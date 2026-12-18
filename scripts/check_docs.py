"""Validate project documents, skill metadata and relative Markdown links."""
import re
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
SKILLS = ROOT / ".agents/skills"
REQUIRED = {"start-session", "plan-stage", "verify-change", "end-session", "report-to-pr"}


def check_file(path):
    text = path.read_text(encoding="utf-8")
    if not text.strip() or re.search(r"^(<<<<<<< |=======\s*$|>>>>>>> )", text, re.M):
        raise ValueError(f"Empty document or conflict in {path}")
    for link in re.findall(r"\]\(([^)\s]+)\)", text):
        target = link.split("#")[0]
        if target and not re.match(r"^(https?://|mailto:)", target):
            dest = (path.parent / target).resolve()
            if not dest.is_relative_to(ROOT) or not dest.exists():
                raise ValueError(f"Broken link in {path}: {link}")
    return text


def main():
    for filename in ("README.md", "ROADMAP.md", "AGENTS.md"):
        check_file(ROOT / filename)
    guide = (ROOT / "AGENTS.md").read_text(encoding="utf-8")
    for name in REQUIRED | {p.name for p in SKILLS.iterdir() if p.is_dir()}:
        path = SKILLS / name / "SKILL.md"
        doc = check_file(path)
        match = re.fullmatch(r"---\n(.+?)\n---\n(.*)", doc, re.S)
        if not match or not match[2].strip():
            raise ValueError(f"Missing frontmatter or instructions in {path}")
        meta = yaml.safe_load(match[1])
        if not isinstance(meta, dict) or meta.get("name") != name or not re.fullmatch(
                r"[a-z0-9]+(-[a-z0-9]+)*", name) or len(name) > 64:
            raise ValueError(f"Invalid skill name in {path}")
        desc = meta.get("description")
        if not isinstance(desc, str) or not desc.strip() or len(desc) > 1024:
            raise ValueError(f"Invalid description in {path}")
        if name in REQUIRED and path.relative_to(ROOT).as_posix() not in guide:
            raise ValueError(f"Missing reference in AGENTS.md: {name}")
    print("Documents, local links and skill metadata passed.")


if __name__ == "__main__":
    main()
