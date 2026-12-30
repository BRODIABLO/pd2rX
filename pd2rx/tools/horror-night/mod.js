// A Darker Atmosphere, with Castalia's "Heart of Darkness": each area has a fixed darkness, storm
// strength and sound level that builds toward the end of its act (BRODIABLO/Diablo#1472).
// The look is all in the HD lighting profiles (data/hd/env/vis). The rest is data for the
// A Darker Atmosphere plugin: the lightning bolt, the falling ice and a table of levels.
// The lighting looks and the zone values are ported from Castalia's tools/mod_builder/atmosphere.py
// (github.com/grant0711/d2r-castalia, 696b86fd, MIT), with pd2rX's lighter night (options.json).
const FAMILIES = ["act1_barracks", "act1_campfire", "act1_catacombs", "act1_cathedral", "act1_caves", "act1_court", "act1_crypt", "act1_outdoors", "act1_tristram", "act2_arcane", "act2_bigcliff", "act2_maggot", "act2_outdoors", "act2_palace", "act2_palace_cells", "act2_palace_clean", "act2_ruin", "act2_sewer", "act2_tomb", "act2_town", "act3_docktown", "act3_jungle", "act3_jungle_dungeon", "act3_kurast", "act3_kurast_stone_tile", "act3_sewer", "act3_spider", "act3_temple", "act3_travincal", "act4_diab", "act4_fort", "act4_lava", "act4_mesa", "expansion_baallair", "expansion_baallair_throneroom", "expansion_icecave", "expansion_mountaintop", "expansion_ruins", "expansion_ruins_snow", "expansion_siege", "expansion_siege_town", "expansion_town", "expansion_wildtemple", "expansion_wildtemple_tempenter", "uberarreatsummit"];
const SINGLES = ["act1_barracks_desecrated", "act1_catacombs_desecrated", "act1_caves_desecrated", "act1_court_desecrated", "act1_crypt_desecrated", "act1_outdoors_desecrated", "act1_outdoors_interior01_vis", "act2_arcane_desecrated", "act2_maggot_desecrated", "act2_palace_cells_desecrated", "act2_palace_desecrated", "act2_sewer_desecrated", "act2_tainted_sun", "act2_tomb_desecrated", "act2_town_desecrated", "act2_town_interior_vis", "act3_docktown_desecrated", "act3_jungle_dungeon_desecrated", "act3_sewer_desecrated", "act3_spider_desecrated", "act3_temple_desecrated", "act3_travincal_desecrated", "act4_fort_interior_vis", "act4_lava_desecrated", "act4_mesa_desecrated", "denofevil_vis", "diabloappears_vis", "expansion_baallair_throneroom_desecrated", "expansion_icecave_desecrated", "expansion_mountaintop_desecrated", "expansion_siege_desecrated", "expansion_wildtemple_desecrated", "expansion_wildtemple_tempenter_desecrated", "uberarreatsummit_desecrated", "visbox_act1_cathedral_vis", "visbox_docktown_interior01_vis", "visbox_harrograth_vis", "visbox_kurast_hut_ambient_vis", "visbox_kurast_temple_ambient_vis", "visbox_monastry_vis", "visbox_tempenter_darkness_vis", "visbox_tempenter_roof_vis", "visbox_tower_vis"];
const TOWNS = ["act2_town", "act3_docktown", "act4_fort", "expansion_town", "expansion_siege_town"];
// outdoor lighting families that get permanent weather
const INDOOR = ['act1_barracks', 'act1_catacombs', 'act1_cathedral', 'act1_caves', 'act1_crypt', 'act2_arcane', 'act2_maggot', 'act2_palace', 'act2_palace_cells', 'act2_palace_clean', 'act2_sewer', 'act2_tomb', 'act3_jungle_dungeon', 'act3_sewer', 'act3_spider', 'act3_temple', 'expansion_baallair', 'expansion_baallair_throneroom', 'expansion_icecave', 'expansion_wildtemple'];
const ACT1_OUTDOOR = ['act1_outdoors', 'act1_court', 'act1_tristram'];
// outdoor families whose lighting carries the rain or snow overlay
const RAIN = ['act1_outdoors', 'act1_court', 'act1_tristram', 'act3_jungle', 'act3_kurast', 'act3_kurast_stone_tile', 'act3_docktown', 'act3_travincal'];
const SNOW = ['expansion_siege', 'expansion_siege_town', 'expansion_town', 'expansion_mountaintop', 'expansion_ruins', 'expansion_ruins_snow', 'expansion_wildtemple_tempenter', 'uberarreatsummit'];
const RAIN_VFX = 'data/hd/vfx/particles/env/common/weather/Rain.particles';
const SNOW_VFX = 'data/hd/vfx/particles/env/common/weather/Snow.particles';
const DESERT = ['act2_town', 'act2_outdoors', 'act2_ruin', 'act2_bigcliff'];
const ASH = ['act4_mesa', 'act4_lava', 'act4_diab'];
const LAVA_GLOW = ['act4_lava', 'act4_diab', 'act4_fort'];
const MONSOON = ['act3_jungle', 'act3_kurast', 'act3_kurast_stone_tile', 'act3_docktown', 'act3_travincal'];
const ALPINE = ['expansion_town', 'expansion_siege_town', 'expansion_siege', 'expansion_ruins', 'expansion_ruins_snow'];
// The plugin holds the renderer on a pair of these stages and blends between the two (UpdateSky in
// plugin/horror-night/horror_night.cpp). What each stage holds:
//   dawn2, dusk1, night  the dark look
//   dusk2                bright daylight
//   day                  Act 1: bright daylight, also the lightning flash; Acts 2, 4 and 5: the storm
//   Act 3 (MONSOON)      dawn1 the flash, dawn2 dark, day the monsoon, dusk1 the monsoon lit by
//                        lightning, dusk2 bright, night dark
// Act 1 blends dawn2 and day, Act 3's open country dusk2 and night, every other area dusk1 and dusk2.
// These, the plugin and the heartOfDarkness=1 flag in levels.tsv change together.
const STAGES = ['dawn1', 'dawn2', 'day', 'dusk1', 'dusk2', 'night'];

const lightKeep = 1 - Math.min(Math.max(config.lightCut, 0), 95) / 100; // of the vanilla night's light
const monsterKeep = Math.min(Math.max(config.monsterVisibility, 0), 400) / 100;
const lightningOn = config.lightning !== false;
const flashOn = lightningOn && config.skyFlash !== false;
const sandOn = config.sandstormEnabled !== false;
const ashOn = config.ashstormEnabled !== false;
const blizzardOn = config.blizzardEnabled !== false;
const iceOn = blizzardOn && config.blizzardIce !== false;
const monsoonOn = config.monsoonEnabled !== false;

