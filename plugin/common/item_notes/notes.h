// core-ui: item notes (BRODIABLO/Diablo#1535, #1536): the lines of one item, in order. A new note is one function and one
// entry in `Notes` (magic, rare and crafted items) or `BaseNotes` (non-magic items); what it needs to know of the item goes
// in facts.h.
#pragma once

#include "../cube_refusals.h"
#include "affix_level.h"
#include "boss_check.h"
#include "boss_eval.h"
#include "brick_bases.h"
#include "craft_level.h"
#include "map_notes.h"
#include "max_block.h"
#include "mode.h"
#include "runewords.h"
#include "skill_totals.h"
#include "sockets.h"
#include "weapon_swap.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace pd2rx::item_notes {

struct Data {
	Tables tables;
	Recipes recipes;
	upgrade::Data bases;  // the upgrade tiers (upgrade_note.h)
	Runewords runewords;
	maps::MapData maps;
	SkillData skills;
};

// A runeword's name in the game's language; without one, the table's English name
struct Namer {
	std::string (*name)(const Runeword& word, void* user) = nullptr;
	void* user = nullptr;
	auto operator()(const Runeword& word) const -> std::string { return name != nullptr ? name(word, user) : word.fallback; }
};

struct Context {
	const Data& data;
	Facts facts;
	Wearer wearer;
	Matcher match;
	Namer namer;
	Strings strings {};
};

using Lines = std::vector<std::string>;

// Whether the Cube refuses this item whatever else it holds: a mirrored item in every recipe, a circlet in a craft
inline auto CubeRefuses(const Facts& facts, bool crafts) -> bool {
	const pd2::cuberefuse::Item item {.mirrored = facts.mirrored, .circlet = facts.Is("circ")};
	return pd2::cuberefuse::Check(&item, 1, crafts) != pd2::cuberefuse::Refusal::None;
}

inline auto CraftsFor(const Context& c) -> std::vector<const Craft*> {
	std::vector<const Craft*> out;
	if ((c.facts.quality != Magic && c.facts.quality != Rare) || CubeRefuses(c.facts, true)) {
		return out;
	}
	for (const Craft& craft : c.data.recipes.crafts) {
		if (c.match(craft.row)) {
			out.push_back(&craft);
		}
	}
	return out;
}

// "Affix Level: 77 (crafted: 82)": the craft's level where a craft takes the item, else the cube reroll's. No line
// where the level is not known (maps)
inline void AffixNote(const Context& c, Lines& out) {
	const auto base = c.data.tables.bases.find(c.facts.code);
	if (base == c.data.tables.bases.end() || c.facts.itemLevel <= UnknownLevel) {
		return;
	}
	const int qlvl = base->second.level, mlvl = base->second.magicLevel;
	std::string line = "Affix Level: " + std::to_string(AffixLevel(c.facts.itemLevel, qlvl, mlvl));
	const auto next = [&](const Row& row, const char* how) {
		const int level = OutputItemLevel(row.lvl, row.plvl, row.ilvl, c.wearer.level, c.facts.itemLevel);
		line += std::string(" (") + how + ": " + std::to_string(AffixLevel(level, qlvl, mlvl)) + ")";
	};
	if (c.wearer.level > 0) {
		if (const auto crafts = CraftsFor(c); !crafts.empty()) {
			next(crafts.front()->row, "crafted");
		} else if (c.facts.corruption == 0 && !CubeRefuses(c.facts, false)) {
			// the reroll rows' condition (op 18 on `corruptor`) takes no corrupted item
			for (const Reroll& reroll : c.data.recipes.rerolls) {
				if (reroll.quality == c.facts.quality && c.match(reroll.row)) {
					if (std::none_of(reroll.blocks.begin(), reroll.blocks.end(), c.match)) {
						next(reroll.row, "rerolled");
					}
					break;
				}
			}
		}
	}
	out.push_back(std::move(line));
}

