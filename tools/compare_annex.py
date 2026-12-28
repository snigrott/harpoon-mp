#!/usr/bin/env python3
"""Compare our ratings with the annexes of your own copy of America's Navy (GR-032).

    python3 tools/compare_annex.py "reference/Harpoon V - Americas Navy.pdf"            print the comparison
    python3 tools/compare_annex.py "reference/Harpoon V - Americas Navy.pdf" --write    also write docs/ANNEX_COMPARISON.md

The book is only read. Nothing from it is copied into a record, and the report holds our figures and how far off they
are, not the book's. Keep the PDF in reference/, which Git ignores. Needs pdftotext (poppler-utils).
"""
import argparse
import json
import pathlib
import re
import subprocess
import sys

sys.dont_write_bytecode = True
import harpoon_estimates as estimates

ROOT = estimates.ROOT
REPORT = ROOT / "docs/ANNEX_COMPARISON.md"
CLOSE = 0.10  # A larger difference is marked and wants a reason.
NUMBER = r"\d+(?:\.\d+)?"


def pdf_text(pdf, *options):
    return subprocess.run(["pdftotext", *options, str(pdf), "-"], capture_output=True, text=True, check=True).stdout


def annex(text, first, after):
    """The pages from the first title to the next annex. The table of contents has no such titles."""
    start = re.search(rf"^\s*{first} - ", text, re.MULTILINE).start()
    return text[start:re.search(rf"^\s*{after} - ", text[start:], re.MULTILINE).start() + start]


def row(text, name):
    """What stands right of the name, and the line below for a second set of ranges."""
    lines = text.splitlines()
    for i, line in enumerate(lines):
        found = re.search(r"(?:^|\s)" + re.escape(name) + r"(?=\s{2,}|\t|$)", line)
        if found:
            return line[found.end():], lines[i + 1] if i + 1 < len(lines) else ""
    return None


def dice(words):
    """Average of 26+D6/3."""
    found = re.match(r"(\d+)\+D6(?:/(\d))?", words)
    return int(found[1]) + 3.5 / int(found[2] or 1)


def missile(line, below, record):
    ranges = re.findall(rf"({NUMBER}|\?) - ({NUMBER})", line)
    air = "air" in record["game_attributes"]["target_domains"]
    out = {"Range against aircraft" if air else "Range": ("max_range_nm", float(ranges[0][1]))}
    if air and len(ranges) > 1 and "surface" in record["game_attributes"]["target_domains"]:
        out["Range against ships"] = ("surface_range_nm", float(ranges[1][1]))
    out["Damage points"] = ("damage_dp", dice(re.search(r"\d+\+D6\S*", line)[0]))
    out["Speed"] = ("speed_kts", float(re.search(r"(\d{3,4})\s+(?:VSm|Small|Sthy)", line)[1]))
    return {name: ("game_attributes." + path, value) for name, (path, value) in out.items()}


def radar(line, below, record):
    out = {}
    first = re.match(r"\s*\S+(?:, \S+)?\s+(.*)", line)[1]
    figures = [float(n) for n in re.findall(NUMBER, first)]
    searches_air = not re.match(r"\s*(SS|Nav)\b", line)
    sets = [("air" if searches_air else "surface", figures)]
    if searches_air and re.match(r"\s*SS\s", below):
        sets.append(("surface", [float(n) for n in re.findall(NUMBER, below)]))
    for kind, values in sets:
        for size, value in zip(estimates.SIZES, values):
            out[f"{kind.title()} range, {size.replace('_', ' ')}"] = (f"derived_attributes.{kind}_detection_range_nm.{size}", value)
    out["Generation"] = ("game_attributes.radar_generation", figures[5])
    return out


def sonar(line, below, record):
    active, passive, generation = re.search(rf"({NUMBER}|--)\s+({NUMBER}|--)\s+(\d)\b", line).groups()
    out = {"Generation": ("game_attributes.sonar.generation", float(generation))}
    if active != "--":
        out["Active range"] = ("game_attributes.sonar.active_range_nm", float(active))
    if passive != "--":
        band = next(iter(record["game_attributes"]["sonar"]["passive_range_nm"]))
        out["Passive range"] = (f"game_attributes.sonar.passive_range_nm.{band}", float(passive))
    return out


def ship(text, name):
    """Annex A is set in two columns, each read by itself. The first line of damage points counts."""
    start = re.search(r"^\s*" + re.escape(name) + r"\s+[A-Z]{2,}", text, re.MULTILINE)
    points = re.search(r"^\s*(?:Dam Pts:|DP \([^)]*\):)(.*)$", text[start.end():], re.MULTILINE)
    return {"Damage points": ("game_attributes.damage_points", float(points[1].split()[-1]))}


def look_up(record, path):
    for key in path.split("."):
        record = record.get(key) if isinstance(record, dict) else None
    return record