// [darkness, storm] of each open zone, percent. Any level not listed is [100, 0]: dark and calm.
const ZONES = new Map([
  // Act 1
  [1, [0, 0]], // Rogue Encampment
  [2, [0, 0]], // Blood Moor
  [3, [10, 0]], // Cold Plains
  [4, [22, 15]], // Stony Field
  [5, [45, 50]], // Dark Wood
  [17, [50, 25]], // Burial Grounds
  [6, [60, 65]], // Black Marsh
  [7, [75, 75]], // Tamoe Highland
  [26, [86, 85]], // Monastery Gate
  [27, [94, 92]], // Outer Cloister
  [32, [100, 100]], // Inner Cloister
  [38, [100, 100]], // Tristram
  [39, [0, 0]], // Moo Moo Farm
  // Act 2
  [40, [0, 0]], // Lut Gholein
  [41, [0, 0]], // Rocky Waste
  [42, [0, 0]], // Dry Hills
  [43, [0, 0]], // Far Oasis
  [44, [0, 60]], // Lost City (the game's own Tainted Sun darkens it)
  [45, [0, 60]], // Valley of Snakes
  [46, [100, 100]], // Canyon of the Magi
  // Act 3
  [75, [0, 0]], // Kurast Docks
  [76, [15, 20]], // Spider Forest
  [77, [35, 35]], // Great Marsh
  [78, [75, 55]], // Flayer Jungle
  [79, [82, 70]], // Lower Kurast
  [80, [88, 80]], // Kurast Bazaar
  [81, [92, 90]], // Upper Kurast
  [82, [96, 95]], // Kurast Causeway
  [83, [100, 100]], // Travincal
  // Act 4
  [103, [100, 0]], // Pandemonium Fortress
  [104, [78, 44]], // Outer Steppes
  [105, [85, 56]], // Plains of Despair
  [106, [91, 68]], // City of the Damned
  [107, [96, 76]], // River of Flame
  [108, [100, 80]], // Chaos Sanctuary
  // Act 5
  [109, [0, 15]], // Harrogath
  [110, [0, 15]], // Bloody Foothills
  [111, [15, 25]], // Frigid Highlands
  [112, [30, 35]], // Arreat Plateau
  [117, [100, 90]], // Frozen Tundra
  [120, [100, 100]], // Arreat Summit
  [121, [100, 95]], // Nihlathak's Temple
  [136, [100, 100]], // Uber Tristram
  [137, [100, 100]], // Colossal Summit
  // pd2rX's own maps built from an act's open country: the values of the darkest zone with that weather
  [140, [96, 76]], // Lava, as the River of Flame
  [142, [100, 100]], // Outdoor (jungle), as Travincal
  [143, [100, 90]], // Snow, as the Frozen Tundra
  [144, [100, 90]], // Siege, as the Frozen Tundra
  [154, [100, 80]], // Mesa, as the Chaos Sanctuary
  [155, [100, 100]], // Desert, as the Canyon of the Magi
  [156, [100, 100]], // Wilderness, as the Inner Cloister
  [157, [100, 100]], // Kurast, as Travincal
]);
// pd2rX's open levels that stay at [100, 0] on purpose: boss arenas, where the storm would hide
// what the boss does, and the painted (2.5D) maps, whose light is in their pictures.
const CALM = new Set([145, 146, 147, 148, 149, 150, 151, 180, 181, 186, 188, 189, 190, 192, 194, 195, 196, 177, 199, 201, 204, 205, 206, 225, 226, 229]);
// How much of the storm outside is heard, by how deep an indoor level lies: 85 at ground level, 65
// one level down, 25 two down, 0 deeper. Open zones 100; any other level 65.
const SOUND = new Map();
for (const id of [20, 28, 33, 50]) SOUND.set(id, 85);
for (const id of [13, 14, 15, 16, 22, 30, 35, 48, 52, 57, 59, 61, 63, 87, 89, 93, 101, 114, 116, 119, 123, 129]) SOUND.set(id, 25);
for (const id of [23, 24, 25, 31, 36, 37, 49, 53, 54, 60, 64, 73, 74, 90, 91, 102, 124, 125, 126, 127, 130, 131, 132, 133, 134, 135]) SOUND.set(id, 0);
const soundOf = (id) => (ZONES.has(id) ? 100 : SOUND.has(id) ? SOUND.get(id) : 65);

const visPath = (name) => 'hd\\env\\vis\\' + name + '.json';
const copy = (value) => JSON.parse(JSON.stringify(value));
const round = (value) => Math.round(value * 1e5) / 1e5;
const isNumber = (value) => typeof value === 'number';

function entity(def, name) {
  return (def.entities || []).find((e) => e.name === name);
}

function visData(def) {
  const e = entity(def, 'vis_data');
  return e && e.components[0];
}

function light(def, name) {
  const e = entity(def, name);
  return e && e.components.find((c) => c.type === 'DirectionalLightDefinitionComponent');
}

// Every look keeps the entity ids and the name of the file it replaces.
function keepIds(out, original) {
  (original.entities || []).forEach((e, i) => {
    if (out.entities[i] && out.entities[i].name === e.name) out.entities[i].id = e.id;
  });
  if (original.name) out.name = original.name;
}

// The dark look: the vanilla night with less light. Castalia also caps the key and ambient light;
// pd2rX does not, or the real cut would be far more than lightCut.
function darken(def, radiusScale) {
  const data = visData(def);
  if (data) {
    if (isNumber(data.iblIntensity)) data.iblIntensity = round(data.iblIntensity * lightKeep);
    // the light every unit carries; its reach follows the unit's light radius
    if (isNumber(data.playerUnitLightDistanceScaler)) data.playerUnitLightDistanceScaler = round(data.playerUnitLightDistanceScaler * radiusScale);
  }
  for (const name of ['global_key_light', 'global_fill_light', 'global_back_light']) {
    const l = light(def, name);
    if (l && isNumber(l.power)) l.power = round(l.power * lightKeep);
  }
  // these two light monsters no matter how dark the area is
  for (const name of ['monster_fill_light', 'monster_back_light']) {
    const l = light(def, name);
    if (l && isNumber(l.power)) l.power = round(l.power * monsterKeep);
  }
}

// Distance fog and a low ground fog, in a dark blue-grey so it swallows light instead of glowing.
// Never thins fog an area already has.
function addFog(def, amount) {
  const data = visData(def);
  if (!data) return;
  const dark = { x: 0.16, y: 0.19, z: 0.25 };
  if (isNumber(data.depthFogDensity)) {
    if (data.depthFogDensity <= 0) data.depthFogColor = { ...dark };
    data.depthFogDensity = round(Math.max(data.depthFogDensity, 0.9 * amount));
  }
  if (isNumber(data.heightFogDensity)) {
    if (data.heightFogDensity <= 0) {
      data.heightFogColor = { ...dark };
      if (!(data.heightFogPlane > 0)) data.heightFogPlane = 5;
    }
    data.heightFogDensity = round(Math.max(data.heightFogDensity, amount));
  }
}

