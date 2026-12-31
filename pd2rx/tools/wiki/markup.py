"""The little wiki markup our topics read: plain text, changelogs and section fingerprints' input."""

import html
import json
import re
from pathlib import Path


def plain(text):
    text = re.sub(r"<!--.*?-->|<ref.*?</ref>|\[\[(?:File|Image):[^\]]*\]\]", "", text, flags=re.S)
    text = re.sub(r"\[\[(?:[^|\]]*\|)?([^\]]*)\]\]", r"\1", text)
    text = re.sub(r"\[https?://\S+ ([^\]]*)\]", r"\1", text)
    text = re.sub(r"'{2,}|<[^>]+>", "", text)
    return re.sub(r"[ \t]+", " ", html.unescape(text)).strip()


def changelog(body):
    """[{"title": "Season 14", "lines": [...]}] from a section's collapsed Changelog table."""
    found = re.search(r"\|\+ ?Changelog.*?\n\|-\n\|(.*?)\n\|\}", body, re.S)
    groups = []
    for line in (found[1].split("\n") if found else []):
        line = plain(line)
        if re.match(r"(Season|Undocumented|Beta|Closed)", line) and line.endswith(":"):
            groups.append({"title": line[:-1], "lines": []})
        elif line and line != "Vanilla Info" and groups:  # a link to another wiki
            groups[-1]["lines"].append(line.lstrip("* "))
    return groups


# The wiki's and the game's words for the same property, rewritten to one form.
SAME_WORDS = (
    (r"you may apply an additional curse", "+1 maximum curse"), (r"\bcurses\b", "curse"),
    (r"you may now summon (\d+) additional revives", r"+\1 maximum revives"),
    (r"chance of deadly", "deadly"), (r"drain life", "replenish life"),
    (r"damage taken gained", "damage gained"), (r"skill levels", "skills"),
    (r"summon ravens", "raven"), (r"\bevery\b", "in"), (r"\bwhen (struck|casting)", r"on \1"),
    (r"\badds (\d+)-\1 ", r"+\1 "), (r"\([^)]*(?:per | only)[^)]*\)", ""), (r"\b(?:to|by)\b", ""),
)


def group_words(folder=Path(__file__).resolve().parents[2] / "wiki" / "same_words"):
    """The page groups' own [pattern, words] pairs, one `*.json` file per group."""
    return [pair for path in sorted(folder.glob("*.json")) for pair in json.loads(path.read_text(encoding="utf-8"))]


WORDS = (*group_words(), *SAME_WORDS)  # a group's pairs first: the last shared one drops "to" and "by"


def same_words(line):
    line = line.lower()
    for pattern, words in WORDS:
        line = re.sub(pattern, words, line)
    return line


def key(line):
    """A line's words without its numbers, to pair a wiki line with the table line that says the same."""
    return re.sub(r"[^a-z]", "", same_words(line))


def numbers(line):
    """A line's numbers with their minus signs; the dash of a range is not one."""
    return re.findall(r"(?<![\d\]])-?\d+(?:\.\d+)?", same_words(line))


def parts(line):
    """One wiki line as the table lines it stands for: charges with their refill, minimum with maximum damage."""
    both = re.fullmatch(r"Adds (\S+) to (\S+) Damage", line)
    if both:
        return [f"+{both[1]} to Minimum Damage", f"+{both[2]} to Maximum Damage"]
    return [part for part in re.split(r"(?<=Charges\)) *(?=Replenish)", line) if part]
