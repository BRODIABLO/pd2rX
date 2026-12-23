# Loot filter for D2RLoader 1.4.2

`plugin/loot-filter/loot-filter.dll` is PD2R's `loot-filter 1.4.0+rev.1` with nine bytes changed (BRODIABLO/Diablo#1284).
PD2R builds it from private source, so pd2rX patches the DLL.

| | SHA-256 |
| --- | --- |
| PD2R's build | `b0208fe69084a9c4754620413737b2f0e85d76b65d0c72af05575b7c5aba838b` |
| pd2rX's build | `dc363ebf0d75b1f1a52f95da4c4daa88efc8ad74b05a885bc1e717db1cb11b8b` |

D2RLoader 1.4.2 sends three calls of the ground label function (`0x1FA9F0`) through D2RCore.

| File offset | Old bytes | New bytes | Why |
| --- | --- | --- | --- |
| `0x7F8D8` | `E8 06 38 CE FE` | `E8 8A 5D 91 02` | The start check of the call at `0x15171E5` expects 1.4.2's bytes |
| `0x7F8E0` | `E8 68 32 CE FE` | `E8 58 5E 91 02` | The same for the call at `0x1517783` |
| `0x20A12` | `48 8B 95 18 08 00 00` | `48 8B 95 98 08 00 00` | The label hook reads the game's return address from above D2RCore's stack frame (`0x80` bytes higher) |

The DLL fits this D2RLoader 1.4.2 build only. On another build the start check refuses and the filter stays off. Replace
it with PD2R's own DLL when that one starts on D2RLoader 1.4.2.