// Rain or snow in the lighting profile's own screen-space effect slot, when it is empty.
function addWeather(def, family) {
  const vfx = RAIN.includes(family) ? RAIN_VFX : SNOW.includes(family) ? SNOW_VFX : null;
  const data = visData(def);
  if (!vfx || !data || data.screenspaceVfx) return;
  data.screenspaceVfx = vfx;
  if (def.dependencies && Array.isArray(def.dependencies.particles) && !def.dependencies.particles.some((p) => p.path === vfx)) {
    def.dependencies.particles.push({ path: vfx });
  }
}

// Lit by lightning: cold and bright, never dimmer than the dark look it flashes over.
function makeFlash(def) {
  const data = visData(def);
  if (data) data.iblIntensity = Math.max(config.flashAmbient / 100, data.iblIntensity || 0);
  const key = light(def, 'global_key_light');
  if (key) {
    key.power = Math.max(config.flashBrightness, key.power || 0);
    key.color = { x: 0.78, y: 0.86, z: 1.0 };
  }
}

// The height of a storm: fog in the storm's colours closes in, the wind is at its hardest and your
// light reaches less far.
const STORMS = {
  monsoon: { far: { x: 0.1, y: 0.15, z: 0.13 }, low: { x: 0.2, y: 0.28, z: 0.24 }, key: { x: 0.55, y: 0.75, z: 0.68 }, thick: 0.55 },
  blizzard: { far: { x: 0.3, y: 0.33, z: 0.38 }, low: { x: 0.44, y: 0.48, z: 0.55 }, key: { x: 0.62, y: 0.74, z: 1.0 }, thick: 0.55 },
  sand: { far: { x: 0.34, y: 0.1, z: 0.05 }, low: { x: 0.42, y: 0.14, z: 0.07 }, key: { x: 0.95, y: 0.42, z: 0.19 }, thick: 0.72 },
  ash: { far: { x: 0.2, y: 0.12, z: 0.09 }, low: { x: 0.42, y: 0.2, z: 0.1 }, key: { x: 1.0, y: 0.5, z: 0.25 }, thick: 0.55 },
};
function makeStorm(def, look) {
  const data = visData(def);
  if (!data) return;
  if (isNumber(data.depthFogDensity)) {
    data.depthFogColor = { ...look.far };
    data.depthFogDensity = round(Math.max(data.depthFogDensity, 1 + 2.5 * look.thick));
  }
  if (isNumber(data.heightFogDensity)) {
    data.heightFogColor = { ...look.low };
    data.heightFogDensity = round(Math.max(data.heightFogDensity, 0.5 + 1.5 * look.thick));
    if (!(data.heightFogPlane > 0)) data.heightFogPlane = 5;
  }
  if (isNumber(data.windScale)) data.windScale = 1.5; // the strongest any vanilla area uses
  if (isNumber(data.playerUnitLightDistanceScaler)) data.playerUnitLightDistanceScaler = round(data.playerUnitLightDistanceScaler * (1 - 0.25 * look.thick));
  const key = light(def, 'global_key_light');
  if (key) key.color = { ...look.key };
}

// The deep red sandstorm has its own light on top of the storm's fog.
function makeSandstorm(def) {
  makeStorm(def, STORMS.sand);
  const data = visData(def);
  if (data && isNumber(data.iblIntensity)) data.iblIntensity = 0.24;
  if (data && isNumber(data.playerUnitLightDistanceScaler)) data.playerUnitLightDistanceScaler = 0.9;
  const key = light(def, 'global_key_light');
  if (key && isNumber(key.power)) key.power = 14;
  const fill = light(def, 'global_fill_light');
  if (fill && isNumber(fill.power)) {
    fill.power = 3;
    fill.color = { x: 0.82, y: 0.28, z: 0.14 };
  }
}

// Bright, open daylight for zones with little or no darkness: the vanilla day lifted, with its haze cleared.
function brighten(def, family) {
  const desert = DESERT.includes(family);
  const alpine = ALPINE.includes(family);
  const frontier = family === 'act1_outdoors';
  const data = visData(def);
  if (data) {
    if (isNumber(data.iblIntensity)) data.iblIntensity = round(desert ? Math.max(0.75, data.iblIntensity * 2) : alpine ? Math.max(1.05, data.iblIntensity * 1.4) : data.iblIntensity * 1.4);
    if (isNumber(data.depthFogDensity)) data.depthFogDensity = round(Math.min(data.depthFogDensity, desert ? 0.08 : alpine ? 0.1 : 0.16));
    if (isNumber(data.heightFogDensity)) data.heightFogDensity = round(Math.min(data.heightFogDensity, desert ? 0.05 : 0.12));
    if (isNumber(data.playerUnitLightDistanceScaler)) data.playerUnitLightDistanceScaler = round(Math.max(data.playerUnitLightDistanceScaler, 1.45));
    if (desert) Object.assign(data, { bloomCutoff: 0.72, bloomIntensity: 1.55, bloomSoftness: 0.25 });
    else if (alpine) Object.assign(data, { bloomCutoff: 0.78, bloomIntensity: 1.35, bloomSoftness: 0.18 });
    else if (frontier) {
      Object.assign(data, { depthFogColor: { x: 0.72, y: 0.78, z: 0.85 }, heightFogColor: { x: 0.62, y: 0.7, z: 0.78 }, heightFogDensity: 0.09, bloomCutoff: 1.15, bloomIntensity: 0.85 });
      if (!(data.heightFogPlane > 0)) data.heightFogPlane = 12;
    }
  }
  const key = light(def, 'global_key_light');
  if (key && isNumber(key.power)) {
    if (desert) Object.assign(key, { power: round(Math.max(120, key.power * 2)), color: { x: 1.0, y: 0.95, z: 0.76 }, specularContribution: 1.35 });
    else if (alpine) Object.assign(key, { power: round(Math.max(55, key.power * 1.6)), color: { x: 1.0, y: 0.99, z: 0.97 }, specularContribution: 1.35 });
    else if (frontier) Object.assign(key, { power: 22, color: { x: 0.96, y: 0.94, z: 0.88 } });
    else key.power = round(key.power * 1.25);
  }
  const fill = light(def, 'global_fill_light');
  if (fill && isNumber(fill.power)) {
    if (desert) Object.assign(fill, { power: round(Math.max(6, fill.power)), color: { x: 0.95, y: 0.85, z: 0.65 } });
    else if (alpine) Object.assign(fill, { power: round(Math.max(3, fill.power)), color: { x: 0.88, y: 0.92, z: 0.98 } });
    else if (frontier) Object.assign(fill, { power: 3.5, color: { x: 0.68, y: 0.78, z: 0.92 } });
  }
}

function readVis(name) {
  try {
    return D2RMM.readJson(visPath(name));
  } catch (e) {
    return null; // a stage file this game does not have
  }
}