def by_formula():
    """Every value that the formulas give, as (record, path)."""
    facts = json.loads((ROOT / "tools/data/public_facts.json").read_text(encoding="utf-8"))
    given = set()
    for kind, entries in facts.items():
        for fact in entries if kind != "about" else ():
            if fact.get("published"):
                continue
            for path, value in estimates.expected(kind, fact).items():
                if path.endswith("radar_generation") and "published_generation" in fact:
                    continue
                paths = [f"{path}.{key}" for key in value] if isinstance(value, dict) else [path]
                given.update((fact["record"], each) for each in paths)
    return given


def compare(pdf):
    text = pdf_text(pdf, "-layout")
    halves = [pdf_text(pdf, "-layout", "-x", str(x), "-y", "0", "-W", "306", "-H", "792").split("\f") for x in (0, 306)]
    halves = "\n".join(left + "\n" + right for left, right in zip(*halves))
    pages = {"D1": (annex(text, "Annex D1", "Annex D2"), missile), "J1": (annex(text, "Annex J1", "Annex J2"), radar),
             "K1": (annex(text, "Annex K1", "Annex R"), sonar)}
    given, rows, missing = by_formula(), [], []
    for letter, wanted in json.loads((ROOT / "tools/data/annex_rows.json").read_text(encoding="utf-8")).items():
        if letter == "about":
            continue
        for path, name in wanted.items():
            record = json.loads((ROOT / "database" / path).read_text(encoding="utf-8"))
            if letter == "A":
                found = ship(halves, name)
            else:
                page, read = pages[letter]
                line = row(page, name)
                if not line:
                    missing.append(name)
                    continue
                found = read(*line, record)
            for rating, (field, book) in found.items():
                ours = look_up(record, field)
                if ours is None and field.endswith("surface_range_nm"):
                    ours = look_up(record, "game_attributes.max_range_nm")
                if ours is None:
                    continue
                off = (ours - book) if rating == "Generation" else (ours / book - 1)
                rows.append((record["name"], letter, rating, ours, "formula" if (path, field) in given else "record", off))
    return rows, missing


def shorten(rows):
    """The five ranges of a radar on one line, with the largest difference."""
    out, seen = [], {}
    for name, letter, rating, ours, source, off in rows:
        if " range, " not in rating:
            out.append([name, letter, rating, f"{ours:g}", source, off])
            continue
        key = (name, rating.split(",")[0])
        if key not in seen:
            seen[key] = [name, letter, key[1] + "s, large to stealthy", f"{ours:g}", source, off]
            out.append(seen[key])
        else:
            line = seen[key]
            line[3] += f", {ours:g}"
            line[5] = max(line[5], off, key=abs)
    return out


def show(rating, off):
    if rating == "Generation":
        return "same" if off == 0 else f"{off:+.0f}"
    return "same" if abs(off) < 0.005 else f"{off:+.0%}"


def is_far(rating, off):
    return abs(off) > (0 if rating == "Generation" else CLOSE + 0.005)


def report(rows):
    formula = [r for r in rows if r[4] == "formula"]
    near = sum(not is_far(r[2], r[5]) for r in formula)
    lines = ["# How our figures compare with the annexes", "",
             "Written by `tools/compare_annex.py --write` from a private copy of *America's Navy* (2020). Do not edit it by hand.", "",
             "It shows our figures and how far they are from the book's, never the book's own ([GR-032](../rules/GR-032-estimates.md),",
             "[SOURCES.md](../SOURCES.md)). **Formula** means that our formulas made the figure from public facts. **Record** means that",
             "it came with the record: from a published data sheet, CMO or a judgement. Those are still to be brought to the formulas.", "",
             f"**{near} of {len(formula)} figures from our formulas are within {CLOSE:.0%}** (generations: exact). ⚠ marks the others.", "",
             "For a radar, the largest difference of its five ranges is shown.", "",
             "| Record | Annex | Rating | Ours | From | Difference |", "|---|---|---|---|---|---|"]
    for name, letter, rating, ours, source, off in shorten(rows):
        lines.append(f"| {name} | {letter} | {rating} | {ours} | {source} | {show(rating, off)}{' ⚠' if is_far(rating, off) else ''} |")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("book", type=pathlib.Path, help="your PDF of America's Navy")
    parser.add_argument("--write", action="store_true", help="write docs/ANNEX_COMPARISON.md")
    args = parser.parse_args()
    if args.book.resolve().is_relative_to(ROOT) and subprocess.run(
            ["git", "-C", str(ROOT), "check-ignore", "-q", str(args.book.resolve())]).returncode:
        sys.exit("Git would add this file to the repository. Move it to reference/.")
    rows, missing = compare(args.book)
    page = report(rows)
    print(page)
    for name in missing:
        print(f"No row found for {name}", file=sys.stderr)
    if args.write:
        REPORT.write_text(page, encoding="utf-8")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
