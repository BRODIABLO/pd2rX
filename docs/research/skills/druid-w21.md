# Inferno and Arctic Blast ([W21](https://github.com/synpoox/pd2-resurrected/issues/96)): srvdo 182, cltdo 111, the channel take-over

Answers work item [W21](https://github.com/synpoox/pd2-resurrected/issues/96) ([#96](https://github.com/synpoox/pd2-resurrected/issues/96)). PD2 side from the baseline install `C:\Games\PD2\ProjectD2` (`ProjectDiablo.dll`, base
0x10000000; its table fill `0x1036ba20` writes cltdo n at `[0x105de71c] + n*4` and srvdo n at `[0x105de8fc] + n*4`),
D2R side from the 93847 dump (`ImageStamp 0x6ab3782c`). D2R's slots srvdo 182 and cltdo 111 are empty, so both keep
PD2's numbers.

PD2's rows (Inferno 41, Arctic Blast 230): srvstfunc 11, cltstfunc 15 (D2R's Inferno starts), calc1 range
(`min(ln12/2, 32)`, Arctic Blast 24), calc3 missiles (`min(2 + lvl/4, 5)`, Arctic Blast 2), srvmissilea / cltmissilea
the debuff missile.

## srvdo 182 (`0x103b4e40`)

1. A monster: vanilla srvdo 19 (`[0x105e25d0] + 0x4c`), D2R's Inferno (`0x554460`).
2. Otherwise: return 0 without a skill record, a current unit skill, srvmissilea, or a target point.
3. range = max(calc1, 1), count = max(calc3, 1).
4. `0x1037d860`: the target point moved to count/2 + 8 subtiles from the caster on the same line (doubles, truncated;
   unchanged when the target is on the caster).
5. `0x1037d780`: start and step of `count` points through that point at right angles to the aim: Multiple Shot's vector
   steps on caster - target (so the line runs the other way to D2R's srvdo 8). Under 2 subtiles PD2's code moves the
   squared length into y rather than 4 * y; the port keeps it (only reached when the target is on the caster).
6. One missile per point: flags 0x8020, owner and origin the caster, range (params +0x4c, D2R +0x5c) = range.
7. `0x1037a7c0 (game, unit)`: drops the caster's type 0 and 1 events (frame and mode end), moves its animation to the
   next whole frame and adds the frame events of the rest of the animation and a new mode end again. Not ported
   (`docs/deviations.md`).

## cltdo 111 (`0x103abce0`)

Same target, range and count, from cltmissilea. One seed roll first: when count > 1 and roll % 100 < 40 the line is
pushed count subtiles further. The rolls are the seed's new low dword taken as signed (`IDIV`, signed multiply by
the reciprocal), so a negative roll always passes both tests; the port keeps that. Per point a roll r: the flame is
drawn when r % count < 2, with range calc1 + r % 2 - 1.
PD2 also writes a velocity (missiles.txt Vel at 1.13c +0x9a, - 6 + r % 8, halved on the first point when over 2) but
its flags (0x8020) leave out 4; D2R's client create (`0x1b7760`) reads params velocity only with flag 4, so the flame
keeps Vel (D2R +0xc0), as in PD2. After each flame PD2 calls `0x103a45c0` (a D2Common pointer) with calc1 and the
missile; D2R's Inferno client (cltdo 24, `0x2203f0`) calls `0x34da60 (missile, MsAnimSpeed << 8 / calc1)` at the same
place, and the port does that. The ending matches cltdo 24 under state 12 (inferno): rewind the frame by 2, or set
+0x4c / +0x64; D2R does it only for other players, PD2 for every caster; the port keeps D2R's check. PD2's set
(`0x103abfae`: `push 1; push ebx; call 0x1030ab80`, #10542) puts the frame at 1 (1 << 8) and the speed at 0x500; D2R's
cltdo 24 sets frame 8, which with PD2's 8-frame sequence (#2028) is the end, so the port sets 1, and keeps D2R's speed
call (5, 0x500).

## The channel take-over (gate A)

[plrmodes.md](../../pd2/plrmodes.md) put PD2's gate A on D2R's `0x429d10`. That function is an entry of D2R's mode table
(`0x141d18fb8`, stride 0x18) that requests neutral with no skill. D2R's gate is `0x42bfb0 (game, unit, requested
mode, the request's unit skill or null, flag)`: 0 allow, 1 refuse, 4 buffer (D2R's queued input). It switches on the
current mode (+0xc) like PD2's, and hands a busy player (modes 7, 8, 10-16, 18) to `0x42d840` with the same arguments,
which holds D2R's frame windows, `seqinput`, Concentration and bear rolls. `0x42de40` (the queued-command mode entry)
calls `0x42d840` with the queued skill, `0x42ced0` with none.

