# Map remaster: Codex generation runbook (#2922)

How a Codex lane paints guide sheets for the map remaster (#2842) with the Codex built-in image tool and files them
in the request cache. The tool is `tools/pd2_art_gen.py`; its docstring has the file layout. No paid API, no network
call from any tool: the only model call is the image tool, made by the Codex lane itself.

## Rules

- **One Codex lane at a time.** The weekly limit is per account; two lanes only split it.
- **At most 60 sheets a session.** Then record the end reading, exit, and let the orchestrator start a new session.
  The orchestrator may give a smaller count for the night; stop at whichever comes first.
- **Record the weekly-limit reading at start and end** (the percentage Codex shows for the weekly limit).
- **Resume by re-running the same command.** The request cache keys every sheet by its guide, mask and prompt; a sheet
  with a result is never listed again, so nothing is generated twice.
- **Every request keeps its prompt text** in `prompt.txt` next to its guide. Send that text exactly; never edit it.
- Never delete or overwrite anything under the store (`requests/`, `objects/`, `ledger.jsonl`). A lane that wants to
  stops and reports.
- Stop and report one line on any stop condition of the #2842 plan (section 8, filed with HR-01 #2918): limit share
  used up, reject rate over 40% across 30 sheets, three tool failures in a row, a request to waive a gate.

## Setup (PowerShell)

```powershell
$env:PD2R_25D_CACHE = 'C:\pd2r-cache\25d'   # the shared 2.5D cache: the maps' 1x exports and 4x upscales
$env:PD2R_ART_STORE = 'C:\pd2r-cache\art'   # request cache, raw sheets, ledger
$env:D2R_TOOLKIT    = '<toolkit worktree at toolkit.version>'
$plan  = 'tools/data/pd2_art/qualify.plan.json'   # the frozen plan the orchestrator names
$batch = 'ancestral-trial'                        # the batch the orchestrator names
$me    = '<your Codex session id>'             # exactly the name of your generated_images folder
```

The batch's maps must have been built once (`pd2_25d_install.py`), so their exports
and upscales are in the cache. The lane never builds or installs.

## Session

1. Start reading: `py -3 tools/pd2_art_gen.py ledger --event start --limit '<weekly %>' --session $me`
2. List the work: `py -3 tools/pd2_art_gen.py guide --plan $plan --batch $batch [--first N] --max 60`
   It writes any missing request and prints one JSON line per pending sheet: `sheet`, `request` (folder), `guide`,
   `prompt` (file). `--first N` limits the run to the batch's first N sheets, so the same command always means the
   same sheets; without it the whole batch is in scope.
   Before listing, `guide` imports any picture a stopped session left behind: for a request with a `call` line and no
   result, the one PNG the image tool saved in that call's own session folder, `--generated\<session>` (default
   `%USERPROFILE%\.codex\generated_images\<session>`), after that call. Other sessions' pictures are never used, so
   `--session` must be the Codex session id. A saved picture is therefore never asked for again. If it finds two candidates it stops: pick the
   right one and run `import` by hand.
3. For each line, in order, one at a time:
   - record the call first: `py -3 tools/pd2_art_gen.py call --request <request> --session $me`
     If you use a custom output folder, pass the same `--generated DIR` to `call` and `guide`. Each call records
     the PNG names present in its session folder and closes the previous call's window. Finish the pending request
     before changing the output folder. Recovery compares names
     because Windows can timestamp a new PNG before the call. Older ledger entries still use timestamps.
   - call the image tool with the guide as the only reference and the prompt file's text:
     `tools.image_gen__imagegen({prompt: <prompt.txt text>, referenced_image_paths: [<guide>], transparent_background: false})`
   - the tool saves the picture as `%USERPROFILE%\.codex\generated_images\<session>\exec-<id>.png`; import that file
     before the next call:
     `py -3 tools/pd2_art_gen.py import --request <request> --image <that png> --session $me`
   - `import` refuses a non-PNG, a picture that is not 3:2, a picture already filed for another sheet, and a second
     different result for one sheet. Read its message; never work around it.
