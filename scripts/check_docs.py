"""Validate project documents, skill metadata, relative Markdown links with their anchors and the engine sources in the README."""
import json
import re
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
SKILLS = ROOT / ".agents/skills"
REQUIRED = {"start-session", "plan-stage", "verify-change", "end-session", "report-to-pr"}


def prose(text):
    """The document without fenced code, where # is not a heading and brackets are not links."""
    return re.sub(r"^(~~~|```).*?^\1\s*$", "", text, flags=re.M | re.S)


def anchors(path):
    """The heading anchors as GitHub makes them, repeated headings included."""
    seen, found = {}, set()
    for title in re.findall(r"^#{1,6} +(.+?)\s*$", prose(path.read_text(encoding="utf-8")), re.M):
        title = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", title).lower()
        slug = re.sub(r"[^\w\- ]", "", title).replace(" ", "-")
        count = seen[slug] = seen.get(slug, -1) + 1
        found.add(f"{slug}-{count}" if count else slug)
    return found


def check_file(path):
    text = path.read_text(encoding="utf-8")
    if not text.strip() or re.search(r"^(<<<<<<< |=======\s*$|>>>>>>> )", text, re.M):
        raise ValueError(f"Empty document or conflict in {path}")
    for link in re.findall(r"\]\(([^)\s]+)\)", prose(text)):
        if re.match(r"^(https?://|mailto:)", link):
            continue
        target, _, anchor = link.partition("#")
        dest = (path.parent / target).resolve() if target else path
        if not dest.is_relative_to(ROOT) or not dest.exists():
            raise ValueError(f"Broken link in {path}: {link}")
        if anchor and dest.suffix == ".md" and anchor not in anchors(dest):
            raise ValueError(f"Missing heading in {path}: {link}")
    return text


def check_sources(readme):
    """Someone without the script downloads by these links, so they must be the files it accepts."""
    listed = json.loads((ROOT / "scripts/motores/arquivos.json").read_text(encoding="utf-8"))
    official = {source["url"] for source in listed["origens"]}
    linked = {url for url in re.findall(r"\]\((https://[^)\s]+)\)", readme) if "/releases/download/" in url or "/resolve/" in url}
    if linked != official:
        raise ValueError(f"README and arquivos.json disagree on: {sorted(linked ^ official)}")


def main():
    check_sources(check_file(ROOT / "README.md"))
    for path in (ROOT / "ROADMAP.md", ROOT / "AGENTS.md", *sorted((ROOT / "docs").rglob("*.md"))):
        check_file(path)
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
