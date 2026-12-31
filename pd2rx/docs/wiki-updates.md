# Daily PD2 wiki updates

`.github/workflows/wiki-updates.yml` runs `pd2rx/tools/wiki_updates.py` once a day (BRODIABLO/Diablo#2079). It puts
the PD2 wiki's changed pages in a pull request of `BRODIABLO/pd2rX-wiki` and moves `pd2rx/wiki/pin.txt`.
[The wiki builder](wiki.md) reads that text.

**It is off.** Do not switch it on before the PD2 wiki's admins agree (BRODIABLO/Diablo#2080).

## Switch

`enabled` in `pd2rx/wiki/updates.json`. While it is not `true`, a scheduled or manual run stops before any request to
the wiki, any `git` or `gh` call and any use of the token. To stop the job, set it to `false` on `main`.

## What a run does

1. Reads `robots.txt` and follows it: a disallowed address, a redirect, any status but 200, or a cut answer ends the run
   with nothing changed. Requests are at least `delay_seconds` apart (longer when `Crawl-delay` says so) and carry
   `user_agent`, which names no person.
2. Reads the sitemap and keeps the pages whose time is later than the one in the wiki repository's `sitemap.json`
   (for a page not yet listed there: later than its revision in `index.json`). The sitemap's time also moves when a
   template changes, so it cannot be compared with revisions alone. New pages of the kinds the first import left out
   are never fetched.
3. When something changed, reads `Patch Notes` and the newest season page. If they are past `baseline`, it stops and
   opens one issue (label `wiki-updates-hold`) in `BRODIABLO/pd2rX`; it asks for nothing else.
4. Fetches the changed pages through the wiki's API, 20 to a request. Nothing is written until all have arrived.
5. Commits them on `updates/pd2-wiki` and opens or updates the pull request. The job owns that branch.
6. Merges it and moves the pin when the content file and website build from it, every correction applies, no page lost
   more than half its text and the pull request's checks passed. Otherwise the pull request says why and waits. A
   later run merges it once the reasons are gone, for example after a file in `pd2rx/wiki/corrections/` was updated.

The pin moves only when the text also builds against `main` as it is at that moment. If a person merges the pull
request, the next run moves the pin, provided the text builds with no flagged correction.
A run that cannot read the wiki fails, so its Actions run is red. The published website builds from pd2rX's `main`
and the pin, so it does not change.

## Limits

- The sitemap does not list `MediaWiki:Sidebar` (the menu): it is read again when `Main Page` changes. Season pages
  are read through `Patch Notes`: the newest whenever anything changed, the others when `Patch Notes` did.
- A page the wiki deletes stays in the imported text.

## When PD2's baseline moves

After a re-baseline (`pd2-baseline.json`), set `baseline.season` and `baseline.patch` to the last patch in the wiki's
patch notes that the new baseline contains, and `baseline.dll_sha256` to its `ProjectDiablo.dll` hash. Until then the
job holds. Close the hold issue yourself.

## Before switching on (BRODIABLO/Diablo#2082)

- The admins' agreement (BRODIABLO/Diablo#2080).
- A repository secret `PD2RX_WIKI_TOKEN` on `BRODIABLO/pd2rX`: a fine-grained token with Contents and Pull requests
  read and write on `BRODIABLO/pd2rX-wiki`, and Contents and Issues read and write on `BRODIABLO/pd2rX`.
- `sitemap` and `api` in `updates.json` checked against the live site and its `robots.txt`. A sitemap index downloaded
  on 2026-12-29 for the first import backs the `sitemap` address. The `api` address has never been requested or
  verified: it is the standard MediaWiki place. If `robots.txt` forbids the API, agree another way with the admins.
- Know that `BRODIABLO/pd2rX-wiki` has no checks of its own: the job's build is the only gate before a merge.
- Check that `baseline` still matches the installed PD2 baseline: it says Season 14 patch 2, the last patch the
  imported notes list.
- Turn `enabled` to `true`.
