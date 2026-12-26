// core-ui: item notes (BRODIABLO/Diablo#1535): the lines of one item, in order. A new note is one function and one entry in
// `Notes`; what it needs to know of the item goes in facts.h.
#pragma once

#include "../cube_refusals.h"
#include "affix_level.h"
#include "boss_eval.h"
#include "max_block.h"
#include "mode.h"
#include "sockets.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace pd2rx::item_notes {

struct Data {
	Tables tables;
	Recipes recipes;
	upgrade::Data bases;  // the upgrade tiers (upgrade_note.h)
};

struct Context {
	const Data& data;
	Facts facts;
	Wearer wearer;
	Matcher match;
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

using Note = void (*)(const Context&, Lines&);
inline constexpr Note Notes[] = {AffixNote, CraftNote, SocketUpgradeNote, BossNote, MaxBlockNote};

// Magic, rare and crafted items only
inline auto Collect(const Context& c) -> Lines {
	Lines out;
	if (c.facts.quality == Magic || c.facts.quality == Rare || c.facts.quality == Crafted) {
		for (const Note note : Notes) {
			note(c, out);
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes
