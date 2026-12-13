"""Keep Rathma's generic Dead state reachable after Mephisto clip remapping."""


def bind_corpse(machine, spec, animations):
    clip = spec["modes"]["DD"]["clip"]
    weapon = spec["legacy"]["wclass"]
    for items, key in ((animations, "Name"), (machine["animations"], "name")):
        if sum(item[key] == clip for item in items) != 1:
            raise ValueError(f"Expected one DD clip named {clip} in both pack and state machine")

    def generic_state(mode):
        matches = [s for s in machine["states"] if s["modeId"] == mode
                   and s["skillIndex"] == -1 and s["stepIndex"] == 0]
        if len(matches) != 1:
            raise ValueError(f"Expected one generic state for monster mode {mode}")
        return matches[0]

    death, dead = generic_state(0), generic_state(12)
    if not any(edge["to"] == dead["stateId"] for row in machine["transitions"]
               if row["from"] == death["stateId"] for edge in row["settings"]):
        raise ValueError("Missing Rathma Death to Dead transition")
    dead["animationBindings"][weapon] = [clip]
