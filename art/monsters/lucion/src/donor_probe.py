# One-off: compare candidate donors by skeleton (wing/tail/leg bones) and the modes their state machine plays.
import os, sys, json, re
sys.path.insert(0, os.environ.get("D2R_TOOLKIT", "."))   # the toolkit checkout
from assetkit.monster3d import author, common
for d in sys.argv[1:]:
    try:
        author.prefetch(d)
        sk = author.donor_skeleton(d)
    except BaseException as e:
        print(d, "ERR", e); continue
    names = [b["name"] if isinstance(b, dict) else b[0] for b in (sk if isinstance(sk, list) else sk.get("bones", sk))] if not hasattr(sk, "names") else list(sk.names)
    low = [n.lower() for n in names]
    cnt = lambda *k: sum(any(x in n for x in k) for n in low)
    smp = common.D2R / "hd/character/enemy" / d / ("%s_state_machine.json" % d)
    modes = sorted(set(re.findall(r'"(?:name|state)"\s*:\s*"([A-Za-z0-9]{2})"', smp.read_text(errors="ignore")))) if smp.exists() else []
    anims = common.D2R / "hd/character/enemy" / d / "animation"
    clips = sorted(p.stem for p in anims.glob("*")) if anims.exists() else []
    print(f"{d}: bones {len(names)} wing {cnt('wing')} tail {cnt('tail')} leg/foot {cnt('leg','foot','toe','calf','thigh')}")
    print("   bones:", " ".join(names)[:600])