let cavesNight = null; // the Den of Evil takes the caves' finished look
FAMILIES.forEach((family) => {
  const night = readVis(family + '_night');
  if (!night || !night.entities) return;
  const day = readVis(family + '_day');
  const indoor = INDOOR.includes(family);
  // Castalia's light radius (percent of vanilla) and fog
  const [radius, fog] = indoor ? [1.1, 0.35] : TOWNS.includes(family) ? [1.38, 0.2] : family === 'act1_court' ? [0.92, 0.5] : [0.94, 0.48];
  STAGES.forEach((stage) => {
    const original = readVis(family + '_' + stage) || night;
    const bright = !indoor && (stage === 'dusk2' || (stage === 'day' && ACT1_OUTDOOR.includes(family)));
    const out = copy(!bright ? night : day && day.entities ? day : original);
    keepIds(out, original);
    if (bright) {
      brighten(out, family);
    } else {
      darken(out, radius);
      addFog(out, fog);
      if (!indoor) addWeather(out, family);
      if (MONSOON.includes(family)) {
        if (stage === 'day' || stage === 'dusk1') makeStorm(out, STORMS.monsoon);
        if (stage === 'dawn1' || stage === 'dusk1') makeFlash(out);
      } else if (stage === 'day') {
        if (SNOW.includes(family)) makeStorm(out, STORMS.blizzard);
        else if (DESERT.includes(family)) makeSandstorm(out);
        else if (ASH.includes(family)) makeStorm(out, STORMS.ash);
      }
      // the lava's own glow would bloom over everything in the dark
      if (LAVA_GLOW.includes(family) && visData(out)) Object.assign(visData(out), { bloomCutoff: 1.65, bloomIntensity: 0.55 });
    }
    if (family === 'act1_caves' && stage === 'night') cavesNight = out;
    D2RMM.writeJson(visPath(family + '_' + stage), out);
  });
});

// terror zones, interiors and other one-off profiles
SINGLES.forEach((name) => {
  const def = readVis(name);
  if (!def || !def.entities) return;
  let out = def;
  if (name === 'visbox_harrograth_vis') {
    const data = visData(out); // Harrogath stays as bright as the Bloody Foothills
    if (data && isNumber(data.iblIntensity)) data.iblIntensity = round(Math.max(1.05, data.iblIntensity));
  } else if (name === 'denofevil_vis' && cavesNight) {
    out = copy(cavesNight);
    keepIds(out, def);
  } else if (name === 'visbox_monastry_vis') {
    darken(out, 0.92); // as act1_court's night, so the cloisters are of one piece
    addFog(out, 0.5);
  } else {
    darken(out, 1.33);
    if (name !== 'act2_tainted_sun') addFog(out, 0.25);
  }
  D2RMM.writeJson(visPath(name), out);
});

// ---------------------------------------------------------------------------
// Phantoms: the monster rows A Darker Atmosphere's plugin spawns. Without the plugin
// (d2rl-horror-night.dll) these rows are never used.
// Every melee monster that can appear in a level gets a phantom twin, so a phantom
// always looks like something that belongs where you are. A twin deals no table
// damage (the plugin drains a share of current life per hit instead), has no skills,
// gives nothing, and cannot be revived.
// How the plugin recognises them: aip8 = 7777, aip8(N) = the row number of the
// monster it imitates, aip8(H) = 7777. Which monsters belong to which level goes
// into the level table at the end of this file.
const levelMonsters = new Map(); // level id -> [monstats row numbers on Normal, on Nightmare/Hell]
if (config.phantoms) {
  const DIFFS = ['', '(N)', '(H)'];
  const MISSILES = ['MissA1', 'MissA2', 'MissS1', 'MissS2', 'MissS3', 'MissS4', 'MissC', 'MissSQ'];
  // AIs that need their skills or missiles to behave, or that use aip8 themselves
  const SKIP_AI = ['SandMaggot', 'VileMother', 'Regurgitator', 'Overseer', 'SuicideMinion', 'FallenShaman', 'FetishShaman', 'FingerMage', 'ReanimatedHorde', 'Swarm', 'DeathMauler'];
  const monstatsFile = 'global\\excel\\monstats.txt';
  const monstats2File = 'global\\excel\\monstats2.txt';
  const modelsFile = 'hd\\character\\monsters.json';
  const monstats = D2RMM.readTsv(monstatsFile);
  const monstats2 = D2RMM.readTsv(monstats2File);
  const levels = D2RMM.readTsv('global\\excel\\levels.txt');
  const models = D2RMM.readJson(modelsFile);
  const has = (table, column) => table.headers.includes(column);
  const set = (table, row, column, value) => {
    if (has(table, column)) row[column] = String(value);
  };

  // the game numbers monstats rows without the "Expansion" divider line
  const rowNumber = new Map();
  let next = 0;
  monstats.rows.forEach((r) => {
    if (r.Id === 'Expansion' || r.Id === '') return;
    rowNumber.set(r.Id, next++);
  });
  const byId = new Map(monstats.rows.map((r) => [r.Id, r]));

  const usable = (r) =>
    r &&
    r.isSpawn === '1' &&
    r.killable === '1' &&
    r.boss !== '1' &&
    r.npc !== '1' &&
    r.placespawn !== '1' &&
    r.deathDmg !== '1' &&
    r.rangedtype !== '1' &&
    Number(r.Velocity) > 0 &&
    !MISSILES.some((m) => r[m]) &&
    !DIFFS.some((d) => r['aip8' + d]) &&
    !SKIP_AI.includes(r.AI);

  // level id -> monsters, for Normal and for Nightmare/Hell
  const perLevel = [];
  const wanted = new Set();
  levels.rows.forEach((level) => {
    if (!/^\d+$/.test(level.Id || '')) return;
    const pick = (prefixes) => {
      const ids = new Set();
      prefixes.forEach((prefix) => {
        for (let i = 1; i <= 25; i++) {
          const id = level[prefix + i];
          if (id && usable(byId.get(id))) ids.add(id);
        }
      });
      return [...ids];
    };
    const normal = pick(['mon', 'umon']);
    const hell = pick(['nmon']);
    normal.concat(hell).forEach((id) => wanted.add(id));
    if (normal.length || hell.length) perLevel.push({ id: level.Id, normal, hell });
  });

  [...wanted].forEach((baseId) => {
    const id = 'hnp' + baseId;
    const base = byId.get(baseId);
    if (monstats.rows.some((r) => r.Id === id)) return;

    // own monstats2 row: same looks, but the corpse cannot be used or revived
    const base2 = monstats2.rows.find((r) => r.Id === base.MonStatsEx);
    if (base2) {
      const row2 = { ...base2, Id: id };
      set(monstats2, row2, '*hcIdx', monstats2.rows.length);
      set(monstats2, row2, 'revive', 0);
      set(monstats2, row2, 'corpseSel', 0);
      monstats2.rows.push(row2);
    }

    const row = { ...base, Id: id, BaseId: id, NextInClass: '' };
    set(monstats, row, '*hcIdx', next++);
    if (base2) row.MonStatsEx = id;
    for (const c of ['isSpawn', 'boss', 'primeevil', 'deathDmg', 'genericSpawn', 'zoo', 'placespawn', 'Drain', 'coldeffect']) set(monstats, row, c, 0);
    for (const c of ['killable', 'petIgnore', 'neverCount', 'noRatio', 'CannotDesecrate', 'CannotHerald', 'MinGrp', 'MaxGrp']) set(monstats, row, c, 1);
    for (const c of ['spawn', 'minion1', 'minion2', 'PartyMin', 'PartyMax', 'MonProp', 'SplEndDeath', 'TCQuestId', 'TCQuestCP']) set(monstats, row, c, '');
    for (let i = 1; i <= 8; i++) {
      set(monstats, row, 'Skill' + i, '');
      set(monstats, row, 'Sk' + i + 'mode', '');
      set(monstats, row, 'Sk' + i + 'lvl', '');
    }
    set(monstats, row, 'DamageRegen', 20);
    set(monstats, row, 'Velocity', Math.max(Number(base.Velocity) || 0, 4));
    set(monstats, row, 'Run', Math.max(Number(base.Run) || 0, 5));
    DIFFS.forEach((d) => {
      set(monstats, row, 'Level' + d, 1);
      set(monstats, row, d === '' ? 'minHP' : 'MinHP' + d, 30000);
      set(monstats, row, d === '' ? 'maxHP' : 'MaxHP' + d, 30000);
      set(monstats, row, 'Exp' + d, 0);
      set(monstats, row, 'Drain' + d, 0);
      set(monstats, row, 'coldeffect' + d, 0);
      for (const c of ['A1MinD', 'A1MaxD', 'A2MinD', 'A2MaxD', 'S1MinD', 'S1MaxD']) set(monstats, row, c + d, 0);
      for (const c of ['ResDm', 'ResMa', 'ResFi', 'ResLi', 'ResCo', 'ResPo']) set(monstats, row, c + d, 100);
      for (const e of ['El1', 'El2', 'El3']) for (const c of ['Pct', 'MinD', 'MaxD', 'Dur']) set(monstats, row, e + c + d, '');
      for (const c of ['TreasureClass', 'TreasureClassChamp', 'TreasureClassUnique', 'TreasureClassQuest', 'TreasureClassDesecrated', 'TreasureClassDesecratedChamp', 'TreasureClassDesecratedUnique', 'TreasureClassHerald'])
        set(monstats, row, c + d, '');
    });
    set(monstats, row, 'aip8', 7777);
    set(monstats, row, 'aip8(N)', rowNumber.get(baseId));
    set(monstats, row, 'aip8(H)', 7777);
    for (const e of ['El1', 'El2', 'El3']) for (const c of ['Mode', 'Type']) set(monstats, row, e + c, '');
    monstats.rows.push(row);

    // HD model: same as the monster it imitates
    if (models && models[baseId] && !models[id]) models[id] = models[baseId];
  });

  // Townsfolk among the dead: for every undead twin, one more copy per act that carries
  // the name of someone from that act's town. Marked with aip8(H) = 7778 + act number.
  // The plugin spawns one now and then and starts its haunting with it.
  const TOWNSFOLK = [
    ['Akara', 'Kashya', 'Charsi', 'Gheed', 'Warriv', 'DeckardCain'],
    ['Atma', 'Drognan', 'Fara', 'Greiz', 'Elzix', 'Geglash', 'Lysander', 'Jerhyn', 'Meshif'],
    ['asheara', 'hratli', 'alkor', 'ormus', 'Natalya', 'meshif'],
    ['Jamella', 'halbu'],
    ['Larzuk', 'Malah', 'Qual-Kehk', 'Drehya'],
  ];
  if (config.townsfolk) {
    const actOfLevel = new Map(levels.rows.map((l) => [l.Id, Number(l.Act)]));
    let nameTurn = 0;
    for (let act = 0; act < TOWNSFOLK.length; act++) {
      const here = new Set();
      perLevel.forEach((l) => {
        if (actOfLevel.get(l.id) === act) l.normal.concat(l.hell).forEach((id) => here.add(id));
      });
      [...here].forEach((baseId) => {
        const base = byId.get(baseId);
        if (base.lUndead !== '1' && base.hUndead !== '1') return;
        const twin = byId.get('hnp' + baseId) || monstats.rows.find((r) => r.Id === 'hnp' + baseId);
        if (!twin) return;
        const id = 'hnt' + act + baseId;
        const row = { ...twin, Id: id, BaseId: id, NameStr: TOWNSFOLK[act][nameTurn++ % TOWNSFOLK[act].length] };
        set(monstats, row, '*hcIdx', next++);
        set(monstats, row, 'aip8(H)', 7778 + act);
        monstats.rows.push(row);
        if (models && models[baseId]) models[id] = models[baseId];
      });
    }
  }

  perLevel.forEach((l) => levelMonsters.set(l.id, [l.normal.map((id) => rowNumber.get(id)), l.hell.map((id) => rowNumber.get(id))]));

  D2RMM.writeTsv(monstatsFile, monstats);
  D2RMM.writeTsv(monstats2File, monstats2);
  if (models) D2RMM.writeJson(modelsFile, models);
}

// ---------------------------------------------------------------------------
// Lightning: a harmless copy of the Thunder Storm bolt that A Darker Atmosphere's
// plugin drops near you during storms. No skill, no damage, hits nothing; it
// only shows the bolt, cracks, and lights the area around it.
// The plugin finds the row by Param4 = 7777 and Param5 = 4242.
if (lightningOn) {
  const missilesFile = 'global\\excel\\missiles.txt';
  const missiles = D2RMM.readTsv(missilesFile);
  const base = missiles.rows.find((r) => r.Missile === 'thunderstorm1');
  if (base && !missiles.rows.some((r) => r.Missile === 'hnlightning')) {
    const row = { ...base, Missile: 'hnlightning' };
    const set = (column, value) => {
      if (missiles.headers.includes(column)) row[column] = String(value);
    };
    set('*ID', missiles.rows.length);
    set('pSrvDoFunc', 1);
    set('pSrvHitFunc', '');
    set('pSrvDmgFunc', '');
    set('Param4', 7777);
    set('Param5', 4242);
    set('Vel', 0);
    set('MaxVel', 0);
    set('Range', 14);
    set('Light', config.lightningLight);
    set('Flicker', 1);
    set('CollideType', 0);
    set('CollideKill', 0);
    set('ClientCol', 0);
    set('ClientSend', 1); // without this the server never tells the client about the bolt
    set('AlwaysExplode', 0);
    set('ReturnFire', 0);
    set('GetHit', 0);
    set('Skill', 'Thunder Storm'); // the HD bolt hides itself when the source skill is plain Attack
    set('MissileSkill', '');
    for (const c of ['MinDamage', 'MaxDamage', 'EMin', 'EMax', 'EType', 'HitSound', 'ProgSound', 'ProgOverlay', 'ExplosionMissile', 'SubMissile1', 'SubMissile2', 'SubMissile3', 'HitSubMissile1', 'HitSubMissile2', 'HitSubMissile3', 'HitSubMissile4', 'CltSubMissile1', 'CltSubMissile2', 'CltSubMissile3', 'CltHitSubMissile1', 'CltHitSubMissile2', 'CltHitSubMissile3', 'CltHitSubMissile4'])
      set(c, '');
    for (let i = 1; i <= 5; i++) {
      for (const c of ['MinLevDam', 'MaxLevDam', 'MinELev', 'MaxELev']) set(c + i, '');
    }
    missiles.rows.push(row);
    // Fallback for the plugin ("bolt_row" in horror-night.toml): let the server send the
    // vanilla Cairn Stones bolt to clients too.
    const cairn = missiles.rows.find((r) => r.Missile === 'cairn stones bolt');
    if (cairn && missiles.headers.includes('ClientSend')) cairn.ClientSend = '1';
    D2RMM.writeTsv(missilesFile, missiles);

    const hdFile = 'hd\\missiles\\missiles.json';
    const hd = D2RMM.readJson(hdFile);
    if (hd) {
      // the Cairn Stones bolt: the game's own stationary bolt from the sky
      hd.hnlightning = 'cairn_stones_bolt';
      D2RMM.writeJson(hdFile, hd);
    }
  }
}

