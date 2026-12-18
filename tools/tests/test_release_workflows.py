"""Static guards of the publishing workflows (#2448): only a validated promotion merge on main may publish."""
import re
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
        # pd2rX: publish uses this repo's own token, never a feed token for PD2R's shared launcher feed
        self.assertIn("GH_TOKEN: ${{ github.token }}", publish)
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
        self.assertNotIn("bootstrap", job(self.release, "publish").replace("bootstrap gate", ""))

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
        self.assertRegex(publish, r'github_release\.py" \$v --assets \$d --commit \$env:GITHUB_SHA\n')

    def test_publish_refuses_an_existing_tag_and_a_failed_lookup(self):
        publish = job(self.release, "publish")
        self.assertIn("if ($code -eq 0) { throw", publish)
        self.assertIn("if ($out -notmatch 'HTTP 404') { throw", publish)
        # the refusal points to the doc's recovery path, never to a version bump (#2589)
        refusal = re.search(r'if \(\$code -eq 0\) \{ throw "([^"]*)"', publish).group(1)
        self.assertIn("never bump", refusal)
        self.assertIn("docs/process/maintainer-release.md, Retry and partial publication", refusal)
        doc = (WORKFLOWS.parents[1] / "docs" / "process" / "maintainer-release.md").read_text(encoding="utf-8")
        self.assertIn("**Retry and partial publication.**", doc)
        self.assertIn("Never rerun with a bumped version to get past a refused tag.", doc)

    def test_release_pr_base_defaults_to_next(self):
        text = (WORKFLOWS / "release-pr.yml").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"^  (\w+):", triggers(text), re.M), ["workflow_dispatch"])
        self.assertRegex(triggers(text), r"\n      base:\n(?:        \w+: .*\n)*?        default: next\n")

    def test_auto_publish_is_push_to_main_only_and_off_until_the_variable(self):
        self.assertEqual(triggers(self.auto).strip(), "push:\n    branches: [main]")
        detect = job(self.auto, "detect")
        self.assertIn("if: github.event_name == 'push' && github.ref == 'refs/heads/main' && "
                      "(vars.PD2R_AUTO_PUBLISH == '1' || vars.PD2R_AUTO_PUBLISH == 'dry-run')", detect)
        call = job(self.auto, "release")
        self.assertIn("if: needs.detect.outputs.release == 'true'", call)
        self.assertIn("uses: ./.github/workflows/release.yml", call)
        # anything but exactly "1" is a dry run
        self.assertIn("dry_run: ${{ vars.PD2R_AUTO_PUBLISH != '1' }}", call)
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
                      "sys.exit(key(\"HEAD\") <= key(\"HEAD^1\"))' || fail",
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