PD2's gate A (`0x10373290`), after its uninterruptable (state 54), dead and "flag 0 allows" steps, reads the current
skill's srvdofunc: 182 allows any request whose skill has a record; 48 refuses a request whose skill's srvdofunc is 48
too and allows any other. core-rules hooks `0x42d840` (entry `48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18`) and
applies those two rules (except that a request for the held skill itself goes to D2R's gate, see below)
when the request carries a skill, the requested mode is not death or dead and the player is
not uninterruptable; everything else goes to D2R's code. The skill id comes from `0x33e080`, srvdofunc from skills
+0x4e. Not covered: D2R's `flag` is not PD2's (it lets a neutral or walk request through `0x42bfb0` only), so PD2's
"flag 0 allows" step has no place here, and the client's own input handling is left as D2R has it.

## Game check

`channel-cast`, `channel-client`, `channel-take-over` and `blade-fury-refused` (tag core-rules-w21), all passed on Slot7
(2026-11-03, level 95 characters, out of town in the Blood Moor):

- Arctic Blast level 20 held: 2 missiles of range 24 (calc3, calc1); the client drew 2 of 2 flames of range 24 and they
  show on screen.
- PD2's seqinput 3 kept D2R's client from ever calling cltdo 111: the client loops the sequence at the input frame,
  before its action frame (a hook on D2R's client do `0x216d20` saw Firestorm's calls, none for Arctic Blast). PD2 gets
  by with its event re-timing (`0x1037a7c0`); without it the rows kept D2R's seqinput 10. [#2028](https://github.com/synpoox/pd2-resurrected/issues/2028)
  gives them PD2's 8-frame sequence, whose frame 3 is the action frame, and PD2's seqinput 3.
- D2R re-sends a held skill every frame: with "182 allows any skill" applied to it, the channel restarted ~30 times a
  second (100 take-overs in 3 s). The held skill itself now goes to D2R's gate; another skill (Firestorm, by F-key swap
  mid-hold) took over at once.
- Blade Fury held: refusing its own per-frame re-request (PD2's rule applied to D2R's re-send) left one refusal and
  the channel did not go on; sent to D2R's gate instead, every re-request came back 4 (buffered) and the Assassin
  stayed in the channel. A Blade Fury of another row is still refused. An Attack swapped in mid-Blade Fury did not
  show in the log. No blades show yet: the fragment missile is [W32](https://github.com/synpoox/pd2-resurrected/issues/107)'s.

## The ice nova on death (pd2rX, BRODIABLO/Diablo#2166)

Read statically on 2027-01-01, not measured in game. PD2 side: the installed `ProjectDiablo.dll` (base 0x10000000).

- The monster death function `0x1037a3a0` calls `0x103796c0` before the stock death function. It skips the step for
  some bosses (switch `0x10378df0`; which classes skip is not read).
- `0x103796c0` is an either / or. A monster with state `poison_strike` takes the poison ring only
  ([BRODIABLO/Diablo#2269](https://github.com/BRODIABLO/Diablo/issues/2269)); else one with `arcticblast_debuff` fires
  skill 230's `srvmissileb` (`arcticblastexplode`), `Param4` (32) of them on every other of 64 directions, from the
  debuff's source at the debuff's level. The killer is not tested.
- 6x: PD2 rolls the skill's cold and takes `Param6 / 128` (768 / 128), as its tooltip states, but the ring
  `0x1036d2c0` never reads that value, so its missiles roll the skill's 1x. pd2rX deals the 6x (Vincent, 2027-01-01).
- Cast id: D2R keeps the next-hit delay by cast id, and a missile made through the SDK takes its owner's current one,
  which Arctic Blast's own missiles carry too. `plugin/core-rules/missile/death_ring.cpp` gives each ring a new id
  with D2RCore's `GenerateUnitCastId` and `SetUnitCastId`, so the skill's own hits do not shield a neighbour.
- Death signal: PluginSDK's unit-killed notice, which comes while the states are still on the monster. A timed state's
  end notice comes too late to tell the two debuffs apart.
- Radius: `Vel` 20 starts at 15/16 of a subtile per frame and `Accel` -1400 is taken off at every fifth path update, so a
  missile stops after 14 frames and 8.0 subtiles (5.33 yards). D2R's step was read from the game's code by the toolkit's
  `assetkit/fx/context.py`. PD2's row 958 has the same values, so the PD2 wiki's 4.89 yards fits neither game.
