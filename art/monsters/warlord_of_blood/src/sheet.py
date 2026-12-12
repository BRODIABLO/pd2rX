"""Run author sheet with native effects and the exported S2 clip name."""
import subprocess
import sys
from unittest.mock import patch

run = subprocess.run

def render(cmd, **kwargs):
    if "assetkit.view" in cmd and "render" in cmd:
        cmd = list(cmd) + ["--root", "casc"]
        index = cmd.index("--clip") + 1
        if cmd[index] == "skill2":
            cmd[index] = "attack2"
    return run(cmd, **kwargs)

if __name__ == "__main__":
    sys.argv[1:] = ["sheet", "--monster", "monster.json", "stage", "data", "sheet.png"]
    from assetkit.monster3d import author
    with patch.object(subprocess, "run", render):
        author.main()