// "Craft at level 94+ for affix level 90+", while the craft at the reader's level stays under the wanted affix level
inline void CraftLevelNote(const Context& c, Lines& out) {
	const auto base = c.data.tables.bases.find(c.facts.code);
	if (base == c.data.tables.bases.end() || !c.facts.identified || c.facts.itemLevel <= UnknownLevel) {
		return;
	}
	const auto crafts = CraftsFor(c);
	if (crafts.empty()) {
		return;
	}
	const Row& row = crafts.front()->row;
	const int wanted = WantedAffixLevel(c.facts);
	if (const int level = CraftLevelFor(row.lvl, row.plvl, row.ilvl, c.facts.itemLevel, base->second.level, base->second.magicLevel,
	                                    c.wearer.level, wanted);
	    level > 0) {
		out.push_back("Craft at level " + std::to_string(level) + "+ for affix level " + std::to_string(wanted) + "+");
	}
}

inline void TotalNote(const Context& c, Lines& out) {
	if (!c.facts.identified) {
		return;
	}
	if (std::string line = TotalLine(c.data.skills, c.facts, c.wearer.classId, c.strings); !line.empty()) {
		out.push_back(std::move(line));
	}
}

inline void SwapNote(const Context& c, Lines& out) {
	if (std::string line = SwapLine(c.facts, c.wearer); !line.empty()) {
		out.push_back(std::move(line));
	}
}

// "Cube for crafting recipes"; in the cube, one line per rune and gem that crafts the item
inline void CraftNote(const Context& c, Lines& out) {
	const auto crafts = CraftsFor(c);
	if (crafts.empty()) {
		return;
	}
	if (c.facts.inCube) {
		// several rows name the same craft (ingredient stacks, loose ingredients): one line per rune and gem, the last
		// row's name for it
		std::vector<std::pair<std::string, std::string>> list;  // ingredients, family
		for (const Craft* craft : crafts) {
			if (craft->ingredients.empty()) {
				continue;
			}
			const auto it = std::find_if(list.begin(), list.end(), [&](const auto& e) { return e.first == craft->ingredients; });
			if (it == list.end()) {
				list.emplace_back(craft->ingredients, craft->family);
			} else {
				it->second = craft->family;
			}
		}
		for (const auto& [ingredients, family] : list) {
			out.push_back(family + ": " + ingredients);
		}
		if (!list.empty()) {
			return;
		}
	}
	out.emplace_back("Cube for crafting recipes");
}

inline void SocketUpgradeNote(const Context& c, Lines& out) {
	if (!CubeRefuses(c.facts, false) && UpgradeAddsSockets(c.data.tables, c.data.recipes, c.data.bases, c.facts, c.match)) {
		out.emplace_back("Upgrade before corrupting: more sockets possible");
	}
}

inline void BossNote(const Context& c, Lines& out) {
	std::string names;
	const std::pair<boss::Boss, const char*> bosses[] = {
	    {boss::Boss::DClone, "D.Clone"}, {boss::Boss::Lucion, "Lucion"}, {boss::Boss::Rathma, "Rathma"}};
	for (const auto& [which, name] : bosses) {
		if (boss::Suits(which, c.facts, c.data.recipes)) {
			names += (names.empty() ? "" : " / ") + std::string(name);
		}
	}
	if (!names.empty()) {
		out.push_back("Good for: " + names);
	}
}

inline void MaxBlockNote(const Context& c, Lines& out) {
	const Wearer& w = c.wearer;
	if (!c.facts.identified || !c.facts.Is("shld") || w.classId < 0 || w.classId >= BlockClasses) {
		return;
	}
	// the item's toblock already holds its base's block
	const int total = c.data.tables.blockFactor[static_cast<size_t>(w.classId)] + c.facts.stats.toBlock + w.otherToBlock;
	if (const int dexterity = MaxBlockDexterity(total, w.level); dexterity > 0) {
		out.push_back("Max block: " + std::to_string(dexterity) + " dexterity");
	}
}

inline constexpr size_t RunewordsOutsideCube = 5;

inline void BrickNote(const Context& c, Lines& out) {
	if (!brick::Suits(c.data.tables, c.facts, c.wearer.classId)) {
		return;
	}
	if (const std::string chance = brick::RareChance(c.data.recipes, c.facts, c.match); !chance.empty()) {
		out.push_back("Good base to corrupt: " + chance + " to become a " + pd2rx::shard::Coloured('9', "Rare"));
	}
}

