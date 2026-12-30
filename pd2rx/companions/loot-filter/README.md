# Loot filter for D2RLoader 1.4.2

`plugin/loot-filter/loot-filter.dll` is PD2R's `loot-filter 1.4.0+rev.1` with nine bytes changed (BRODIABLO/Diablo#1284).
PD2R builds it from private source, so pd2rX patches the DLL.

| | SHA-256 |
| --- | --- |
| PD2R's build | `09271c0827567a0f5aa2318c02fb7fa408c76f96fb67dd210ec0aef93ffd2dbe` |
| pd2rX's build | `1903cd8a116090fd3ee14e07b927bab28e140616a2b67864368ceb6402f561e9` |

D2RLoader 1.4.2 sends three calls of the ground label function (`0x1FA9F0`) through D2RCore.

| File offset | Old bytes | New bytes | Why |
| --- | --- | --- | --- |
| `0x7FAF8` | `E8 06 38 CE FE` | `E8 8A 5D 91 02` | The start check of the call at `0x15171E5` expects 1.4.2's bytes |
| `0x7FB00` | `E8 68 32 CE FE` | `E8 58 5E 91 02` | The same for the call at `0x1517783` |
| `0x20D42` | `48 8B 95 18 08 00 00` | `48 8B 95 98 08 00 00` | The label hook reads the game's return address from above D2RCore's stack frame (`0x80` bytes higher) |

The DLL fits this D2RLoader 1.4.2 build only. On another build the start check refuses and the filter stays off. Replace
it with PD2R's own DLL when that one starts on D2RLoader 1.4.2.
