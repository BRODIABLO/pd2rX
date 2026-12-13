import json
from pathlib import Path
m=json.loads(Path("monster.json").read_text())
m["hd_clips"]={"gethit":{"hd_length":.16,"frames":4}}
m["aliases"].update(attack2="attack1",cast="skill2")
Path("src/stagespec.json").write_text(json.dumps(m,indent=1))
