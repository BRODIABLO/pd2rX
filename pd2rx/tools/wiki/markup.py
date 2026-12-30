"""The little wiki markup our topics read: plain text, changelogs and section fingerprints' input."""

import html
import re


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
        elif line and groups:
            groups[-1]["lines"].append(line.lstrip("* "))
    return groups


def key(line):
    """A line's words without its numbers, to pair a wiki line with the table line that says the same."""
    line = re.sub(r"\([^)]*(?:per | only)[^)]*\)|\bto\b", "", line.lower())
    return re.sub(r"[^a-z]", "", line)


def numbers(line):
    return re.findall(r"\d+(?:\.\d+)?", line)
