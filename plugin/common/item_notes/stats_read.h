// core-ui: item notes: the item's stat entries into facts.h's names. Stat ids are itemstatcost.txt rows, found by stat name.
#pragma once

#include "tables.h"

#include <map>
#include <string>
#include <string_view>

namespace pd2rx::item_notes {

struct StatIds {
	std::map<int, int Stats::*> fields;  // the stats that are one value
	std::map<int, int> shift;            // ValShift by stat id
	std::map<int, int> mapStats;         // map rolls by stat id (map_rolls.h)
	int classSkills = -1, tabSkills = -1, singleSkill = -1, nonClassSkill = -1, corruptor = -1, corrupted = -1, toBlock = -1, dexterity = -1, mirrored = -1;
	int elementSkill = -1, bossTier = -1, strikeProc = -1, castProc = -1;
	int enhancedDamage = -1;  // item_maxdamage_percent: a weapon's own totals leave it out (measured, BRODIABLO/Diablo#1629)
};

inline auto ParseStatIds(std::string_view itemstatcost) -> StatIds {
	static constexpr std::pair<std::string_view, int Stats::*> Names[] = {
	    {"maxhp", &Stats::life},
	    {"strength", &Stats::strength},
	    {"dexterity", &Stats::dexterity},
	    {"vitality", &Stats::vitality},
	    {"item_allskills", &Stats::allSkills},
	    {"item_fastercastrate", &Stats::fcr},
	    {"item_fastermovevelocity", &Stats::frw},
	    {"item_fastergethitrate", &Stats::fhr},
	    {"item_fasterattackrate", &Stats::ias},
	    {"tohit", &Stats::attackRating},
	    {"item_maxdamage_percent", &Stats::damagePercent},
	    {"mindamage", &Stats::minDamage},
	    {"maxdamage", &Stats::maxDamage},
	    {"fireresist", &Stats::fireRes},
	    {"lightresist", &Stats::lightRes},
	    {"coldresist", &Stats::coldRes},
	    {"poisonresist", &Stats::poisonRes},
	    {"maxfireresist", &Stats::maxFireRes},
	    {"maxlightresist", &Stats::maxLightRes},
	    {"maxcoldresist", &Stats::maxColdRes},
	    {"maxpoisonresist", &Stats::maxPoisonRes},
	    {"damageresist", &Stats::physicalReduction},
	    {"item_poisonlengthresist", &Stats::poisonLengthReduction},
	    {"item_cannotbefrozen", &Stats::cannotBeFrozen},
	    {"item_halffreezeduration", &Stats::halfFreeze},
	    {"toblock", &Stats::toBlock},
	    {"item_numsockets", &Stats::sockets},
	    {"item_maxhp_percent", &Stats::lifePercent},
	    {"item_hp_perlevel", &Stats::lifePerLevel},
	    {"item_fractionaltargetac", &Stats::ignoreDefense},
	    {"item_crushingblow", &Stats::crushingBlow},
	    {"item_deadlystrike", &Stats::deadlyStrike},
	    {"item_levelreq", &Stats::levelReq},
	    {"item_req_percent", &Stats::requirementPercent},
	    {"energy", &Stats::energy},
	    {"maxmana", &Stats::mana},
	    {"item_magicbonus", &Stats::magicFind},
	    {"item_goldbonus", &Stats::goldFind},
	    {"item_healafterkill", &Stats::lifeKill},
	    {"item_manaafterkill", &Stats::manaKill},
	    {"deep_wounds", &Stats::deepWounds},
	    {"item_demondamage_percent", &Stats::demonDamage},
	    {"item_undeaddamage_percent", &Stats::undeadDamage},
	    {"passive_fire_mastery", &Stats::fireMastery},
	    {"passive_ltng_mastery", &Stats::lightMastery},
	    {"passive_cold_mastery", &Stats::coldMastery},
	    {"passive_pois_mastery", &Stats::poisonMastery},
	    {"passive_mag_mastery", &Stats::magicMastery},
	};
	StatIds out;
	out.mapStats = maps::ParseMapStatIds(itemstatcost);
	const lines::Table t = lines::ParseTable(itemstatcost);
	const int name = t.Column("Stat"), shift = t.Column("ValShift");
	for (size_t id = 0; id < t.rows.size(); ++id) {  // D2R numbers stats by row
		const std::string_view stat = lines::Table::Cell(t.rows[id], name);
		const int number = static_cast<int>(id);
		if (const int s = lines::Number(lines::Table::Cell(t.rows[id], shift)); s > 0) {
			out.shift[number] = s;
		}
		for (const auto& [wanted, field] : Names) {
			if (stat == wanted) {
				out.fields[number] = field;
			}
		}
		if (stat == "item_addclassskills") {
			out.classSkills = number;
		} else if (stat == "item_addskill_tab") {
			out.tabSkills = number;
		} else if (stat == "item_singleskill") {
			out.singleSkill = number;
		} else if (stat == "item_nonclassskill") {
			out.nonClassSkill = number;
		} else if (stat == "corruptor") {
			out.corruptor = number;
		} else if (stat == "corrupted") {
			out.corrupted = number;
		} else if (stat == "toblock") {
			out.toBlock = number;
		} else if (stat == "dexterity") {
			out.dexterity = number;
		} else if (stat == "mirrored") {
			out.mirrored = number;
		} else if (stat == "item_elemskill") {
			out.elementSkill = number;
		} else if (stat == "uber_difficulty") {
			out.bossTier = number;
		} else if (stat == "item_skillonhit") {
			out.strikeProc = number;
		} else if (stat == "item_skilloncast") {
			out.castProc = number;
		}
		if (stat == "item_maxdamage_percent") {
			out.enhancedDamage = number;
		}
	}
	return out;
}

// One stat entry of the item, as the game stores it
inline void AddStat(const StatIds& ids, Facts& facts, int stat, int layer, int value) {
	if (const auto s = ids.shift.find(stat); s != ids.shift.end()) {
		value >>= s->second;
	}
	maps::AddRoll(ids.mapStats, facts.rolls, stat, value);
	if (stat == ids.classSkills) {
		if (layer >= 0 && layer < BlockClasses) {
			facts.stats.classSkills[static_cast<size_t>(layer)] += value;
		}
	} else if (stat == ids.tabSkills) {
		facts.stats.tabSkills[layer] += value;
	} else if (stat == ids.singleSkill) {
		facts.skills.push_back(layer);
		facts.singleSkills[layer] += value;
	} else if (stat == ids.nonClassSkill) {
		facts.classlessSkills.push_back(layer);
		facts.grantedSkills[layer] += value;
	} else if (stat == ids.elementSkill) {
		facts.elementSkills[layer] += value;
	} else if (stat == ids.strikeProc) {
		facts.strikeProcs[layer >> 6] += value;  // the layer is the skill id and level
	} else if (stat == ids.castProc) {
		facts.castProcs[layer >> 6] += value;
	} else if (stat == ids.bossTier) {
		facts.bossTier = value;
	} else if (stat == ids.corruptor) {
		facts.corruptor = value;
	} else if (stat == ids.corrupted) {
		facts.corruption = value;
	} else if (stat == ids.mirrored) {
		facts.mirrored = value != 0;
	} else if (const auto it = ids.fields.find(stat); it != ids.fields.end()) {
		facts.stats.*it->second += value;
	}
}

}  // namespace pd2rx::item_notes
