// core-ui: item notes (BRODIABLO/Diablo#1535): what the notes know of one item and its reader. No engine or Windows types.
#pragma once

#include "map_rolls.h"

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pd2rx::item_notes {

// The game's quality numbers (D2RL::Items::Quality)
enum Quality : int { LowQuality = 1, Normal = 2, Superior = 3, Magic = 4, Set = 5, Rare = 6, Unique = 7, Crafted = 8 };

inline constexpr int Classes = 7;       // the classes the skill requirements count
inline constexpr int BlockClasses = 8;  // and charstats.txt's: the Warlock has a block factor too

// The item's stats by meaning, in display units (life in points, not 1/256)
struct Stats {
	int life = 0, strength = 0, dexterity = 0, vitality = 0, allSkills = 0;
	std::array<int, BlockClasses> classSkills {};  // by class id, Amazon 0 to Warlock 7
	std::map<int, int> tabSkills;             // by item_addskill_tab layer: class * 8 + tab
	int fcr = 0, frw = 0, fhr = 0, ias = 0, attackRating = 0, damagePercent = 0, minDamage = 0, maxDamage = 0;
	int fireRes = 0, lightRes = 0, coldRes = 0, poisonRes = 0;
	int maxFireRes = 0, maxLightRes = 0, maxColdRes = 0, maxPoisonRes = 0;
	int physicalReduction = 0, poisonLengthReduction = 0, cannotBeFrozen = 0, halfFreeze = 0;
	int toBlock = 0, sockets = 0, lifePercent = 0, lifePerLevel = 0, ignoreDefense = 0, crushingBlow = 0, deadlyStrike = 0;
	int levelReq = 0;  // item_levelreq: levels added to the requirement
	int requirementPercent = 0;  // item_req_percent: strength and dexterity
	int energy = 0, mana = 0, magicFind = 0, goldFind = 0, lifeKill = 0, manaKill = 0;
	int deepWounds = 0, demonDamage = 0, undeadDamage = 0;
	int fireMastery = 0, lightMastery = 0, coldMastery = 0, poisonMastery = 0, magicMastery = 0;  // +% skill damage
};

struct Facts {
	std::string code;                     // the base's code
	std::set<std::string, std::less<>> types;  // its item types and every type they are equivalent to
	int quality = 0;
	int itemLevel = 0;                    // UnknownLevel (affix_level.h) or less: not known
	bool identified = false;
	bool ethereal = false;
	bool mirrored = false;  // the mirrored stat: the Cube takes it in no recipe
	bool inCube = false;
	int sockets = 0;
	bool filled = false;    // something is in a socket
	bool runeword = false;  // a completed runeword
	int corruption = 0;  // the corruption outcome code, 0 for an uncorrupted item
	int corruptor = 0;   // the roll the Cube's first corruption row leaves
	std::vector<int> skills, classlessSkills;  // skill ids of its item_singleskill and item_nonclassskill entries
	Stats stats;
	std::map<int, int> singleSkills, grantedSkills;  // the same entries' levels by skill id
	std::map<int, int> elementSkills;                // item_elemskill levels by elemtypes.txt row
	std::map<int, int> strikeProcs, castProcs;       // item_skillonhit and item_skilloncast chances by skill id
	int bossTier = 0;                                // uber_difficulty of a boss entry item
	maps::Rolls rolls;  // a map item's rolls

	auto Is(std::string_view type) const -> bool { return types.find(type) != types.end(); }
};

// The local character, for the notes that depend on it
struct Wearer {
	int classId = -1;
	int level = 0;
	int otherToBlock = 0;  // the character's +to block from everything but a shield it holds
	int ownXp = 0;         // +% experience from everything but a map (BRODIABLO/Diablo#1798)
};

}  // namespace pd2rx::item_notes