4. After 60 imports (or the given count, or a stop condition): end reading
   `py -3 tools/pd2_art_gen.py ledger --event end --limit '<weekly %>' --session $me`, then exit.
5. Report one line: batch, sheets imported this session, still pending (the `guide` summary line), limit start and end.

A rerun of step 2 after all listed sheets are imported prints no lines, so that session generates nothing, but only
when the scope (`--first N`, or the whole batch) fits in one session's 60. A larger batch lists its next sheets
instead: Torajan Jungle has 97, so the second session gets the remaining 37.

## Where things are

| What | Where |
|---|---|
| Frozen plan (git) | `tools/data/pd2_art/<plan>.plan.json`, made from `<plan>.spec.json` (batches, maps, prompts) and `<plan>.tiles.tsv` |
| Request | `$env:PD2R_ART_STORE\requests\<2 hex>\<key>\`: `guide.png`, `mask.png`, `prompt.txt`, `request.json` (sheet, slots with tile key and guide box), `result.json` after import |
| Raw sheet | `$env:PD2R_ART_STORE\objects\sha256\<2 hex>\<sha>` (toolkit `assetkit.store`), untouched |
| Ledger | `$env:PD2R_ART_STORE\ledger.jsonl`: one line per import and per limit reading |
| Batch status | `$env:PD2R_ART_STORE\plans\<plan>\<batch>\status.json`, rewritten by each `guide` run |

Registration, colour lock and gates (#2921) read the results; a retry after a gate reject is a new request with a
changed prompt, made by that tool, not by this runbook.

## Making a plan (implementer, not the generation lane)

```powershell
py -3 tools/pd2_art_gen.py scan --map frozenriver1 --map frozenriver2 ... --out tools/data/pd2_art/<plan>.tiles.tsv
py -3 tools/pd2_art_gen.py plan --spec tools/data/pd2_art/<plan>.spec.json --tiles tools/data/pd2_art/<plan>.tiles.tsv --out tools/data/pd2_art/<plan>.plan.json
```

Each tile goes to the first batch whose maps draw it, onto six-slot sheets of one group (floor, wall with props and
lower walls, tree, roof). The plan is a pure function of the spec and the tile list (`tools/tests/test_pd2_art_gen.py`
rebuilds it byte for byte). Changing a prompt or the tile list changes the affected requests' keys: their sheets are
generated again, so freeze the plan before a batch starts.

## Gate rejects and owner-accepted tiles (#2925)

Registration fails a tile only on seam, halo or alpha; the offset, luma and dE00 readings stay in the row's
`report_only`, and a painting that sits up to 16 px off its cell is moved back onto it. A tile the owner accepts on one
named gate is listed in `tools/data/pd2_art/owner-accepted.json` (tile sha, gate, reason): its art is stored and the miss
is recorded in the row's `accepted`. Never a global waiver. A retry plan (`cistern-retry.*`) is a new plan of the rejected
tiles with a changed prompt, run as its own batch.

A painted rim (a brighter or darker line along a piece's left and right edges, where it meets its neighbour) is fixed
in registration, not by another generation: `pd2_art_register.keep_rim` matches each piece's edge columns to the 4x
cell's luma. It is on for every tile that is not a floor (#3018): #2973 (#2927) found that tall pieces come back from
the image tool with such rims, and the halo gate averages the whole edge band, so a thin line passes it. While the step
was opt-in, it left the Act 1 and Jungle joins with lines. Floors have `pad_floor_edges` and the seam gate instead.
One shift per depth left rims that vary row by row (Sanctuary arch 194, Throne 182, #3045), so a side whose first
visible column still reads as a line (blurred along y, more than 8 luma off on 24+ rows) then takes the rest row by
row, with depth counted from alpha 128 so the soft fringe does not dilute it. Sides without such a line keep their bytes.
`tools/tests/test_pd2_25d_art.py` fails on any piece row registered without it. Rows registered before #3018 keep their old art
until their sheet is registered again from its stored raw (provenance `keep_rim` false); that needs no generation.
