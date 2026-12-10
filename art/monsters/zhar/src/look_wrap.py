# review look / review clips with the render subprocesses run through src/view_glow.py (own-model glow layers drawn).
# General. py -3 src/look_wrap.py <review args, e.g. look --work ... --unit ...>
import sys, json, subprocess, tempfile
from pathlib import Path
from assetkit.monster3d import review

ENTRY = str(Path(__file__).with_name("view_glow.py"))


def run_all(cmds, jobs=4):
    if not cmds:
        return
    n = -(-len(cmds) // jobs)
    with tempfile.TemporaryDirectory() as tmp:
        live = []
        try:
            for i in range(0, len(cmds), n):
                f = Path(tmp) / ("batch%d.json" % i)
                f.write_text(json.dumps([c[3:] for c in cmds[i:i + n]]), encoding="utf-8")
                live.append(subprocess.Popen([sys.executable, ENTRY, "batch", str(f)],
                                             stdout=subprocess.DEVNULL, stderr=subprocess.PIPE))
            for p in live:
                err = p.communicate()[1]
                if p.returncode:
                    raise SystemExit("render failed: %s" % err.decode(errors="replace")[-800:])
        finally:
            for p in live:
                if p.poll() is None:
                    p.kill(); p.wait()


review.run_all = run_all
review.look.__defaults__ = (run_all,)

review.main(sys.argv[1:])
