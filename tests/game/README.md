# Runtime game checks

Use the [game-check setup](../../docs/agents/game-check.md) to configure and lock a slot, install the mod or the named
fixture, and enter the game in a solo session. The status checks also need the toolkit's console harness.

Run from the toolkit checkout with `--path` set to this directory and `N` set to the locked slot. Supply the modules
that contain the checks you need, or list them in your testing config under `checks.modules`.

```powershell
py -3 testing/game_checks.py --path <repo>/tests/game --module core_rules_checks --module core_rules_skill_checks --module lightning_javelin_checks --module nova_orb_checks list
py -3 testing/game_checks.py --path <repo>/tests/game --module core_rules_checks run core-rules-loads --slot N
```

| Check | Setup and action | Evidence |
| --- | --- | --- |
| `core-rules-loads`, `items-installed`, `cube-installed` | Start with the current core-rules DLL installed. | Live `core-rules` console reply with the installation results. |
| `core-rules-no-crash` | For a shared run with other modules, load `core_rules_checks` last so this check runs after gameplay. | The game is running, the plugin has a load record, and there is no new crash artifact or plugin fault. |
| `bash-knockback` | Land at least 30 Bash hits in the current session on monsters that can be knocked back. | The live knockback counter is 30–70% of the hit count, around PD2's 50%. |
| `desecrate-corpses-hide` | Start with no Desecrate corpses awaiting expiry. Cast once on open ground within the first few seconds of the check. Leave the corpses alone. | Five new corpse-hide callbacks after the 25-second observation. |
| `corruption-one-press` | Put a magic ring and a Worldstone Shard in the cube. Press Transmute once while the check is running. | One new roll and one new outcome pass in the live counters. |
| `split-throw-client-cast` | Equip a throwing axe and put level 10 Split Throw on the right button. In the Split Throw fixture, the skill is named Double Throw. | Five new client axes from one click. |
| `double-throw-client-cast` | Equip a throwing axe and put Double Throw on the right button. | One new client axe from one click. |
| `combustion-cast` | Put Combustion on the right button and stand out of town. | One burst of 32 new client missiles. |
| `valkyrie-power-strike` | Summon a Valkyrie next to monsters. Let her fight within view throughout the check. | A new Valkyrie Power Strike client missile within 30 seconds. |
| `golem-count` | Set base Golem Mastery to 10, with no extra-golem items. Summon four Clay, Blood, or Fire Golems during the check. | The probe sees more than three distinct golems, with a peak of exactly three at once. |
| `lightning-bolt`, `lightning-fury` | Equip javelins and put the matching skill on the right button. The Lightning Javelin fixture allows town casts. | One new client missile per click. |
| `thunder-storm-nova` | Stand next to monsters with Thunder Storm inactive and on the right button. | Every observed strike makes a ring of 64 new client missiles. |

Use level 99 Hell saves per the slot rules. For cast checks, aim at clear ground by positioning the character before
the run. The check makes the right-click. For timed manual checks, perform the listed action only during the observation
window. Give the live counter checks a fresh game session when previous activity could affect the result.
