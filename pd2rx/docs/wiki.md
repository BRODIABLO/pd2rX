# Wiki builder

`pd2rx/tools/build_wiki.py content OUT [--wiki CHECKOUT]` writes `OUT/content.json` and `OUT/report.json`
(BRODIABLO/Diablo#2064). Numbers come from `files/data/` through `pd2rx/tools/item_database.py`. `--wiki` is a
checkout of the private pd2rX-wiki repository; the builder reads the commit named in `pd2rx/wiki/pin.txt`.
Without `--wiki` the build succeeds and `imported_text` is null. The website renderer is not written yet.

## Content file

```
{schema_version, imported_text: null | {pin, license},
 topics: [{id, title, pages: [{id, title, wiki_page, entries: [entry]}]}]}
```

Every entry has `name`, `corrections` (`{text, why, source, corrected}`) and, when the wiki text was read and has
the section, `imported`. Everything outside `imported` and `compared` builds from pd2rX alone.

- Runeword: `sockets`, `runes`, `required_level`, `variants` (`{types, excluded, lines: [{text, source}]}`).
  With the wiki, each variant has `compared`, the wiki's rows beside our lines: `{before, lines}` (indexes into
  the variant's `lines`; two when the wiki writes them as one), `{before, removed}`, or
  `{before, wiki, checked: false}` for a value only the wiki has ("not checked"). `before` is empty in a new
  runeword and on lines the wiki lacks. A wiki line marked "(Staves Only)" counts only for the variant it names.
  `imported` is `{order, notes, changelog}`.
- Druid Elemental skill: `skill_id`, `icon_frame`, `description`, `required_level`, `rows`
  (`{label, values, source}`, levels 1 to 60), `synergies` (`{skill, percent, source}`). `imported` is
  `{order, facts, rows, synergies, notes, changelog}`: a row has `checked: false` when only the wiki has it, or
  `replaced_by_pd2rx` with the wiki's old values; `synergies` are the ones only the wiki has; a note has `corrected`.

The report holds `imported_text`, `applied`, `flagged` (corrections), `differences` (wiki against tables) and
`unknown_properties`.

Lines are paired by meaning: add a wording the wiki and the game use for the same property to `SAME_WORDS` in
`pd2rx/tools/wiki/markup.py`. Never add one that hides a different number.

## Add a topic

Write a module in `pd2rx/tools/wiki/topics/` with `build(context)` that returns `{id, title, pages}`, and list it
in `TOPICS` in `pd2rx/tools/wiki/content.py`.

## Add a correction

Add an entry to `pd2rx/wiki/corrections.json` with `page`, `section` (the entry's name), `wiki_sha`, `find`,
`text` and `why`. `wiki_sha` is `corrections.fingerprint(body)` of the section at the pinned commit:

```
python -c "import sys; sys.path.insert(0, 'pd2rx/tools'); from wiki import corrections, source; print(corrections.fingerprint(source.sections(source.page(sys.argv[1], open('pd2rx/wiki/pin.txt').read().strip(), 'Elemental Skills'), 2)['Hurricane']))" CHECKOUT
```

Runeword sections are heading level 3, skill sections level 2. When the section changes, the correction is listed
under `flagged` and not applied.

## Move the pin

Put the new full commit SHA of pd2rX-wiki in `pd2rx/wiki/pin.txt`, build, and review every `flagged` correction.
