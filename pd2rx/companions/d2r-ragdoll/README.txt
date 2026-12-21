D2R RAGDOLL PHYSICS MOD
=======================

Author: 4Spartah
Version: 1.1.0
Edition: for D2RLoader

Ragdoll physics for Diablo II: Resurrected. Killed enemies fall as loose
bodies, lie where they land and keep reacting to what happens around them.
Scenery reacts too.


MAIN FEATURES
-------------

* Extra, directional hit reactions for over 500 monster types and bosses.
  The game shows a hit animation only on harder blows; the mod adds
  reactions to lighter hits too, so combat feels more responsive. The enemy
  leans away from the side the blow came from, at any angle. The added
  light-hit reactions are visual only: no stun, cut short by the enemy's
  own action.

* More than 2600 scenery models and world objects set up by hand, each with
  its own behaviour (hopping/shaking/getting carried by winds/getting
  knocked over/getting pushed by the walking hero, etc.)

* Skill-specific behaviour for all 8 hero classes.
  Over 60 skills have sets of rules of their own.

* Fresh kills and old corpses both react.
  - Fresh kills are thrown by the killing blow and bounce off walls and
    solid scenery.
  - Old corpses are thrown again by blasts, carried by winds, pushed aside
    by the walking hero, and slide into water, lava and chasms, where they
    sink or fall.

* Built for performance.
  The mod is already well optimised; how much the winds carry can be
  limited to gain more.


ALSO INCLUDED
-------------

* Over 1000 cloth and ornament chains on over 120 enemy models hang and
  trail from the body after death.
* Weapons and shields drop from the hands and react like the bodies.
* Barricades, towers and other structures break into pieces that react to
  blasts and winds.
* Opened chests can be knocked away and pushed by the hero.
* Physics runs at 120 steps per second and is drawn smoothly at any frame
  rate.
* Slow motion with zoom: the game's Zoom key zooms in, then runs the whole
  game in slow motion. It can be set to slow motion only, or to the plain
  zoom.
* Kill cam (experimental, off by default): after the last enemy on the
  screen dies in a bigger fight, the camera turns to its falling body in
  slow motion and comes back. See SETTINGS.


REQUIREMENTS
------------

* Diablo II: Resurrected, OFFLINE (single player) only.
* D2RLoader (https://github.com/D2RLoader).

Works with D2RLoader 1.3.1-beta. A newer version of D2RLoader may need an
updated mod.

The mod works only when the game is started through D2RLoader. It is a
D2RLoader plugin. Started the normal way, without D2RLoader, the game does
not load the mod and nothing changes.

The mod does not change the game's files or loot.


INSTALLATION
------------

This is the edition for D2RLoader alone. If you use D2RMM Custom, take the
edition for D2RMM Custom instead: that is the most convenient way, because
D2RMM Custom installs everything by itself.

1. Install D2RLoader.
2. Unzip the archive anywhere.
3. Copy the d2rloader folder from the archive into your Diablo II:
   Resurrected folder, the one that holds D2RLoader.exe. A d2rloader folder
   is already there: let Windows merge the two.
4. Start the game with D2RLoader.exe, as usual.

The mod is listed in the D2RLoader window, on the Extensions tab, under
Plugins. If it is not there, check in D2RLoader's settings that global
extensions are allowed.

The mod is one file, d2rloader\plugins\d2r-ragdoll.dll; this readme lies
beside it. When the game runs, the mod writes its log to
d2rloader\logs\d2r-ragdoll-mod.log.

To remove the mod, delete d2r-ragdoll.dll and this readme from
d2rloader\plugins, d2r-ragdoll.toml from d2rloader\config and
d2r-ragdoll-mod.log from d2rloader\logs.


SETTINGS
--------

The first time the game starts with the mod, the file
d2rloader\config\d2r-ragdoll.toml is created in the game's folder. Open it
with Notepad. Restart the game after changing it.

Updating from an earlier version? Your settings file is kept. When the game
starts, the mod adds the settings new in this version at the end of the
file, with their default values, and leaves your own lines as they are.

enabled (default: true)
    The whole mod on or off.

throw_strength (default: 100)
    How hard killed enemies, corpses and scenery are thrown, in percent of
    the normal strength (50 to 150). Lower it for a calmer ragdoll, raise it
    for a wilder one.

max_wind_corpses (default: 16)
    How many corpses one wind can carry at the same time (1 to 128).
    0 = winds do not carry corpses.

max_wind_scenery (default: 16)
    How many scenery pieces one wind can carry at the same time (1 to 128).
    0 = winds do not carry scenery.

max_wind_seconds (default: 3)
    How long one wind carries a corpse or a scenery piece, in seconds
    (3 to 30). They sink and slow down as the time runs out. 0 = as long as
    the wind lasts.

corpses_fall (default: true)
    Corpses slide into chasms, lava and water, where they sink or fall.
    Turn it off if you use skills that need a corpse (Find Item, Raise
    Skeleton, Revive and the like): corpses then stop at the edge and stay
    within reach.

whirlwind_carries (default: true)
    The barbarian's Whirlwind picks up corpses and scenery and carries them
    around. When off, it only pushes them aside.

I have done my best to keep the mod well optimised. If you still need more
performance, lowering these limits takes load off your computer and can
give real gains.

zoom_key (default: "zoom_slow_motion")
    What the game's Zoom key does (F by default, or the gamepad's zoom):
    "zoom_slow_motion" - the picture zooms in, then the whole game runs in
    slow motion; "slow_motion" - slow motion only, without zooming in;
    "zoom" - the game's own zoom only, at normal speed.

Experimental features. The kill cam is experimental and off by default:

kill_cam (default: false)
    After you kill the last enemy on the screen in a bigger fight (at least
    5 other corpses in view), the camera turns to the falling body in slow
    motion, then comes back. Moving your hero ends it at once.

kill_cam_orbit (default: true)
    During a kill cam shot the camera circles once around the body. When
    off, it only moves in and comes back.

kill_cam_pause_seconds (default: 60)
    The shortest time between two kill cam shots, in seconds (5 to 300).


KNOWN LIMITATIONS
-----------------

* Skills that need a corpse (for example the barbarian's Find Item) cannot
  be used on corpses that have fallen into a chasm, lava or water. To keep
  corpses within reach, set corpses_fall to false (see SETTINGS).

* The kill cam is experimental. During a shot the whole game runs in slow
  motion and the interface is hidden. Move your hero to end the shot at
  once.

Have fun! :)


LICENSE
-------

All rights reserved. This mod is the sole work of 4Spartah. You may download
it and use it for your own play. You may not re-upload it, share its files
elsewhere, modify it, convert it or use any part of it in other mods or
projects. No exceptions are made, so there is no need to ask.


DISCLAIMER
----------

This mod is not a trainer, a cheat or anything of the kind. It gives no
advantage and does not make the game easier. It only improves how the game
looks and feels, using nothing but the game's own assets.

This is an unofficial, fan-made mod. It is not affiliated with, endorsed by
or supported by Blizzard Entertainment. Diablo II: Resurrected is a
trademark of Blizzard Entertainment, Inc.