// One line per rune and gem that gives this item sockets in the Cube
inline void SocketRecipeNote(const Context& c, Lines& out) {
	if (c.facts.sockets != 0 || c.facts.filled || c.facts.runeword || CubeRefuses(c.facts, false) ||
	    MaxSockets(c.data.tables, c.facts.code, 99) == 0) {
		return;
	}
	std::vector<std::string_view> shown;
	for (const SocketRecipe& recipe : c.data.recipes.sockets) {
		if (std::find(shown.begin(), shown.end(), recipe.ingredients) == shown.end() && c.match(recipe.row)) {
			shown.push_back(recipe.ingredients);
			out.push_back("Socket recipe: " + recipe.ingredients);
		}
	}
}

// "Phoenix (65): Vex Vex Lo Jah", highest level first, then by the name shown; 5 outside the Cube, then how many more
inline void RunewordNote(const Context& c, Lines& out) {
	const auto fits = RunewordsFor(c.data.tables, c.data.runewords, c.facts, c.wearer.classId);
	if (fits.empty()) {
		return;
	}
	std::vector<std::pair<std::string, Fit>> named;
	for (const Fit& fit : fits) {
		// the name is the line's label: a string's own colour codes would split it (BRODIABLO/Diablo#1832)
		named.emplace_back(maps::Plain(c.namer(*fit.word)), fit);
	}
	std::stable_sort(named.begin(), named.end(), [](const auto& a, const auto& b) {
		return a.second.level != b.second.level ? a.second.level > b.second.level : a.first < b.first;
	});
	out.emplace_back("Runewords that fit:");
	const size_t shown = c.facts.inCube ? fits.size() : std::min(fits.size(), RunewordsOutsideCube);
	for (size_t i = 0; i < shown; ++i) {
		const auto& [name, fit] = named[i];
		std::string runes;
		for (const std::string& code : fit.word->runes) {
			const auto rune = c.data.runewords.runes.find(code);
			runes += (runes.empty() ? "" : " ") + (rune != c.data.runewords.runes.end() ? rune->second.label : code);
		}
		out.push_back(name + " (" + std::to_string(fit.level) + "): " +
		              pd2rx::shard::Coloured(pd2rx::upgrade_note::OrangeCode, runes));
	}
	if (shown < fits.size()) {
		out.push_back("+" + std::to_string(fits.size() - shown) + " more in the Cube");
	}
}

using Note = void (*)(const Context&, Lines&);
inline constexpr Note Notes[] = {AffixNote, CraftLevelNote, CraftNote, TotalNote, SwapNote, SocketUpgradeNote, BossNote, MaxBlockNote};
// the long list last
inline constexpr Note BaseNotes[] = {TotalNote, SwapNote, BrickNote, SocketRecipeNote, RunewordNote};

// Whether an item of this quality can have notes: sets and uniques only their skill totals (uniques also as maps)
inline auto Noted(int quality) -> bool { return quality >= LowQuality && quality <= Crafted; }

// Magic, rare and crafted items take `Notes`, non-magic ones `BaseNotes`, sets and uniques `TotalNote`. A boss entry item
// then takes its checklist; a white, magic, rare or unique map its map notes
inline auto Collect(const Context& c) -> Lines {
	Lines out;
	const int quality = c.facts.quality;
	if (quality == Magic || quality == Rare || quality == Crafted) {
		for (const Note note : Notes) {
			note(c, out);
		}
	} else if (quality >= LowQuality && quality <= Superior) {
		for (const Note note : BaseNotes) {
			note(c, out);
		}
	} else if (quality == Set || quality == Unique) {
		TotalNote(c, out);
	}
	if (c.facts.identified) {
		for (std::string& line : BossChecklist(c.facts.code, c.facts.bossTier)) {
			out.push_back(std::move(line));
		}
	}
	maps::MapNotes(c.data.maps, c.facts.code, quality == Unique, c.facts.identified || quality <= Superior, c.facts.rolls,
	               {c.wearer.level, c.wearer.ownXp}, out);
	return out;
}

}  // namespace pd2rx::item_notes
