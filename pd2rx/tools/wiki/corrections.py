"""Our corrections to the imported text, each tied to the section it was written against."""

import hashlib

FIELDS = ("page", "section", "wiki_sha", "find", "text", "why")


def fingerprint(body):
    """A short hash of a section that ignores changes in spacing only."""
    return hashlib.sha256(" ".join(body.split()).encode()).hexdigest()[:16]


def apply(body, entries):
    """(text, applied, flagged) for one section. A flagged correction changes nothing: a person decides."""
    for entry in entries:
        missing = [field for field in FIELDS if field not in entry]
        if missing:
            raise ValueError(f"correction lacks {', '.join(missing)}: {entry}")
    original = fingerprint(body)
    applied, flagged = [], []
    for entry in entries:
        if entry["wiki_sha"] == original and entry["find"] in body:
            body = body.replace(entry["find"], entry["text"], 1)
            applied.append(entry)
        else:
            flagged.append(entry)
    return body, applied, flagged
