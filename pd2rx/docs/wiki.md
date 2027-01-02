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
 topics: [{id, title, kind, all_page?: {id, title, wiki_page, sections}, icons?: {sprite, frames},
           pages: [{id, title, label, wiki_page, toc?, imported_intro?, entries: [entry]}]}]}
```

`imported_intro` is `[{heading, blocks: [{depth, text, corrected, checked}]}]`, the wiki's sections before the first
entry; depth 0 is a paragraph, 1 and more a list item. In game, `pages.explanations` draws it and leaves unchecked
statements out.

Every statement only the wiki has carries `checked` (false until a correction or a "checked" entry settles it) and
`corrected`. `checked: false` is the work list of a page group; the website dims those statements.

Every entry has `name`, `corrections` (`{text, why, source, corrected}`) and, when the wiki text was read and has
the section, `imported`. Everything outside `imported` and `compared` builds from pd2rX alone.

- Runeword: `sockets`, `runes`, `required_level`, `variants` (`{types, excluded, lines: [{text, source}]}`).
  With the wiki, each variant has `compared`, the wiki's rows beside our lines: `{before, lines}` (indexes into
  the variant's `lines`; two when the wiki writes them as one), `{before, removed}`, or
  `{before, wiki, checked, corrected}` for a value only the wiki has. `before` is empty in a new
  runeword and on lines the wiki lacks. A wiki line marked "(Staves Only)" counts only for the variant it names.
  `imported` is `{order, notes, changelog}`.
- Druid Elemental skill: `skill_id`, `icon_frame`, `description`, `required_level`, `rows`
  (`{label, values, source}`, levels 1 to 60), `synergies` (`{skill, value, effect, source}`). A value of ours that is the same at every level is a row in `fixed`
  (`{label, value}`), drawn as one line in place of the wiki's fact of the same label. `imported` is
  `{order, facts, rows, synergies, notes, changelog}`: a row has `checked` when only the wiki has it, or
  `replaced_by_pd2rx` with the wiki's old values; `synergies` are the ones only the wiki has.

The report holds `imported_text`, `applied`, `flagged` (corrections), `differences` (wiki against tables) and
`unknown_properties`.

Lines are paired by meaning. A page group adds a wording the wiki and the game use for the same property to its own
`pd2rx/wiki/same_words/<group>.json`, a list of `[pattern, words]` (a regular expression on the lowercase line); the
pairs every group needs are `SAME_WORDS` in `pd2rx/tools/wiki/markup.py`. Never add one that hides a different number.

## Website

`pd2rx/tools/wiki/site/` reads the content file and nothing else, except the shipped sprites named in `icons`: a topic
names one sheet for its entries, and an entry with `icons: {sprite, frames}` of its own uses that instead, frame
`icon_frame` (0 when absent). The website cuts the picture and hands it to the renderer; an in-game renderer draws it
with `pages.icon_file`. A
topic's `kind` names the module there that draws its entries (`site/<kind>.py`). Topics
with the same `all_page` share one "All" page; its `sections` without a page are dimmed.

PD2R marks (BRODIABLO/Diablo#2221): `site` and `game` run the builder on the tables of the merged PD2R commit too
(`upstream` in `pd2rx/customizations.toml`; a tree without that file gets no marks) and marks what differs as new or
changed, with PD2R's value (`pd2r.py`). A renderer prints `{{pd2r..}}` tokens as they are (`new_mark` and `fact_mark`
in `site/page.py` and `game/pages.py`). The website's page shell and the in-game `plain` turn them into words; an
in-game cell too narrow for words shows `*` with a footnote (`footnotes`). Each marked page explains the mark once; in
game that block at the top also holds the register's words and "PD2R also has" (`headnotes`). The pages of our own
(kind `prose`) are not compared. The reference holds the same imported text and
corrections as our build, so on the zone and monster pages only what comes from the tables gets a mark. A topic's names must not depend on strings pd2rX renames, or the two builds do not
pair.

Pages of our own (BRODIABLO/Diablo#2214):

- `wiki_page: null` (on a page or an `all_page`): the PD2 wiki lacks it, so no "PD2 Wiki Page" tab and no credit of
  adapted text.
- A topic without `all_page` is prose: no "All" page and no list of siblings, and Contents stands below the lead.
- A page with `"toc": false` has no Contents box.
- A page with id `mainpage` is written as `index.html` and is what the pause menu's Wiki button opens. Without one,
  `index.html` is the list of the menu's groups.
- A renderer links to another page by its id (an `all_page` id too): `page.files[id]` is the file on the website,
  `topic["links"][id]` the panel in game.

The menu is the wiki's own menu page, minus `LEFT_OUT` and ladder pages (`pd2rx/tools/wiki/menu.py`), plus the pd2rX
group, third, and our entries from `pd2rx/wiki/menu/*.json`. An entry links as soon as a page with its `target` as id
exists, and is dimmed until then. An entry in `ALIASES` of `menu.py` opens another page while it has none of its own:
"Item Filtering" opens "Loot Filter" (BRODIABLO/Diablo#2222).

Each `menu/` file is a list of `{group, target, label, before?}`: `group` is a menu group's title, and `before` the target
of the entry it goes in front of (without it, the end of the group). The files are read in name order, so the menu does
not depend on which branch merged first. A `target` added twice stops the build.

## In-game pages

`build_wiki.py game OUT --into DATA [--wiki CHECKOUT] [--button]` writes one panel per page into the mod data
folder DATA (`global/ui/layouts/pd2rx-wiki/`) and the two side frames. `--button`, or `PD2RX_WIKI_BUTTON=1`, adds
the pause menu's Wiki button; a run without it takes the button out again. The layouts are in `pd2rx/tools/wiki/game/`; a page over 1,000 widgets stops the build (a content page with a `game_split`, {part: [section names]}, is drawn as one panel a part; the website keeps it whole). A
synergy with an empty `skill` is a whole tooltip line: print its `effect` alone. Never print `corrections[].text`
in game: it can hold wiki table markup.

Readability at 720p (BRODIABLO/Diablo#2132): numbers of neighbouring columns keep `MIN_GAP`, `~` is written
"about", the footer credits are 28 point light gold and Contents is one list from the top.

The menu (`game/groups.py`, BRODIABLO/Diablo#2067) is written out, because a release has no wiki text to read it from.
`MENU` holds every group and entry of `menu.py` plus our own; only written pages show. The current page's group is open,
and every other group is a button to its first page. An entry in `CLASS_PAGES` stands for a class: it opens the first
page whose topic has that `all_page`, and lists its trees while one of them is open. A new page whose id is not in
`MENU` stops the build: add its entry.

Contents entries come from a page's `Column.marks`, so a new page kind only adds its marks. Each entry sends
`PanelManager:OpenPanel:pd2rx-wiki/<Page>/<n>`, and the page holds an invisible widget `S<n>` as tall as the view at
section n. Any button may send that message, for another page too. Menu and Contents have their own scroll views.
A Contents name is never under `CONTENTS_SMALLEST` (24 points, BRODIABLO/Diablo#2249): a longer one wraps in the same
text widget, in as few lines as it takes, and its button covers them all.
A page grows by one widget for each written menu entry of its group and two for each group; with every planned page the
Druid Elemental page comes to 966 of 1,000 widgets (wiki text of 2026-12-31).

Two builds run it on `out/data`, after `tools/map_objects.py`:

- `tools/install.ps1 -Data`, the local install. It reads the wiki text only when `PD2RX_WIKI_CHECKOUT` names a pd2rX-wiki
  checkout.
- `.github/workflows/release.yml`, before the packs are made. It reads no wiki text, so releases have our numbers only.

The Wiki button is off by default in both. `tools/install.ps1 -WikiButton` or `PD2RX_WIKI_BUTTON=1` turns it on for a
local install. The release workflow passes no `--button` and empties the variable in its build step.
The pages are never committed.

`plugin/core-ui/wiki/wiki.cpp` keeps one page open: choosing a page closes the open one, and Esc or the red X closes the
wiki. It works on the `PanelManager:OpenPanel` and `ClosePanel` messages of panels named `pd2rx-wiki/...`, so a page needs
no entry there. The console command `core-ui` prints its counters.

For `/<n>` it gives `S<n>` the focus, which makes D2R scroll it into view (PluginSDK has no scroll call), and takes the
focus off again. On a page that is just opening this waits for the next UI update, together with the menu's scroll to its
current entry. Choosing another page or closing the wiki drops the wait.

D2R keeps a closed page's scroll position, so an opening without `/<n>` scrolls the page to its top: `S0` moves to the
view's top edge, gets the focus and moves back. A page without any section would keep its position.

## Pull request check

Wiki text is part of a change's definition of done. `pd2rx/tools/check_wiki.py --base origin/main [--wiki CHECKOUT]`
is the `Wiki` step of `pd2rx-ci`'s `register` job (BRODIABLO/Diablo#2068). It builds the content file for the merge base
and for the head, with the in-game pages and the website for the head, and names the sections that differ. It fails
when:

- the head's wiki does not build, an in-game page is over 1,000 widgets, or a link, anchor, picture or panel button
  leads nowhere;
- a new skill, runeword, unique, set item, base item, recipe or zone has no page. While its page group has a file in
  `pd2rx/tools/wiki/not_covered/` that names its kind, it is listed as "not covered yet" instead. The pull request that
  adds a group's pages deletes that file;
- numbers change in a section with explanations (or such a section goes), or plugin source or a shipped plugin DLL (or
  `.patch`) under `plugin/` or `pd2rx/companions/` changes, and the pull request neither changes a file under
  `pd2rx/wiki/` nor has a commit with a line `Wiki: none - <reason>`. A change to `pd2rx/wiki/updates.json` alone is no wiki text.

A change of only tests, docs, `*.md`, `.github/` and changelog fragments passes without a build. A PD2R sync (the
register's `upstream` moves) fails only when the wiki does not build or a link breaks; the rest is listed
(BRODIABLO/Diablo#2069 owns the sync rule). Without the wiki text (a fork has no deploy key, and a local run needs
`--wiki` or `PD2RX_WIKI_CHECKOUT`) the website is not built and only our corrections count as explanations; the
output says so.

## Next release

`build_wiki.py site` compares its tables with those of the latest pd2rX release (`--release auto`, the default, asks
GitHub; `--release TAG` and `--release none` do not). A value that differs is marked "next release" and shows the
released value. On item and table pages this covers each detail line, stat line and cell, new and removed items and
rows; entries of one name are paired with the release's most alike one. Every page names the commit and the release it was built from. While there is no release, pages say
so and nothing is marked.

## A page group's lane

Page groups are written side by side (BRODIABLO/Diablo#2173). A group creates its own files and deletes its own
`not_covered` file, so two group branches merge without a conflict. `<group>` is its name below; `<module>` is that name
with `_` for `-`. `ORDER` places its topics among the others in the content file. The menus have their own order.

| Ticket | `<group>` | `ORDER` |
|---|---|---|
| done | `runewords` | 100 |
| done | `druid-elemental` | 200 |
| #2070 | `class-skills` | 210 |
| #2071 | `caster-skills` | 220 |
| #2072 | `warlock-skills` (its menu file exists) | 230 |
| #2073 | `uniques-sets` | 300 |
| #2074 | `bases-affixes` | 400 |
| #2075 | `recipes` | 500 |
| #2076 | `zones-monsters` | 600 |
| #2077 | `mechanics` | 700 |
| #2078 | `pd2rx-features` (its menu file exists) | 800 |

In order:

1. Create `pd2rx/tools/wiki/topics/<module>.py` with `ORDER` and `build(context)`, which returns a topic as above. Every
   module there is read; there is no list to edit. A group with several topics makes `<module>_<part>.py` files with
   `ORDER` values counting up from its own. A shared helper's name starts with `_`.
2. Create `pd2rx/wiki/corrections/<group>.json`, a list of entries ([Add a correction](#add-a-correction)). Every `*.json`
   file there is read. One page's section belongs to one file: the build stops and names both.
3. Only for a menu entry the PD2 wiki's menu lacks, create `pd2rx/wiki/menu/<group>.json`, or add to it when it exists
   ([Website](#website)), and add the same entry to `MENU` in `game/groups.py` ([In-game pages](#in-game-pages)). A page
   whose id is already a menu `target` needs nothing.
4. Delete `pd2rx/tools/wiki/not_covered/<group>.toml`.
5. Put the group's tests in its own `pd2rx/tests/test_wiki_<module>.py`, its register entries in
   `pd2rx/customizations/wiki-<group>.toml` and its changelog line in `pd2rx/changelog.d/<ticket>-<group>.md`.
6. Build the site and the in-game pages, then run the [pull request check](#pull-request-check).

The test fixture root `pd2rx/tests/fixtures/wiki/root` holds only a few tables. It lacks `cubemain`, `uniqueitems`,
`setitems`, `sets`, `monstats`, `charstats`, `levels`, `magicprefix`, `magicsuffix` and `propertygroups`, so a topic
that needs one must catch the missing table: a topic returns no pages there.

A topic's `kind` picks how its entries are drawn. Reuse `skills` or `runewords` where it fits. A new `kind` is two new
files named after it, with no list to edit; a kind without them stops the build:

- `pd2rx/tools/wiki/site/<kind>.py`: `HEADING` (the heading level of an entry), `order(entries)`, `key(entries)` (the
  page's color key, as HTML) and `render(page, entry, picture)`, as in `skills.py`;
- `pd2rx/tools/wiki/game/renderers/<kind>.py`: `page(font, topic, page)`, which returns (menu group, menu label, title,
  `pages.Column`).

A skill kind that reuses the `skills` drawing has these (BRODIABLO/Diablo#2214):

- An entry without `imported` shows its `corrections[].text` as paragraphs on the website, never in game.
- A row of our own may carry `start` (0 for a hard-level table); without it the values start at level 1. A row that
  counts something other than levels carries `head` instead: what it counts, then its columns (`["Charges", "1", "2"]`).
- `pages.skill_page(font, page, icons, color_key=False)` leaves out the in-game color key; the website's key is the
  kind's own `key(entries)`.
- `topics/druid_elemental.py imported(context, entry, body, page=...)` reads another wiki page's section.

## A page group adds marks

What differs from PD2R in the tables needs nothing from a page group. Set `entry["key"]` where an entry's name is not
unique or is a string pd2rX renames, and in a renderer print `new_mark` and `fact_mark` where the comparison sets
`pd2r_new` and `pd2r_facts`. The website's heading mark, "PD2R also has" and `rules` are drawn for every kind; in game a renderer prints its
heading's `new_mark`, and the rest is drawn for it.

A change the tables do not show (a plugin rule, a right click) is written by its own register file, one `[[wiki]]`
table per page that has to say it (`pd2rx/tools/wiki/rules.py`):

```
[[wiki]]
page = "RWHelms"      # content page id
section = "Bulwark"   # an entry's name; "" is the page's lead
mark = "changed"      # or "new"
text = "..."          # short player words, a plain "-", never an em dash
pd2r = "..."          # PD2R's behavior, only and always with "changed"
```

`"new"` is only for what PD2R has nothing like: if PD2R does it another way, the mark is `"changed"`.

A change no page has to mention has one table with only `skip = "why"`: tools, CI, a fix players do not see, or numbers
the table marks already show. A rule without a page of its own goes to its topic page among the "pd2rX Features" pages (the file name in
`pd2rx/wiki/pages/pd2rx-features/` with spaces, as `Quality of Life`), section `""`.

A section that an existing page lacks stops the site build. A page that is not built yet is listed in `report.json` under
`unbuilt_rules`. `rules.problems` also names a changed register file without `[[wiki]]`, for the pull request check.

## Add a correction

Add an entry to the group's file in `pd2rx/wiki/corrections/` with `page`, `section` (the entry's name, or the heading of
an introduction), `wiki_sha`, `find`, `text` and `why`. An empty `text` leaves the statement out. To correct a fact or a
table row, put its whole line in `find` and `text`: the page then marks it as corrected. `wiki_sha` is `corrections.fingerprint(body)` of the section at the pinned commit:

```
python -c "import sys; sys.path.insert(0, 'pd2rx/tools'); from wiki import corrections, source; print(corrections.fingerprint(source.sections(source.page(sys.argv[1], open('pd2rx/wiki/pin.txt').read().strip(), 'Elemental Skills'), 2)['Hurricane']))" CHECKOUT
```

Runeword sections are heading level 3, skill sections level 2. When the section changes, the correction is listed
under `flagged` and not applied.

## Settle a statement that is right

A wiki statement our tables do not hold stays "not checked" until someone proves it. When it is right as it stands,
add an entry with `page`, `section`, `wiki_sha`, `checked` and `why` (the proof, never empty). `checked` is a list of
names: the label of a fact or table row, the full text of a runeword value, or the first words of a note or an
introduction line. The entry is flagged when the section changes or holds no statement of that name.

## Move the pin

Put the new full commit SHA of pd2rX-wiki in `pd2rx/wiki/pin.txt`, build, and review every `flagged` correction.

## Explanation being checked

A PD2R sync marks each section whose numbers it changed, and each new one, in `pd2rx/wiki/checking.json`
(BRODIABLO/Diablo#2069). The website and the in-game pages show "explanation being checked" there. A change to the section's corrections removes
the mark; when the text is right as it stands, delete its line. A sync resolved by hand runs
`python pd2rx/tools/mark_wiki.py --base origin/main` and commits the file. Each sync run keeps one `wiki-checking` ticket
in pd2rX listing the marks on main.
