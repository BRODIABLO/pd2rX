"""Static guards of the publishing workflows (#2448): only a validated promotion merge on main may publish."""
import re
import subprocess
import sys
import unittest
from pathlib import Path

WORKFLOWS = Path(__file__).resolve().parents[2] / ".github" / "workflows"
# by hand, or called by release-auto.yml on main (workflow_ref names the caller): no other trigger may build or publish
EVENTS = ("(github.event_name == 'workflow_dispatch' || (github.event_name == 'push' && github.workflow_ref == "
          "format('{0}/.github/workflows/release-auto.yml@refs/heads/main', github.repository)))")


def job(text: str, name: str) -> str:
    """The lines of one job (2-space key under jobs:) up to the next job."""
    m = re.search(rf"^  {name}:\n(.*?)(?=^  [\w-]+:\n|\Z)", text.split("\njobs:\n", 1)[1], re.M | re.S)
    if not m:
        raise AssertionError(f"no job {name}")
    return m.group(1)


def triggers(text: str) -> str:
    return text.split("\non:\n", 1)[1].split("\npermissions:", 1)[0]


class ReleaseWorkflowTests(unittest.TestCase):
    release = (WORKFLOWS / "release.yml").read_text(encoding="utf-8")
    auto = (WORKFLOWS / "release-auto.yml").read_text(encoding="utf-8")

    def test_release_runs_by_hand_or_call_only_from_main_by_name(self):
        self.assertEqual(re.findall(r"^  (\w+):", triggers(self.release), re.M), ["workflow_dispatch", "workflow_call"])
        build = job(self.release, "build")
        self.assertIn(f"if: github.ref == 'refs/heads/main' && {EVENTS}\n", build)
        self.assertNotIn("default_branch", self.release)

    def test_dry_run_defaults_on_and_skips_the_whole_publish_job(self):
        for kind in ("workflow_dispatch", "workflow_call"):
            block = triggers(self.release).split(f"  {kind}:", 1)[1]
            self.assertRegex(block, r"dry_run:\n(?:\s+\w+: .*\n)*?\s+default: true")
        publish = job(self.release, "publish")
        self.assertIn(f"if: ${{{{ !inputs.dry_run && github.ref == 'refs/heads/main' && {EVENTS} }}}}\n", publish)
        self.assertRegex(publish, r"^    needs: build\n")
        self.assertIn("environment: release", publish)
        # only publish reads a secret; build has a read-only token
        self.assertEqual(self.release.count("secrets."), publish.count("secrets."))
        # pd2rX: publish uses the release token (BRODIABLO/Diablo#1302), never PD2R's feed token
        self.assertIn("GH_TOKEN: ${{ secrets.PD2RX_RELEASE_TOKEN }}", publish)
        self.assertNotIn("LAUNCHER_FEED_TOKEN", self.release)
        self.assertIn("contents: read", job(self.release, "build"))
        self.assertIn("permissions:\n  contents: read\n", self.release)

    def test_the_production_path_has_no_standalone_mpq_or_7z_step(self):
        # the standalone tooling stays optional (tools/standalone_package.py, its own size limits): never a release step
        for text in (self.release, self.auto):
            self.assertNotIn("standalone", text)
        self.assertNotIn("PD2R_STORMLIB", self.release)
        self.assertNotIn("\\pd2rX-$env:VERSION.7z", self.release)   # no complete archive to package

    def test_runs_on_the_pd2rx_runner_label(self):
        labels = re.findall(r"^    runs-on: (.*)$", self.release, re.M)
        self.assertEqual(labels, ["[self-hosted, windows, pd2rx]"] * 2)   # build and publish

    def test_there_is_no_packs_off_production_path(self):
        pr = (WORKFLOWS / "release-pr.yml").read_text(encoding="utf-8")
        for name, text in (("release.yml", self.release), ("release-auto.yml", self.auto), ("release-pr.yml", pr)):
            for word in ("--no-packs", "inputs.packs", "PACKS", "packs off", "schema 3", "--skip-launcher-validation"):
                self.assertNotIn(word, text, f"{name} offers a packs-off path")
        for name, text in (("release.yml", triggers(self.release)), ("release-pr.yml", triggers(pr))):
            self.assertNotIn("packs:", text, f"{name} has a packs input")
        self.assertNotIn("packs:", job(self.auto, "release"))
        self.assertIn("RESURRECTED_VALIDATE_RELEASE", job(self.release, "build"))   # the launcher's validator always runs
        self.assertIn("py -3 \"$env:D2R_TOOLKIT\\release\\release_validate.py\" dist", self.release)

    def test_the_precheck_runs_with_the_config_and_staging_follows_it(self):
        build = job(self.release, "build")
        self.assertIn("py -3 tools/release_precheck.py --config dist/release-stage.toml; if ($LASTEXITCODE)", build)
        self.assertNotIn("no --config", build)
        self.assertLess(build.index("tools/prepare_release.py"), build.index("release_precheck.py"))
        self.assertLess(build.index("release_precheck.py"), build.index("release\\stage.py"))

    def test_the_previous_release_is_not_found_through_latest(self):
        # Latest on BRODIABLO/pd2rX is no catalog: the previous manifest is pinned by the bootstrap gate, never looked up here
        self.assertNotIn("gh release view", self.release)
        self.assertNotIn("releases/download/$last", self.release)

    def test_the_bootstrap_input_defaults_to_false_and_auto_release_never_bootstraps(self):
        for kind in ("workflow_dispatch", "workflow_call"):
            block = triggers(self.release).split(f"  {kind}:", 1)[1]
            self.assertRegex(block, r"bootstrap:\n(?:\s+\w+: .*\n)*?\s+type: boolean\n(?:\s+\w+: .*\n)*?\s+default: false")
        self.assertNotIn("bootstrap", self.auto)   # the automatic path inherits the default: a first release is by hand

    def test_the_gate_runs_before_staging_and_pins_the_previous_manifest(self):
        build = job(self.release, "build")
        self.assertIn("id: gate", build)
        self.assertIn("py -3 tools/release_bootstrap_gate.py --bootstrap \"$env:BOOTSTRAP\" --github-output $env:GITHUB_OUTPUT", build)
        self.assertIn("BOOTSTRAP: ${{ inputs.bootstrap }}", build)
        self.assertLess(build.index("release_bootstrap_gate.py"), build.index("modkit build"))   # the cheap refusal comes first
        self.assertLess(build.index("release_bootstrap_gate.py"), build.index("release\\stage.py"))
        self.assertIn("PREVIOUS_MANIFEST: ${{ steps.gate.outputs.previous_manifest }}", build)
        self.assertIn('"--previous-manifest", $env:PREVIOUS_MANIFEST', build)
        self.assertIn("if ($env:PREVIOUS_MANIFEST)", build)
        self.assertEqual(build.count("--previous-manifest"), 1)
        # publish reads it once, to start the empty catalog (the gate has already refused a false first release)
        publish = job(self.release, "publish").replace("BOOTSTRAP: ${{ inputs.bootstrap }}", "", 1)
        self.assertNotIn("bootstrap", publish.replace("bootstrap gate", ""))

    def test_no_step_derives_the_previous_manifest_from_a_repositorys_latest(self):
        # BRODIABLO/Diablo#1301: the manifest comes from the gate's pinned feed pointer, never from a Latest lookup
        for path in sorted(WORKFLOWS.glob("*.yml")):
            text = path.read_text(encoding="utf-8")
            for word in ("releases/latest", "gh release view", "/releases/download/$last", "--latest"):
                self.assertNotIn(word, text, f"{path.name} looks up a release through Latest ({word})")
        # --previous-manifest is only ever fed from the gate's output
        for path in sorted(WORKFLOWS.glob("*.yml")):
            text = path.read_text(encoding="utf-8")
            for m in re.finditer(r"--previous-manifest[^\n]*", text):
                self.assertIn("$env:PREVIOUS_MANIFEST", m.group(0), f"{path.name}: {m.group(0)}")

    def test_nothing_in_the_workflow_makes_or_publishes_a_complete_archive(self):
        self.assertNotIn("complete 7z", self.release)
        self.assertNotIn("one 7z", self.release)
        publish = job(self.release, "publish")
        self.assertIn("RESURRECTED_VALIDATE_RELEASE", publish)   # the launcher's validator checks the pack set before the upload
        self.assertRegex(publish, r'github_release\.py" \$v --assets \$d --commit \$env:GITHUB_SHA @first\n')
        # only the first release may start an empty catalog: later, a missing feed.json is a lost one
        self.assertIn("BOOTSTRAP: ${{ inputs.bootstrap }}", publish)
        self.assertIn("""$first = @(); if ($env:BOOTSTRAP -eq 'true') { $first += '--init-feed' }""", publish)
        self.assertEqual(publish.count("--init-feed"), 1)

    def test_publish_refuses_an_existing_tag_and_a_failed_lookup(self):
        publish = job(self.release, "publish")
        self.assertIn("if ($code -eq 0) { throw", publish)
        self.assertIn("if ($out -notmatch 'HTTP 404') { throw", publish)
        self.assertLess(publish.index("if ($draft -and $draft -ne $env:GITHUB_SHA) { throw"),
                        publish.index("release\\github_release.py"))
        # the refusal points to the doc's recovery path, never to a version bump (#2589)
        refusal = re.search(r'if \(\$code -eq 0\) \{ throw "([^"]*)"', publish).group(1)
        self.assertIn("never bump", refusal)
        self.assertIn("docs/process/maintainer-release.md, Retry and partial publication", refusal)
        doc = (WORKFLOWS.parents[1] / "docs" / "process" / "maintainer-release.md").read_text(encoding="utf-8")
        self.assertIn("**Retry and partial publication.**", doc)
        self.assertIn("Never rerun with a bumped version to get past a refused tag.", doc)

    def test_only_the_publish_job_has_the_release_environment_and_the_release_token(self):
        # BRODIABLO/Diablo#1302, decision #1293: the token is stored in the release environment and no other job reads it
        jobs = re.findall(r"^  ([\w-]+):\n", self.release.split("\njobs:\n", 1)[1], re.M)
        self.assertEqual(jobs, ["build", "publish"])
        publish = job(self.release, "publish")
        self.assertRegex(publish, r"\n    environment: release\n")
        self.assertEqual(self.release.count("environment:"), 1)
        self.assertEqual(publish.count("secrets.PD2RX_RELEASE_TOKEN"), 1)
        self.assertEqual(self.release.count("secrets.PD2RX_RELEASE_TOKEN"), 1)
        self.assertNotIn("PD2RX_RELEASE_TOKEN", job(self.release, "build"))
        # the token is the job's gh credential: it writes BRODIABLO/pd2rX and the catalog release of resurrected-launcher
        self.assertRegex(publish, r"\n      GH_TOKEN: \$\{\{ secrets\.PD2RX_RELEASE_TOKEN \}\}\n")
        # github.token needs only to check out and read the artifact: no write scope left on it
        self.assertRegex(publish, r"\n    permissions:\n      contents: read( +#.*)?\n")
        self.assertNotIn("contents: write", self.release)
        for path in sorted(WORKFLOWS.glob("*.yml")):
            if path.name != "release.yml":
                self.assertNotIn("PD2RX_RELEASE_TOKEN", path.read_text(encoding="utf-8"), path.name)

    def test_the_build_job_mutates_nothing_on_github(self):
        # a dry run is the build job alone: it reads, it never creates, uploads or edits a release, tag or ref
        build = job(self.release, "build")
        for word in ("github_release.py", "gh release", "gh api -X", "--method", "git push", "git tag", "secrets."):
            self.assertNotIn(word, build)
        self.assertIn("GH_TOKEN: ${{ github.token }}  # read-only", build)
        self.assertEqual(build.count("GH_TOKEN"), 1)

    def test_missing_setup_fails_before_any_long_step_with_a_named_fix(self):
        build = job(self.release, "build")
        self.assertIn("- name: Release setup\n", build)
        step = build.split("- name: Release setup\n", 1)[1].split("\n      - ", 1)[0]
        for name in ("RESURRECTED_VALIDATE_RELEASE", "D2R_GAME", "D2R_TOOLKIT"):
            self.assertIn(f"vars.{name}", step)
            self.assertRegex(step, rf'throw "[^"]*\b{name}\b[^"]*(Settings|variable)[^"]*"')
        self.assertIn("MODKIT_GAME", step)
        self.assertIn("Test-Path", step)
        # before the gate (which names the fix for a missing catalog release), the toolkit pin, the plugin build and the stager
        for later in ("id: gate", "uses: ./.github/actions/pin-toolkit", "plugin\\build.ps1", "modkit build", "release\\stage.py"):
            self.assertLess(build.index("- name: Release setup"), build.index(later), later)
        # the catalog release: a missing one stops the gate with the command that creates it
        gate = (WORKFLOWS.parents[1] / "tools" / "release_bootstrap_gate.py").read_text(encoding="utf-8")
        self.assertIn("gh release create", gate)
        self.assertLess(build.index("id: gate"), build.index("modkit build"))

    def test_the_release_accepts_one_game_build_and_checks_it_first(self):
        # pd2rX supports one D2R build: the manifest labels it from release.toml, so the exe must be that build
        build = job(self.release, "build")
        self.assertNotIn("EXTRA_EXE", self.release)
        self.assertNotIn("--extra-game-exe", self.release)
        step = build.split("- name: Release setup\n", 1)[1].split("\n      - ", 1)[0]
        self.assertIn('"D2R.exe")).VersionInfo.FileVersion; if (-not $want -or $got -ne $want) { throw', step)
        # what the step expects is release.toml's build, spelled as the exe's FileVersion
        line = next(text for text in step.splitlines() if '"D2R.exe"' in text)
        code = line.split('py -3 -c "', 1)[1].split('"; $got', 1)[0]
        want = subprocess.run([sys.executable, "-c", code], cwd=WORKFLOWS.parents[1], capture_output=True, text=True, check=True)
        self.assertEqual(want.stdout.strip(), "3.4.95032")

    def test_publish_checks_the_token_before_it_touches_anything(self):
        publish = job(self.release, "publish")
        self.assertIn("- name: Release token\n", publish)
        step = publish.split("- name: Release token\n", 1)[1].split("\n      - ", 1)[0]
        self.assertRegex(step, r'if \(-not \$env:GH_TOKEN\) \{ throw "[^"]*PD2RX_RELEASE_TOKEN[^"]*release environment[^"]*" \}')
        self.assertIn("catalog.feed_repo", step)   # the feed repository comes from release.toml, not a second copy
        self.assertIn("BRODIABLO/resurrected-launcher", step)
        for later in ("actions/download-artifact", "pin-toolkit", "github_release.py", "gh release download"):
            self.assertLess(publish.index("- name: Release token"), publish.index(later), later)

    def test_the_published_and_the_previous_feed_are_kept_as_an_artifact(self):
        publish = job(self.release, "publish")
        previous = publish.index("- name: Previous catalog feed")
        release = publish.index("- name: GitHub release")
        published = publish.index("- name: Published catalog feed")
        keep = publish.index("- name: Keep the catalog feed")
        self.assertLess(previous, release)        # the rollback copy is taken before anything is published
        self.assertLess(release, published)
        self.assertLess(published, keep)
        self.assertIn("previous-feed.json", publish)
        self.assertIn("published-feed.json", publish)
        step = publish[keep:]
        self.assertIn("if: always()", step)       # a failed publish keeps the previous feed too
        self.assertIn("uses: actions/upload-artifact@v4", step)
        self.assertIn("name: catalog-feed", step)
        self.assertRegex(step, r"retention-days: (\d+)")
        self.assertGreaterEqual(int(re.search(r"retention-days: (\d+)", step).group(1)), 90)

    def test_release_pr_base_defaults_to_next(self):
        text = (WORKFLOWS / "release-pr.yml").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"^  (\w+):", triggers(text), re.M), ["workflow_dispatch"])
        self.assertRegex(triggers(text), r"\n      base:\n(?:        \w+: .*\n)*?        default: next\n")

    def test_auto_publish_is_push_to_main_only_and_off_until_the_variable(self):
        self.assertEqual(triggers(self.auto).strip(), "push:\n    branches: [main]")
        detect = job(self.auto, "detect")
        self.assertIn("if: github.event_name == 'push' && github.ref == 'refs/heads/main' && "
                      "(vars.AUTO_PUBLISH == '1' || vars.AUTO_PUBLISH == 'dry-run')", detect)
        call = job(self.auto, "release")
        self.assertIn("if: needs.detect.outputs.release == 'true'", call)
        self.assertIn("uses: ./.github/workflows/release.yml", call)
        # anything but exactly "1" is a dry run
        self.assertIn("dry_run: ${{ vars.AUTO_PUBLISH != '1' }}", call)
        self.assertNotIn("workflow_dispatch", self.auto)   # the manual path stays in release.yml
        self.assertIn("\npermissions:\n  contents: read\n", self.auto)
        self.assertNotIn("write", detect)
        # secrets reach only the called release workflow (where only publish reads them)
        self.assertEqual(self.auto.count("secrets"), 1)
        self.assertIn("secrets: inherit", call)

    def test_detect_requires_a_validated_two_parent_promotion(self):
        detect = job(self.auto, "detect")
        for guard in ('[ "$(git rev-parse HEAD)" = "$GITHUB_SHA" ]',
                      '"$(git rev-list --parents -n 1 HEAD | wc -w)" -ne 3',
                      "python tools/prepare_release.py --detect HEAD^1) || fail",
                      "\"$(git rev-parse 'HEAD^{tree}')\" = \"$(git rev-parse 'HEAD^2^{tree}')\" ] || fail",
                      "sys.exit(key(\"HEAD\") < key(\"HEAD^1\"))' || fail",
                      'rc=0; git ls-remote --exit-code --tags origin "refs/tags/v$v" > /dev/null || rc=$?',
                      '[ "$rc" -eq 2 ] || fail',
                      "for check in hosted-table-diff hosted-unit; do",
                      "commits/$head2/check-runs?check_name=$check&app_id=15368",
                      'select(.app.slug == "github-actions")',
                      'length > 0 and all(. == "success")',
                      '[ "$ok" = true ] || fail'):
            self.assertIn(guard, detect)
        # only a validated release sets release=true, at the very end
        self.assertEqual(detect.count("release=true"), 1)
        self.assertLess(detect.index("check_name=$check"), detect.index("release=true"))


if __name__ == "__main__":
    unittest.main()
