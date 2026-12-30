#!/usr/bin/env python3
"""Keeps the lists at the end of SOURCES.md: every web page that a record, rule, document or tool names, and who uses it.
With --write it writes them there. With --check it fails if they are out of date, or if a data file has no row in the
tables above them. Without either it prints the lists."""
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / "SOURCES.md"
START, END = "<!-- tools/sources.py: start -->", "<!-- tools/sources.py: end -->"
URL = re.compile(r"https?://[^\s\"'<>\\`|]+")
OWN = ("github.com/snigrott/", "json-schema.org", "localhost", "127.0.0.1")
# These links are for installing and playing, not for facts.
NOT_SOURCES = {"BUILDING.md", "WINDOWS.md", "RUNNING.md", "DEVELOPMENT_WORKFLOW.md"}


def links(text):
    for match in URL.finditer(text):
        url = match[0].rstrip(".,;:*")
        while url.endswith(")") and url.count(")") > url.count("("):
            url = url[:-1].rstrip(".,;:*")
        if not any(own in url for own in OWN):
            yield url


def site(url):
    return re.sub(r"^www\.", "", url.split("/")[2].lower())


def lists():
    pages, without = defaultdict(set), []
    for path in sorted((ROOT / "database").glob("*/*.json")):
        if path.parent.name == "schemas":
            continue
        text = path.read_text(encoding="utf-8")
        found = set(links(json.dumps(json.loads(text), ensure_ascii=False)))
        name = f"{path.parent.name}/{path.stem}"
        for url in found:
            pages[url].add(name)
        if not found:
            source = json.loads(text).get("source") or {}
            number = source.get("original_id")
            without.append((name, f"{source.get('system', '')} {number}" if number else "its notes"))
    others = [*(ROOT / "rules").glob("*.md"), *(p for p in (ROOT / "docs").glob("*.md") if p.name not in NOT_SOURCES), ROOT / "maps" / "README.md",
              *(p for p in (ROOT / "tools").rglob("*") if p.suffix in (".py", ".json", ".js") and "node_modules" not in p.parts and p.name != "sources.py")]
    for path in others:
        short = re.match(r"GR-\d+", path.name)
        for url in links(path.read_text(encoding="utf-8")):
            pages[url].add(short[0] if short else path.relative_to(ROOT).as_posix())
    lines = [START, "", "## Every page used, and by what", "",
             f"Written by `tools/sources.py --write`; do not edit by hand. {len(pages)} pages. To update something, open the page, compare it with the records "
             "named beside it, and note the change in them. Records are in `database/`, GR numbers in `rules/`.", ""]
    by_site = defaultdict(list)
    for url in pages:
        by_site[site(url)].append(url)
    small = sorted(url for urls in by_site.values() if len(urls) < 4 for url in urls)
    groups = [(name, urls) for name, urls in sorted(by_site.items(), key=lambda g: (-len(g[1]), g[0])) if len(urls) >= 4]
    for name, urls in [*groups, ("Other sites", small)]:
        lines += [f"<details><summary>{name} ({len(urls)})</summary>", "", "| Page | Used by |", "|---|---|"]
        lines += [f"| <{url}> | {', '.join(sorted(pages[url]))} |" for url in sorted(urls, key=lambda u: (site(u), u))]
        lines += ["", "</details>", ""]
    lines += [f"<details><summary>Records without a web page ({len(without)})</summary>", "",
              "Their source is a number in the CMO database, a document in the tables above, or an estimate explained in the record.", "", "| Record | Source |", "|---|---|"]
    lines += [f"| {name} | {source} |" for name, source in without]
    return "\n".join([*lines, "", "</details>", "", END]) + "\n"


def unlisted(head):
    """Data files that the tables do not name."""
    files = [p for folder in ("maps", "assets") for p in (ROOT / folder).rglob("*") if p.is_file() and p.name not in ("README.md", "manifest.json") and "licenses" not in p.parts]
    return sorted({p.relative_to(ROOT).as_posix() for p in files if p.relative_to(ROOT).as_posix() not in head and p.parent.relative_to(ROOT).as_posix() + "/`" not in head})


def main():
    text, new = PAGE.read_text(encoding="utf-8"), lists()
    head = text.split(START)[0]
    if "--write" in sys.argv:
        PAGE.write_text(head.rstrip("\n") + "\n\n" + new, encoding="utf-8")
    elif "--check" in sys.argv:
        if missing := unlisted(head):
            sys.exit("SOURCES.md does not say where these come from: " + ", ".join(missing))
        if text != head + new:
            sys.exit("SOURCES.md is out of date: run python3 tools/sources.py --write")
    else:
        print(new, end="")


if __name__ == "__main__":
    main()