// ---------------------------------------------------------------------------
// Meteors: harmless copies of the Sorceress' Meteor that the plugin drops around you during an
// ash storm. The copy keeps everything the client shows (the rock falling with its tail, the
// explosion and its small fires, the impact sound) and loses what the server does when it
// lands: no hit, no damage, no burning ground.
//   hnmeteor     falls without the Meteor's red marker on the ground (Param5 = 4243)
//   hnmeteorhit  shows the marker: the one aimed at a player, who has until it lands to step
//                out of it (Param5 = 4244); the plugin does the burning, never to death
// The plugin finds the rows by Param4 = 7777 and those Param5 values.
if (ashOn) {
  const missilesFile = 'global\\excel\\missiles.txt';
  const missiles = D2RMM.readTsv(missilesFile);
  const base = missiles.rows.find((r) => r.Missile === 'meteorcenter');
  if (base && !missiles.rows.some((r) => r.Missile === 'hnmeteor')) {
    const add = (name, mark) => {
      const row = { ...base, Missile: name };
      const set = (column, value) => {
        if (missiles.headers.includes(column)) row[column] = String(value);
      };
      set('*ID', missiles.rows.length);
      set('Param4', 7777);
      set('Param5', mark);
      set('ClientSend', 1);
      set('GetHit', 0);
      set('ReturnFire', 0);
      for (const c of ['pSrvHitFunc', 'pSrvDmgFunc', 'ResultFlags', 'HitFlags', 'sHitPar1', 'sHitPar2', 'sHitPar3', 'MinDamage', 'MaxDamage', 'EMin', 'EMax', 'EType', 'ELen', 'SubMissile1', 'SubMissile2', 'SubMissile3', 'HitSubMissile1', 'HitSubMissile2', 'HitSubMissile3', 'HitSubMissile4'])
        set(c, '');
      for (let i = 1; i <= 5; i++) {
        for (const c of ['MinLevDam', 'MaxLevDam', 'MinELev', 'MaxELev']) set(c + i, '');
      }
      missiles.rows.push(row);
    };
    add('hnmeteor', 4243);
    add('hnmeteorhit', 4244);
    D2RMM.writeTsv(missilesFile, missiles);

    const hdFile = 'hd\\missiles\\missiles.json';
    const hd = D2RMM.readJson(hdFile);
    if (hd) {
      hd.hnmeteor = 'null'; // the game's own "nothing to show" (the falling rock is a missile of its own)
      hd.hnmeteorhit = hd.meteorcenter || 'meteor_target_indicator';
      D2RMM.writeJson(hdFile, hd);
    }
  }
}

// ---------------------------------------------------------------------------
// Falling ice: the blizzard's danger, in place of the lightning. Harmless copies of the Meteor
// above, the way it falls, but what falls is a spike of ice (the Sorceress' Glacial Spike) and what it
// does on landing is the Glacial Spike's freezing burst, without the fire.
//   hnicefall   the falling shard (a copy of the Meteor's falling rock, shown as a Glacial Spike:
//               the Blizzard's own shard is a short effect that draws its own drop, and is over
//               long before a fall of the Meteor's length comes into view)
//   hnice       falls without a marker on the ground (Param5 = 4245)
//   hnicehit    shows a marker: the one aimed at a player, who has until it lands to step out of
//               it (Param5 = 4246); the plugin does the damage, never to death
// The plugin finds the rows by Param4 = 7777 and those Param5 values.
// 'ice': no picture of its own - the plugin shows the marker (the Meteor's circle brings the
// Meteor's impact with it when the shard lands)
const ICE_MARKERS = { ice: 'null', meteor: 'meteor_target_indicator', crack: 'icecrack' };
if (iceOn) {
  const missilesFile = 'global\\excel\\missiles.txt';
  const missiles = D2RMM.readTsv(missilesFile);
  const centre = missiles.rows.find((r) => r.Missile === 'meteorcenter');
  const rock = missiles.rows.find((r) => r.Missile === 'meteor');
  if (centre && rock && !missiles.rows.some((r) => r.Missile === 'hnice')) {
    const make = (base, name) => {
      const row = { ...base, Missile: name };
      const set = (column, value) => {
        if (missiles.headers.includes(column)) row[column] = String(value);
      };
      set('*ID', missiles.rows.length);
      missiles.rows.push(row);
      return set;
    };
    make(rock, 'hnicefall');
    const add = (name, mark) => {
      const set = make(centre, name);
      set('Param4', 7777);
      set('Param5', mark);
      set('ClientSend', 1);
      set('GetHit', 0);
      set('ReturnFire', 0);
      for (const c of ['pSrvHitFunc', 'pSrvDmgFunc', 'ResultFlags', 'HitFlags', 'sHitPar1', 'sHitPar2', 'sHitPar3', 'MinDamage', 'MaxDamage', 'EMin', 'EMax', 'EType', 'ELen', 'SubMissile1', 'SubMissile2', 'SubMissile3', 'HitSubMissile1', 'HitSubMissile2', 'HitSubMissile3', 'HitSubMissile4', 'CltSubMissile2', 'CltHitSubMissile3', 'CltHitSubMissile4'])
        set(c, ''); // the last two are the Meteor's fires on the ground (the third is set again below)
      for (let i = 1; i <= 5; i++) {
        for (const c of ['MinLevDam', 'MaxLevDam', 'MinELev', 'MaxELev']) set(c + i, '');
      }
      set('CltSubMissile1', 'hnicefall');
      // on landing: what a Glacial Spike does when it hits - the freezing burst and the ice thrown
      // out of it - with a flash of blue light where the Meteor has a white one
      set('CltHitSubMissile1', 'freezingarrowexp1');
      set('cHitPar1', 3);
      set('CltHitSubMissile2', 'bluelightmissile');
      set('CltHitSubMissile3', 'freezingarrowexp2');
      set('cHitPar2', 3);
      set('ProgSound', 'sorceress_blizzard_impact_1');
      // a cold blue glow while it falls, as the game's ice missiles have
      set('Red', 81);
      set('Green', 81);
      set('Blue', 255);
    };
    add('hnice', 4245);
    add('hnicehit', 4246);
    D2RMM.writeTsv(missilesFile, missiles);

    const hdFile = 'hd\\missiles\\missiles.json';
    const hd = D2RMM.readJson(hdFile);
    if (hd) {
      hd.hnicefall = 'glacial_spike'; // the Sorceress' Glacial Spike, coming down
      hd.hnice = 'null';
      hd.hnicehit = ICE_MARKERS[config.iceMarker] || ICE_MARKERS.ice;
      D2RMM.writeJson(hdFile, hd);
    }
  }
}

