# Wiki builder

`pd2rx/tools/build_wiki.py content OUT [--wiki CHECKOUT]` writes `OUT/content.json` and `OUT/report.json`
(BRODIABLO/Diablo#2064). Numbers come from `files/data/` through `pd2rx/tools/item_database.py`. `--wiki` is a
checkout of the private pd2rX-wiki repository; the builder reads the commit named in `pd2rx/wiki/pin.txt`.
Without `--wiki` the build succeeds and `imported_text` is null.

`pd2rx/tools/build_wiki.py site OUT --wiki CHECKOUT` also writes the website to `OUT/site`; open `index.html` there. Use
an `OUT` outside the checkout or in an ignored folder such as `out/wiki`: the builder refuses any other, because output
is never committed.

## Content file

```
{schema_version,
 imported_text: null | {pin, license, license_url, sources: {wiki page: {url, revision, changed}},
                        menu: [{title, entries: [{target, label, source}]}]},
 topics: [{id, title, kind, all_page: {id, title, wiki_page, sections}, icons?: {sprite, frames},
           pages: [{id, title, label, wiki_page, imported_intro?, entries: [entry]}]}]}
```

`imported_intro` is `[{heading, blocks: [{depth, text}]}]`, the wiki's sections before the first entry; depth 0 is a
paragraph, 1 and more a list item.

Every entry has `name`, `corrections` (`{text, why, source, corrected}`) and, when the wiki text was read and has
the section, `imported`. Everything outside `imported` and `compared` builds from pd2rX alone.

- Runeword: `sockets`, `runes`, `required_level`, `variants` (`{types, excluded, lines: [{text, source}]}`).
  With the wiki, each variant has `compared`, the wiki's rows beside our lines: `{before, lines}` (indexes into
  the variant's `lines`; two when the wiki writes them as one), `{before, removed}`, or
  `{before, wiki, checked: false}` for a value only the wiki has ("not checked"). `before` is empty in a new
  runeword and on lines the wiki lacks. A wiki line marked "(Staves Only)" counts only for the variant it names.
  `imported` is `{order, notes, changelog}`.
- Druid Elemental skill: `skill_id`, `icon_frame`, `description`, `required_level`, `rows`
  (`{label, values, source}`, levels 1 to 60), `synergies` (`{skill, value, effect, source}`). `imported` is
  `{order, facts, rows, synergies, notes, changelog}`: a row has `checked: false` when only the wiki has it, or
  `replaced_by_pd2rx` with the wiki's old values; `synergies` are the ones only the wiki has; a note has `corrected`.

The report holds `imported_text`, `applied`, `flagged` (corrections), `differences` (wiki against tables) and
`unknown_properties`.

Lines are paired by meaning: add a wording the wiki and the game use for the same property to `SAME_WORDS` in
`pd2rx/tools/wiki/markup.py`. Never add one that hides a different number.

## Website

`pd2rx/tools/wiki/site/` reads the content file and nothing else, except the shipped sprite a topic names in `icons`. A
topic's `kind` picks the module that draws its entries (`RENDERERS` in `pd2rx/tools/wiki/site/__init__.py`). Topics
with the same `all_page` share one "All" page; its `sections` without a page are dimmed.

`pd2rx/tools/wiki/menu.py` holds the menu: the wiki's own menu page, minus `LEFT_OUT` and ladder pages, plus Warlock and
the pd2rX group. An entry links as soon as a page with its `target` as id exists, and is dimmed until then.

## In-game pages

`build_wiki.py game OUT --into DATA [--wiki CHECKOUT] [--button]` writes one panel per page into the mod data
folder DATA (`global/ui/layouts/pd2rx-wiki/`) and the two side frames. `--button`, or `PD2RX_WIKI_BUTTON=1`, adds
the pause menu's Wiki button; a run without it takes the button out again. The layouts are in `pd2rx/tools/wiki/game/`; a page over 1,000 widgets stops the build. A
synergy with an empty `skill` is a whole tooltip line: print its `effect` alone. Never print `corrections[].text`
in game: it can hold wiki table markup.

Two builds run it on `out/data`, after `tools/map_objects.py`:

- `tools/install.ps1 -Data`, the local install. It reads the wiki text only when `PD2RX_WIKI_CHECKOUT` names a pd2rX-wiki
  checkout.
- `.github/workflows/release.yml`, before the packs are made. It reads no wiki text, so releases have our numbers only.

The Wiki button is off by default in both. `tools/install.ps1 -WikiButton` or `PD2RX_WIKI_BUTTON=1` turns it on for a
local install. The release workflow passes no `--button` and empties the variable in its build step.
The pages are never committed.

## Add a topic

Write a module in `pd2rx/tools/wiki/topics/` with `build(context)` that returns a topic as above, and list it
in `TOPICS` in `pd2rx/tools/wiki/content.py`. Reuse a `kind`, or add its module to `RENDERERS`.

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