// ---------------------------------------------------------------------------
// Dust devils: harmless copies of the Druid's Tornado that the plugin stands up around you during
// an Act 2 sandstorm. The game draws them, moves them and plays their sound; the plugin drains a
// player who is inside one, never to death. They hit nothing and nothing blocks them.
// A missile's speed is a whole number in its row (Vel, which the client reads from its own copy of
// the table), so there is a row for each speed from 0 (stands where it formed) to 8:
//   hndevila  Vel 0   hndevilb  Vel 1   ...   hndevili  Vel 8
// (letters, not digits: a name ending in a digit finds no HD look). The plugin finds them by
// Param4 = 7777 and Param5 = 4250, and picks the one nearest its devil_speed; how long one stands
// is the plugin's (its devil_life), sent with the missile.
const DEVIL_SPEEDS = 9;
if (sandOn) {
  const missilesFile = 'global\\excel\\missiles.txt';
  const missiles = D2RMM.readTsv(missilesFile);
  const base = missiles.rows.find((r) => r.Missile === 'tornado');
  if (base && !missiles.rows.some((r) => /^hndevil/.test(r.Missile))) {
    for (let speed = 0; speed < DEVIL_SPEEDS; speed++) {
      const row = { ...base, Missile: 'hndevil' + 'abcdefghi'[speed] };
      const set = (column, value) => {
        if (missiles.headers.includes(column)) row[column] = String(value);
      };
      set('*ID', missiles.rows.length);
      set('pSrvDoFunc', 1); // the plain move: the Tornado's own (27) hurts what is near it
      set('Param1', '');
      set('Param2', '');
      set('Param4', 7777);
      set('Param5', 4250);
      set('Vel', speed);
      set('MaxVel', speed);
      set('Range', 1500); // 60 s, the longest devil_life; the plugin sends the real length
      set('CollideType', 0);
      set('CollideKill', 0);
      set('LastCollide', 0);
      set('ClientCol', 0);
      set('ClientSend', 1); // without this the server never tells the client about it
      set('NextHit', 0);
      set('NextDelay', '');
      set('CanSlow', 0);
      set('ReturnFire', 0);
      set('GetHit', 0);
      set('KnockBack', 0);
      set('Skill', 'Tornado'); // like the bolt: an HD look may hide itself without its skill
      for (const c of ['pSrvHitFunc', 'pSrvDmgFunc', 'ResultFlags', 'HitFlags', 'HitClass', 'sHitPar1', 'sHitPar2', 'sHitPar3', 'MinDamage', 'MaxDamage', 'EMin', 'EMax', 'EType', 'ELen', 'HitSound', 'SubMissile1', 'SubMissile2', 'SubMissile3', 'HitSubMissile1', 'HitSubMissile2', 'HitSubMissile3', 'HitSubMissile4', 'CltHitSubMissile1', 'CltHitSubMissile2', 'CltHitSubMissile3', 'CltHitSubMissile4'])
        set(c, '');
      for (let i = 1; i <= 5; i++) {
        for (const c of ['MinLevDam', 'MaxLevDam', 'MinELev', 'MaxELev']) set(c + i, '');
      }
      missiles.rows.push(row);
    }
    D2RMM.writeTsv(missilesFile, missiles);

    const hdFile = 'hd\\missiles\\missiles.json';
    const hd = D2RMM.readJson(hdFile);
    if (hd) {
      for (let speed = 0; speed < DEVIL_SPEEDS; speed++) hd['hndevil' + 'abcdefghi'[speed]] = hd.tornado || 'expansion_tornado';
      D2RMM.writeJson(hdFile, hd);
    }
  }
}

// ---------------------------------------------------------------------------
// Snakes in Act 3: the little snakes of the jungle are critters, which levels.txt gives a percent
// chance to appear (cpct) in up to four slots (cmon). Vanilla has the snake once, at 30, beside
// the parrot. More of them the way the game itself has more rats in Kurast's sewers (the rat twice,
// at 100): a higher chance, and the snake again in the slots the level leaves empty.
//   more   the snake's chance 100
//   many   ...and the snake in the two empty slots as well, at 100
const SNAKES = { vanilla: null, more: { chance: 100, fill: false }, many: { chance: 100, fill: true } };
const snakes = Object.prototype.hasOwnProperty.call(SNAKES, config.act3Snakes) ? SNAKES[config.act3Snakes] : SNAKES.many;
if (snakes) {
  const levelsFile = 'global\\excel\\levels.txt';
  const levels = D2RMM.readTsv(levelsFile);
  let changed = false;
  levels.rows.forEach((level) => {
    const slots = [1, 2, 3, 4];
    if (!slots.some((n) => level['cmon' + n] === 'snake')) return; // only where the game has snakes already
    slots.forEach((n) => {
      if (level['cmon' + n] === 'snake') {
        level['cpct' + n] = String(snakes.chance);
        changed = true;
      } else if (snakes.fill && !level['cmon' + n]) {
        level['cmon' + n] = 'snake';
        level['cpct' + n] = String(snakes.chance);
        changed = true;
      }
    });
  });
  if (changed) D2RMM.writeTsv(levelsFile, levels);
}

// ---------------------------------------------------------------------------
// The level table for the plugin: global\excel\d2rloader\horror-night\levels.tsv.
//   #mod line: which of this mod's options the install was built with, so the plugin only
//              holds the game on night, flashes the sky or raises a sandstorm, an ash storm or
//              a blizzard when the lighting for it is really there.
//   per level: its phantom monsters on Normal and on Nightmare/Hell, then
//     weather  what falls there: 0 nothing, 1 rain, 2 snow, 3 sand (a desert, for sandstorms)
//     town     1 for a town
//     under    for a level with no weather of its own, what falls outside it (same numbers):
//              muffled thunder underground, muffled wind in Lut Gholein and the tombs
//     ash      the Act 4 ash storm: 0 none, 1 it blows here, 2 sheltered from it (the Pandemonium
//              Fortress: muffled wind). Its own column, after the others, so that a plugin from
//              before the ash storm reads the table as it always did.
//     blizzard the Act 5 blizzard, the same way: 1 it blows here (Act 5's open snowfields), 2
//              sheltered from it (Harrogath, and everything underground in Act 5: muffled wind).
//              Wherever it is not 0, the falling ice replaces the lightning and thunder.
//     monsoon  the Act 3 monsoon, the same way: 1 it blows here (Act 3's open country), 2
//              sheltered from it (the Kurast Docks, and everything underground in Act 3). Rain,
//              lightning and thunder carry on in a monsoon.
//     dark     how dark it is, 0 (bright daylight) to 100 (the dark look), from ZONES above
//     storm    how strong its storm, rain or snow is, 0 (calm) to 100. A level at 0 has none of the
//              weather above, except that a town keeps what it is sheltered from.
//     audio    how much of the storm outside is heard there, 0-100, from SOUND above
// Rain or snow is the game's own Rain column; which of the two, and what is "outside", follows
// the act the level's map type belongs to (Uber Tristram is an Act 5 level built from Act 1's
// Tristram: it rains there).
{
  const levels = D2RMM.readTsv('global\\excel\\levels.txt');
  const optional = (file) => {
    try {
      return D2RMM.readTsv(file);
    } catch (e) {
      return null;
    }
  };
  const types = optional('global\\excel\\lvltypes.txt');
  const actinfo = optional('global\\excel\\actinfo.txt');

  // D2RMM keeps a table's line ends as they are: in a file with Windows line ends the last
  // column's name and values end in a carriage return. "Act" is the last column of lvltypes.txt,
  // so it is read under either name.
  const cell = (row, column) => String(row[column] ?? row[column + '\r'] ?? '').trim();
  const typeAct = new Map();
  const typeName = new Map();
  ((types && types.rows) || []).forEach((t) => {
    const id = cell(t, 'Id');
    const act = Number(cell(t, 'Act'));
    if (!/^\d+$/.test(id)) return;
    if (act > 0) typeAct.set(id, act); // unreadable: the vanilla numbering below
    typeName.set(id, cell(t, 'Name'));
  });
  const actOfType = (type) => {
    if (typeAct.has(type)) return typeAct.get(type);
    const n = Number(type); // vanilla numbering, should lvltypes.txt be unreadable
    return !(n > 0) ? 0 : n <= 11 ? 1 : n <= 19 ? 2 : n <= 25 ? 3 : n <= 28 ? 4 : 5;
  };
  const nameOfType = (type) =>
    typeName.get(type) || (type === '16' ? 'Act 2 - Desert' : type === '19' ? 'Act 2 - Arcane' : type === '27' ? 'Act 4 - Mesa' : type === '28' ? 'Act 4 - Lava' : '');
  const towns = new Set(((actinfo && actinfo.rows) || []).map((a) => a.town).filter(Boolean));
  if (!towns.size) ['Act 1 - Town', 'Act 2 - Town', 'Act 3 - Town', 'Act 4 - Town', 'Act 5 - Town'].forEach((t) => towns.add(t));

  const LAST_VANILLA = 137;
  const undecided = [];
  const lines = [];
  levels.rows.forEach((level) => {
    if (!/^\d+$/.test(level.Id || '') || level.Id === '0') return;
    const act = actOfType(level.LevelType);
    const type = nameOfType(level.LevelType);
    const town = towns.has(level.Name);
    let weather = 0;
    let under = 0;
    // a desert has sandstorms, also pd2rX's desert map, which levels.txt gives rain
    if (type === 'Act 2 - Desert' && !town) weather = 3;
    else if (level.Rain === '1') weather = act === 5 ? 2 : 1;
    else if (act === 1 || act === 3) under = 1;
    else if (act === 5) under = 2;
    else if (act === 2 && type !== 'Act 2 - Arcane') under = 3;
    // The ash storm: Act 4's open plains always; the River of Flame and the Chaos Sanctuary
    // (both of the lava type, told apart by the level's name) when their options are on.
    let ash = 0;
    if (ashOn) {
      if (type === 'Act 4 - Mesa') ash = 1;
      else if (type === 'Act 4 - Lava') ash = (/diablo/i.test(level.Name || '') ? config.ashChaos !== false : config.ashRiver !== false) ? 1 : 0;
      else if (town && act === 4) ash = 2;
    }
    // The blizzard: every open snowfield of Act 5; Harrogath and Act 5's caves and temples shelter.
    let blizzard = 0;
    if (blizzardOn && act === 5) {
      if (weather === 2 && !town) blizzard = 1;
      else if (town || under === 2) blizzard = 2;
    }
    // The monsoon: Act 3's open country (wherever it rains outside the docks); the Kurast Docks and
    // everything underground in Act 3 shelter from it.
    let monsoon = 0;
    if (monsoonOn && act === 3) {
      if (weather === 1 && !town) monsoon = 1;
      else if (town || under === 1) monsoon = 2;
    }
    const id = Number(level.Id);
    const [dark, storm] = ZONES.get(id) || [100, 0];
    // a pd2rX level out in the weather needs its own decision, in ZONES or in CALM
    if (id > LAST_VANILLA && (weather || ash === 1) && !ZONES.has(id) && !CALM.has(id)) undecided.push(level.Id + ' ' + level.Name);
    if (storm === 0) {
      if (!town || weather !== 3) weather = 0;
      if (ash === 1) ash = 0;
      if (blizzard === 1) blizzard = 0;
      if (monsoon === 1) monsoon = 0;
    } else if (act === 1 && weather === 0 && !town) {
      // the Monastery Gate and the cloisters: open to the sky, though levels.txt has no rain there
      weather = 1;
      under = 0;
    }
    const monsters = levelMonsters.get(level.Id) || [[], []];
    lines.push([level.Id, monsters[0].join(','), monsters[1].join(','), weather, town ? 1 : 0, under, ash, blizzard, monsoon, dark, storm, soundOf(id)].join('\t'));
  });
  if (undecided.length) D2RMM.error('open levels with no zone values (add each to ZONES or CALM): ' + undecided.join(', '));
  const flag = (name, on) => name + '=' + (on ? 1 : 0);
  const options = ['#mod', 'alwaysNight=1', flag('skyFlash', flashOn), flag('sandstorm', sandOn), flag('ashstorm', ashOn), flag('blizzard', blizzardOn), flag('monsoon', monsoonOn), 'heartOfDarkness=1'].join('\t');
  D2RMM.writeTxt(
    'global\\excel\\d2rloader\\horror-night\\levels.tsv',
    options + '\r\nlevel\tnormal\tnightmare_hell\tweather\ttown\tunder\tash\tblizzard\tmonsoon\tdark\tstorm\taudio\r\n' + lines.join('\r\n') + '\r\n'
  );
}
