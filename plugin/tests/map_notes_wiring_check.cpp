// Host check of the wired map notes (BRODIABLO/Diablo#1538): stat entries as the game stores them, through
// stats_read.h, notes.h and map_notes.h, against pd2rX's committed tables and English strings. Every danger limit at
// and one point below, the recoloured text, all 40 boss lines and the Experience line.
#include "item_note_colours.h"
#include "item_notes/map_character.h"
#include "item_notes/map_clears.h"
#include "item_notes/mode.h"
#include "item_notes/notes.h"
#include "item_notes/stats_read.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>

using namespace pd2rx::item_notes;
namespace lines = pd2::corruption_lines;
using maps::Colour;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

static auto Read(const std::string& name) -> std::string {
	std::ifstream in(std::string(PD2RX_EXCEL_DIR) + "/" + name, std::ios::binary);
	std::ostringstream out;
	out << in.rdbuf();
	return out.str();
}

static Data g_data;
static StatIds g_ids;
static std::map<std::string, int> g_stat;  // itemstatcost row by name
static std::string g_strings;

// The English text of a string key in item-modifiers.json
static auto Text(const std::string& key) -> std::string {
	size_t at = g_strings.find("\"Key\": \"" + key + "\"");
	if (at == std::string::npos) {
		return {};
	}
	at = g_strings.find("\"enUS\": \"", at);
	if (at == std::string::npos) {
		return {};
	}
	at += 9;
	return g_strings.substr(at, g_strings.find('"', at) - at);
}

using Entries = std::initializer_list<std::pair<const char*, int>>;

static auto Item(const char* code, int quality, Entries entries) -> Facts {
	Facts f;
	f.code = code;
	f.quality = quality;
	f.identified = true;
	for (const auto& [name, value] : entries) {
		check(std::string("stat ") + name, g_stat.count(name) == 1);
		AddStat(g_ids, f, g_stat[name], 0, value);
	}
	return f;
}

static auto NotesOf(const Facts& facts) -> Lines {
	Context c {.data = g_data, .facts = facts};
	return Collect(c);
}

static auto Coded(char code, const std::string& text) -> std::string { return std::string(lines::Lead) + code + text; }

// A description line as the game writes it, from the stat's strings
static auto Line(const char* stat, int value, bool group = false) -> std::string {
	const auto i = g_data.maps.tables.maps.empty() ? 0 : g_ids.mapStats.at(g_stat.at(stat));
	const maps::StatKeys& keys = g_data.maps.keys[static_cast<size_t>(i)];
	const maps::LineKey& key = group ? (value < 0 ? keys.groupNegative : keys.groupPositive)
	                                 : (value < 0 ? keys.negative : keys.positive);
	std::string out = Text(key.first);
	check(std::string("string of ") + stat, !out.empty() && (key.second.empty() || !Text(key.second).empty()));
	if (!key.second.empty()) {
		out += " " + std::to_string(value) + "% " + Text(key.second);
	}
	return out;
}

static auto Recoloured(const Facts& f, const std::string& body) -> maps::Recoloured {
	const auto map = g_data.maps.tables.maps.find(f.code);
	const maps::Kind kind = map == g_data.maps.tables.maps.end() ? maps::Kind::NotAMap : map->second.kind;
	return maps::Recolour(body, maps::DangerColours(f.code, kind, f.rolls), f.rolls, g_data.maps.keys, Text);
}

static const std::string Other = "Item Level: 1\nCorrupted\n" + Coded('5', "Monsters are immune to Fire") + Coded('0', "") +
                                 "\nMap Tier: 3";

// The line of `stat` among other lines comes out in `want`, and every other line byte-identical
static void Expect(const std::string& what, const Facts& f, const char* stat, int value, Colour want, bool group = false) {
	const std::string line = Line(stat, value, group), body = Other + "\n" + line + "\nSocketed (2)";
	const auto out = Recoloured(f, body);
	const std::string red = Other + "\n" + Coded('1', line) + Coded('3', "") + "\nSocketed (2)";
	const std::string purple = Other + "\n" + Coded(';', line) + Coded('3', "") + "\nSocketed (2)";
	// the restored code is the one active before: the other lines end on '0'
	const auto restored = [](std::string s) {
		const size_t at = s.rfind(Coded('3', ""));
		return at == std::string::npos ? s : s.replace(at, lines::Lead.size() + 1, Coded('0', ""));
	};
	const std::string expected = want == Colour::None ? body : restored(want == Colour::Red ? red : purple);
	// the grouped line carries every stat of the group; a single line leaves the others of a pair or four unfound
	check(what, out.text == expected && (!group || out.missing == 0));
}

// `entries` for one stat, at `value`
static void One(const char* code, const char* stat, int value, Colour want, Entries also = {}) {
	Facts f = Item(code, Rare, also);
	AddStat(g_ids, f, g_stat[stat], 0, value);
	Expect(std::string(code) + " " + stat + " " + std::to_string(value), f, stat, value, want);
}

static auto CodeOf(maps::Kind kind) -> std::string {
	for (const auto& [code, map] : g_data.maps.tables.maps) {
		if (map.kind == kind) {
			return code;
		}
	}
	return {};
}

static void Limits() {
	constexpr Colour N = Colour::None, R = Colour::Red, P = Colour::Purple;
	const std::string t1 = CodeOf(maps::Kind::Tier1), unique = CodeOf(maps::Kind::Unique);
	const char* m = t1.c_str();
	const std::pair<const char*, int> corrupted {"corrupted", 80};
	for (const auto& [stat, value, want] : std::initializer_list<std::tuple<const char*, int, Colour>> {
	         {"map_mon_crushingblow", 14, N}, {"map_mon_crushingblow", 15, R}, {"map_mon_crushingblow", 24, R},
	         {"map_mon_crushingblow", 25, P}, {"map_mon_deadlystrike", 3, N}, {"map_mon_deadlystrike", 4, R},
	         {"map_mon_deadlystrike", 9, R}, {"map_mon_deadlystrike", 10, P}, {"map_mon_maxhp_percent", 14, N},
	         {"map_mon_maxhp_percent", 15, R}, {"map_mon_ed%", 9, N}, {"map_mon_ed%", 10, R},
	         {"map_play_damageresist", -4, N}, {"map_play_damageresist", -5, R}, {"map_play_damageresist", -14, R},
	         {"map_play_damageresist", -15, P}}) {
		One(m, stat, value, want);
	}
	One(m, "map_mon_maxhp_percent", 24, N, {corrupted});
	One(m, "map_mon_maxhp_percent", 25, R, {corrupted});
	One(m, "map_mon_ed%", 14, N, {corrupted});
	One(m, "map_mon_ed%", 15, R, {corrupted});

	// the grouped and single lines of both speed stats
	for (const auto& [value, want] : std::initializer_list<std::pair<int, Colour>> {{19, N}, {20, R}}) {
		const Facts f = Item(m, Rare, {{"map_mon_fasterattackrate", value}, {"map_mon_fastercastrate", value}});
		Expect("monster speed group " + std::to_string(value), f, "map_mon_fasterattackrate", value, want, true);
		Expect("monster ias " + std::to_string(value), f, "map_mon_fasterattackrate", value, want);
		Expect("monster fcr " + std::to_string(value), f, "map_mon_fastercastrate", value, want);
	}
	for (const auto& [value, want] : std::initializer_list<std::pair<int, Colour>> {{0, N}, {-1, R}, {-19, R}, {-20, P}}) {
		const Facts f = Item(m, Rare, {{"map_play_fasterattackrate", value}, {"map_play_fastercastrate", value}});
		Expect("player speed group " + std::to_string(value), f, "map_play_fasterattackrate", value, want, true);
		Expect("player ias " + std::to_string(value), f, "map_play_fasterattackrate", value, want);
		Expect("player fcr " + std::to_string(value), f, "map_play_fastercastrate", value, want);
	}
	// the wide rows of new maps colour as the old ones (BRODIABLO/Diablo#1800)
	for (const auto& [value, want] : std::initializer_list<std::pair<int, Colour>> {{-19, R}, {-45, P}}) {
		const Facts f = Item(m, Rare, {{"map_play_ias_wide", value}, {"map_play_fcr_wide", value}});
		Expect("wide speed group " + std::to_string(value), f, "map_play_ias_wide", value, want, true);
		Expect("wide ias " + std::to_string(value), f, "map_play_ias_wide", value, want);
		Expect("wide fcr " + std::to_string(value), f, "map_play_fcr_wide", value, want);
	}
	for (const auto& [value, want] : std::initializer_list<std::pair<int, Colour>> {{-2, N}, {-3, R}}) {
		const Facts f = Item(m, Rare, {{"map_play_maxfireresist", value}, {"map_play_maxlightresist", value},
		                               {"map_play_maxcoldresist", value}, {"map_play_maxpoisonresist", value}});
		Expect("max res group " + std::to_string(value), f, "map_play_maxfireresist", value, want, true);
		for (const char* stat : {"map_play_maxfireresist", "map_play_maxlightresist", "map_play_maxcoldresist",
		                         "map_play_maxpoisonresist"}) {
			Expect(std::string(stat) + " " + std::to_string(value), f, stat, value, want);
		}
	}

	// extra damage: one stat colours a line per kind
	const auto extra = [&](const std::string& code, int kinds, Colour want) {
		const char* stats[] = {"map_mon_phys_as_extra_ltng", "map_mon_phys_as_extra_fire", "map_mon_phys_as_extra_cold",
		                       "map_mon_phys_as_extra_mag"};
		Facts f = Item(code.c_str(), Rare, {});
		for (int i = 0; i < kinds; ++i) {
			AddStat(g_ids, f, g_stat[stats[i]], 0, 20);
		}
		for (int i = 0; i < kinds; ++i) {
			Expect(code + " " + std::to_string(kinds) + " kinds, " + stats[i], f, stats[i], 20, want);
		}
	};
	extra(t1, 1, N);
	extra(t1, 2, R);
	extra(unique, 2, N);
	extra(unique, 3, R);
	extra(t1, 3, R);
	extra(t1, 4, P);

	for (const char* stat : {"map_glob_add_mon_doll", "map_glob_add_mon_souls", "map_glob_add_mon_succ",
	                         "map_glob_add_mon_shriek"}) {
		One("m01", stat, 690, P);
	}
	One("m01", "map_glob_add_mon_horde", 698, R);
	One("m10", "map_glob_add_mon_souls", 935, R);
	One("m09", "map_glob_extra_boss", 1, R);
	One("m01", "map_glob_extra_boss", 1, N);
	One("m01", "map_mon_pierce", 29, N);
	One("m01", "map_mon_pierce", 30, R);
	Expect("pierce group", Item("m01", Rare, {{"map_mon_pierce", 30}}), "map_mon_pierce", 30, R, true);
}

// The limits that depend on the character, on the committed tables and English strings (BRODIABLO/Diablo#1799)
static void CharacterLimits() {
	const std::string t1 = CodeOf(maps::Kind::Tier1);
	const maps::Map& map = g_data.maps.tables.maps.at(t1);
	for (const auto& [level, rating] : {std::pair {87, 4180}, {88, 4226}, {89, 4272}, {92, 4408}}) {
		check("attack rating " + std::to_string(level), maps::MonsterToHit(g_data.maps.tables, level) == rating);
	}
	// the penalty of the committed table
	{
		const std::string difficulty = Read("difficultylevels.txt");
		const lines::Table t = lines::ParseTable(difficulty);
		const int name = t.Column("Name"), penalty = t.Column("ResistPenalty");
		int hell = 0;
		for (const auto& row : t.rows) {
			if (lines::Table::Cell(row, name) == "Hell") {
				hell = std::atoi(std::string(lines::Table::Cell(row, penalty)).c_str());
			}
		}
		check("Hell resist penalty", hell == maps::HellResistPenalty);
	}
	// a level 90 sorceress: 1000 life, 75 resistances, no hit recovery
	const maps::Character c {.classId = 1, .level = 90, .maxLife256 = 1000 * 256, .fireRes = 75, .coldRes = 75,
	                         .lightRes = 75, .baseDefense = 2000};
	for (const auto& [stat, value] : std::initializer_list<std::pair<const char*, int>> {
	         {"map_play_hpregen", -2000}, {"map_play_fireresist", -20}, {"map_play_coldresist", -20},
	         {"map_play_lightresist", -20}, {"map_play_poisonresist", -20}, {"map_play_ac%", -90}, {"map_play_ac%_wide", -90},
	         {"map_play_fastergethitrate", -35}, {"map_mon_tohit", 300}}) {
		Facts f = Item(t1.c_str(), Rare, {{stat, value}});
		if (std::string(stat) == "map_play_poisonresist") {
			AddStat(g_ids, f, g_stat["map_play_fireresist"], 0, value);
		}
		const std::string line = Line(stat, value), body = Other + "\n" + line;
		const auto colours = maps::MapColoursFor(t1, map, g_data.maps.tables, f.rolls, &c);
		const auto out = maps::Recolour(body, colours, f.rolls, g_data.maps.keys, Text);
		check(std::string("character line ") + stat, out.text != body && out.red + out.purple == 1);
		check(std::string("no character ") + stat,
		      maps::MapColoursFor(t1, map, g_data.maps.tables, f.rolls, nullptr) == maps::Colours {});
	}
	// a character that was not read colours nothing; the fixed limits stay, and the stronger colour wins
	const maps::Character unread;
	const Facts f = Item(t1.c_str(), Rare, {{"map_play_hpregen", -2000}, {"map_mon_crushingblow", 25}});
	const auto colours = maps::MapColoursFor(t1, map, g_data.maps.tables, f.rolls, &unread);
	check("unread character", colours == maps::DangerColours(t1, map.kind, f.rolls));
	check("fixed limit kept", maps::MapColoursFor(t1, map, g_data.maps.tables, f.rolls, &c)[static_cast<size_t>(maps::MapStat::Crush)] ==
	                              Colour::Purple);
}

static void Text_() {
	const Facts f = Item("m01", Rare, {{"map_mon_deadlystrike", 10}, {"map_mon_crushingblow", 15}});
	const std::string deadly = Line("map_mon_deadlystrike", 10), crush = Line("map_mon_crushingblow", 15);
	// a line the corruption already reddened, and one with its own code
	const std::string body = Coded('1', deadly) + Coded('3', "") + "\n" + Coded('3', crush) + "\nplain";
	const auto out = Recoloured(f, body);
	check("own codes give way", out.text == Coded(';', deadly) + Coded('3', "") + "\n" + Coded('1', crush) + Coded('3', "") + "\nplain");
	check("counts", out.red == 1 && out.purple == 1 && out.missing == 0);
	const auto none = Recoloured(f, "Monsters have " + Text("ModStr5qMap") + "x\nsomething else");
	check("a line not found stays", none.missing == 1 && none.red == 0);
	// a penalty takes the stat's negative string
	maps::LineKeys keys;
	keys[static_cast<size_t>(maps::MapStat::Crush)] = {{"up", ""}, {"down", ""}, {}, {}};
	maps::Colours red {};
	red[static_cast<size_t>(maps::MapStat::Crush)] = Colour::Red;
	maps::Rolls penalty;
	penalty[maps::MapStat::Crush] = -1;
	const auto signed_ = maps::Recolour("up\ndown", red, penalty, keys, [](const std::string& key) { return key; });
	check("negative string", signed_.text == "up\n" + Coded('1', "down") + Coded('3', ""));
	check("no English fallback", maps::Recolour(body, maps::DangerColours("m01", maps::Kind::Tier1, f.rolls), f.rolls,
	                                            g_data.maps.keys, [](const std::string&) { return std::string {}; })
	                                     .text == body);
}

static void Boss() {
	const char* P = "Physical";
	const std::pair<const char*, const char*> expected[] = {
	    {"m01", "Magic"}, {"m02", "Fire / Cold"}, {"m03", "Cold"},
	    {"m04", "Poison"}, {"m05", "Cold"}, {"m06", "Fire"},
	    {"m07", "Fire / Poison"}, {"m08", "Magic"}, {"m09", "Fire / Magic"},
	    {"m10", "Fire / Lightning"}, {"m11", P}, {"m12", "Cold / Lightning"},
	    {"m13", "Poison"}, {"m14", ""}, {"m15", "Fire / Lightning"}, {"m16", "Fire"},
	    {"m17", "Lightning"}, {"m18", "Cold"}, {"m19", P}, {"m20", "Magic"},
	    {"m21", "Fire"}, {"m22", "Magic"}, {"m23", "Fire / Poison"},
	    {"m24", "Poison"}, {"m25", "Fire"}, {"m26", "Poison"}, {"m27", P},
	    {"m28", "Lightning"}, {"m29", "Fire"}, {"m30", "Fire / Cold / Magic"},
	    {"m31", "Fire / Cold / Lightning"}, {"m32", "Cold / Lightning"},
	    {"m33", "Fire / Lightning / Magic"}, {"m34", "Fire / Lightning / Poison"},
	    {"m35", "Cold / Lightning / Poison / Magic"}, {"m36", "Fire / Cold / Lightning / Poison"},
	    {"m37", ""}, {"m38", "Fire / Lightning"}, {"m39", "Lightning / Poison / Magic"},
	    {"m40", "Fire"}};
	for (const auto& [code, types] : expected) {
		const Lines out = NotesOf(Item(code, Normal, {}));
		const Lines want = types[0] == '\0' ? Lines {} : Lines {std::string("Boss damage: ") + types};
		// the text without the element colours (BRODIABLO/Diablo#1832), and the line as shown keeps the colour rule
		Lines plain;
		for (const std::string& line : out) {
			plain.push_back(note_colours::ReadLine(line).text);
			check(std::string("boss colours ") + code, note_colours::Keeps(line));
		}
		check(std::string("boss ") + code, plain == want);
	}
}

// Physical damage of its own or from base damage, read from the committed tables: monstats base damage, the MinDam of
// its skills, its missiles and their sub-missiles, and the same for what it spawns. SrcDam adds nothing to no base damage.
struct MonsterTables {
	std::string text[3];
	std::map<std::string, std::map<std::string, std::string>> rows[3];  // monstats, skills, missiles by lower-case name

	MonsterTables() {
		const std::pair<const char*, const char*> files[] = {
		    {"monstats.txt", "Id"}, {"skills.txt", "skill"}, {"missiles.txt", "Missile"}};
		for (int i = 0; i < 3; ++i) {
			text[i] = Read(files[i].first);
			const lines::Table t = lines::ParseTable(text[i]);
			const int key = t.Column(files[i].second);
			check(std::string("rows of ") + files[i].first, key >= 0 && !t.rows.empty());
			for (const auto& row : t.rows) {
				auto& out = rows[i][Lower(lines::Table::Cell(row, key))];
				for (size_t c = 0; c < t.header.size(); ++c) {
					out[std::string(t.header[c])] = lines::Table::Cell(row, static_cast<int>(c));
				}
			}
		}
	}
	static auto Lower(std::string_view text) -> std::string {
		std::string out(text);
		std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return out;
	}
	static auto Positive(std::map<std::string, std::string>& row, const char* column) -> bool {
		return std::atoi(row[column].c_str()) > 0;
	}
	auto Missile(const std::string& name, std::set<std::string>& seen) -> bool {
		const auto it = rows[2].find(Lower(name));
		if (it == rows[2].end() || !seen.insert("missile " + it->first).second) {
			return false;
		}
		auto& row = it->second;
		bool found = Positive(row, "MinDamage") || Positive(row, "MaxDamage");
		for (const char* column : {"SubMissile1", "SubMissile2", "SubMissile3", "HitSubMissile1", "HitSubMissile2",
		                           "HitSubMissile3", "HitSubMissile4", "ExplosionMissile"}) {
			found = found || Missile(row[column], seen);
		}
		return found;
	}
	auto Physical(const std::string& id, std::set<std::string>& seen) -> bool {
		const auto it = rows[0].find(Lower(id));
		if (it == rows[0].end() || !seen.insert("monster " + it->first).second) {
			return false;
		}
		auto& row = it->second;
		bool found = Positive(row, "A1MaxD(H)") || Positive(row, "A2MaxD(H)") || Positive(row, "S1MaxD(H)");
		for (const char* column : {"MissA1", "MissA2", "MissS1", "MissS2", "MissS3", "MissS4", "MissC", "MissSQ"}) {
			found = found || Missile(row[column], seen);
		}
		for (int i = 1; i <= 8; ++i) {
			const auto skill = rows[1].find(Lower(row["Skill" + std::to_string(i)]));
			if (skill == rows[1].end()) {
				continue;
			}
			found = found || Positive(skill->second, "MinDam") || Positive(skill->second, "MaxDam");
			for (const char* column : {"srvmissile", "srvmissilea", "srvmissileb", "srvmissilec"}) {
				found = found || Missile(skill->second[column], seen);
			}
		}
		return found || Physical(row["spawn"], seen);
	}
};

// A map with one boss records Physical only where the tables give that boss physical damage
static void BossPhysical() {
	const std::pair<const char*, const char*> single[] = {
	    {"m01", "act2hireTraitorBoss"}, {"m02", "ThroneBoss"}, {"m03", "IceBoss"}, {"m04", "torajanBoss"},
	    {"m05", "CanyonBoss"}, {"m06", "megademonboss"}, {"m08", "ArcaneBoss"}, {"m09", "SiegeBoss"}, {"m10", "AshenBoss"},
	    {"m11", "MarketBoss"}, {"m12", "CowBoss"}, {"m13", "unravelerboss"}, {"m15", "archerBoss"},
	    {"m16", "westmarchMapBoss"}, {"m17", "SewerBoss"}, {"m18", "BastionBoss"}, {"m19", "KyovoshadBoss"},
	    {"m20", "doomknight3LibraryBoss"}, {"m21", "lernaeanhydra2"}, {"m22", "leoricMapBoss"}, {"m23", "TombBoss"},
	    {"m24", "spiderboss"}, {"m25", "TortureHallsBoss"}, {"m26", "PoisonedWellBoss"}, {"m27", "DemonRoadBoss"},
	    {"m28", "DarkTempleBoss"}, {"m29", "DescentBoss"}, {"m30", "fingermageboss"}, {"m31", "siegebeastMapBoss"},
	    {"m32", "KanemithBoss"}, {"m40", "NaKrulBoss"}};
	MonsterTables tables;
	for (const auto& [code, boss] : single) {
		check(std::string("row ") + boss, tables.rows[0].count(MonsterTables::Lower(boss)) == 1);
		std::set<std::string> seen;
		if (!tables.Physical(boss, seen)) {
			for (const maps::BossDamage& row : maps::BossDamages) {
				if (row.code == code) {
					check(std::string("no physical damage ") + code, (row.types & maps::Physical) == 0);
				}
			}
		}
	}
}

static void Experience() {
	const auto has = [](const Lines& out, const std::string& line) {
		return std::find(out.begin(), out.end(), line) != out.end();
	};
	const auto any = [](const Lines& out) {
		return std::any_of(out.begin(), out.end(), [](const std::string& l) { return l.find("Experience") != std::string::npos; });
	};
	const Entries first = {{"map_glob_density", 33}, {"map_glob_monsterrarity", 35}, {"map_play_addexperience", 11}};
	check("worked example 1", has(NotesOf(Item("m01", Magic, first)), "1.49x Experience"));
	check("worked example 2", has(NotesOf(Item("m07", Rare, {{"map_glob_density", 100}, {"map_glob_monsterrarity", 55},
	                                                       {"map_play_addexperience", 20}, {"map_glob_add_mon_souls", 935}})),
	                              "2.11x Experience"));
	// BRODIABLO/Diablo#2051: density and rarity weigh by the map's own pack share; m12 has the lowest (.38), m15 the
	// highest (.59), a dungeon has no clear data and keeps .56
	const std::string dungeon = CodeOf(maps::Kind::Dungeon);
	for (const auto& [code, dense, rare] : std::initializer_list<std::tuple<std::string, const char*, const char*>> {
	         {"m12", "1.31x", "1.19x"}, {"m15", "1.21x", "1.29x"}, {"m28", "1.29x", "1.21x"}, {dungeon, "1.22x", "1.28x"}}) {
		check(code + " own share, density",
		      has(NotesOf(Item(code.c_str(), Rare, {{"map_glob_density", 50}})), std::string(dense) + " Experience"));
		check(code + " own share, rarity",
		      has(NotesOf(Item(code.c_str(), Rare, {{"map_glob_monsterrarity", 50}})), std::string(rare) + " Experience"));
	}
	for (const maps::Kind kind : {maps::Kind::Tier1, maps::Kind::Tier2, maps::Kind::Tier3, maps::Kind::Dungeon}) {
		const std::string code = CodeOf(kind);
		// a roll of 100 reads 2 - share for density and 1 + share for rarity
		const double share = maps::PackShareOf(maps::MapClears, code);
		for (const int quality : {Normal, Magic, Rare}) {
			check(code + " density", has(NotesOf(Item(code.c_str(), quality, {{"map_glob_density", 100}})), maps::RollsLine(2.0 - share)));
			check(code + " rarity",
			      has(NotesOf(Item(code.c_str(), quality, {{"map_glob_monsterrarity", 100}})), maps::RollsLine(1.0 + share)));
			check(code + " no roll", !any(NotesOf(Item(code.c_str(), quality, {{"map_mon_crushingblow", 20}}))));
			check(code + " corrupted",
			      !any(NotesOf(Item(code.c_str(), quality, {{"map_glob_density", 100}, {"corrupted", 80}}))));
		}
	}
	// fortify 50 alone changes nothing, one experience point on top is the smallest value shown
	check("1.00x hidden", !any(NotesOf(Item("m01", Rare, {{"map_glob_skirmish_mode", 50}}))));
	check("1.01x shown", has(NotesOf(Item("m01", Rare, {{"map_glob_skirmish_mode", 50}, {"map_play_addexperience", 1}})),
	                         "1.01x Experience"));
	const std::string unique = CodeOf(maps::Kind::Unique);
	check("unique map type", !any(NotesOf(Item(unique.c_str(), Unique, {{"map_glob_density", 100}}))));
	check("unique quality", !any(NotesOf(Item("m01", Unique, {{"map_glob_density", 100}}))));
	Facts unidentified = Item("m01", Rare, {{"map_glob_density", 100}});
	unidentified.identified = false;
	check("unidentified", !any(NotesOf(unidentified)) && NotesOf(unidentified).size() == 1);
}

// The "at Level" line's data and place (BRODIABLO/Diablo#1798)
static auto LevelLineOf(const Facts& facts, int level, int ownXp = 0) -> std::string {
	Context c {.data = g_data, .facts = facts};
	c.wearer.level = level;
	c.wearer.ownXp = ownXp;
	for (const std::string& line : Collect(c)) {
		if (line.find(" at Level ") != std::string::npos) {
			return line;
		}
	}
	return {};
}

// The table of docs/features/map-clear-sizes.md: the plugin's columns by map code
static auto DocClears() -> std::map<std::string, std::array<int, 5>> {
	std::ifstream in(std::string(PD2RX_EXCEL_DIR) + "/../../../../docs/features/map-clear-sizes.md", std::ios::binary);
	std::map<std::string, std::array<int, 5>> out;
	bool table = false;
	for (std::string row; std::getline(in, row);) {
		if (row.find("<!-- table:") == 0) {
			table = true;
		} else if (row.find("<!-- end of table") == 0) {
			table = false;
		} else if (table && row.find("| m") == 0 && row.find("| Map ") != 0) {
			std::vector<std::string> cells;
			std::istringstream split(row.substr(1));
			for (std::string cell; std::getline(split, cell, '|');) {
				const size_t from = cell.find_first_not_of(' '), to = cell.find_last_not_of(' ');
				cells.push_back(from == std::string::npos ? std::string {} : cell.substr(from, to - from + 1));
			}
			// Map, Level name, Levels, Layouts, Monsters, Range, Path tiles, Range, Separate areas, Arrival rule, Champions,
			// Uniques, Unique minions
			const auto number = [&](size_t column) { return std::atoi(cells.at(column).c_str()); };
			out[cells.at(0)] = {number(4), number(6), number(10), number(11), number(12)};
		}
	}
	return out;
}

static void ValueLine() {
	const auto doc = DocClears();
	check("the doc table has 40 maps", doc.size() == 40);
	int tier = 0;
	for (const auto& [code, map] : g_data.maps.tables.maps) {
		if (!maps::IsTierMap(map.kind)) {
			check(code + " has no clear data", maps::MapClears.count(code) == 0);
			continue;
		}
		++tier;
		const auto own = maps::MapClears.find(code);
		check(code + " is in both tables", own != maps::MapClears.end() && doc.count(code) == 1);
		if (own != maps::MapClears.end() && doc.count(code) == 1) {
			const maps::ClearData& c = own->second;
			const std::array<double, 5> held = {c.monsters, c.pathTiles, c.champions, c.uniques, c.minions};
			check(code + " clear data equals the doc", std::equal(held.begin(), held.end(), doc.at(code).begin()));
		}
	}
	check("29 T1-T3 maps in the average", tier == 29 && maps::MapClears.size() == 29);
	check("own experience stat row", g_stat["item_addexperience"] == maps::AddExperienceStat);

	// every T1-T3 map but m14 and m26, whose values are more than 20% from the loot filter's (map-notes.md)
	std::set<std::string> shown;
	for (const auto& [code, map] : g_data.maps.tables.maps) {
		if (maps::IsTierMap(map.kind) && code != "m14" && code != "m26") {
			shown.insert(code);
		}
	}
	check("27 shown maps", shown.size() == 27);
	for (const auto& [code, map] : g_data.maps.tables.maps) {
		for (const int quality : {Normal, Magic, Rare}) {
			for (const int level : {80, 98}) {
				check(code + " level line", !LevelLineOf(Item(code.c_str(), quality, {}), level).empty() == (shown.count(code) == 1));
			}
		}
		check(code + " corrupted level line",
		      !LevelLineOf(Item(code.c_str(), Rare, {{"corrupted", 80}}), 90).empty() == (shown.count(code) == 1));
	}

	// the written calculation on the committed tables, one map of each tier, worked outside this code as well
	for (const auto& [code, at90, at98] : std::initializer_list<std::tuple<const char*, const char*, const char*>> {
	         {"m20", "0.8", "0.6"}, {"m28", "1.3", "1.0"}, {"m12", "0.8", "1.1"}, {"m07", "1.0", "1.5"}, {"m25", "1.0", "0.9"}}) {
		const Facts f = Item(code, Normal, {});
		check(std::string(code) + " at 90", LevelLineOf(f, 90) == "~" + std::string(at90) + "x at Level 90");
		check(std::string(code) + " at 98", LevelLineOf(f, 98) == "~" + std::string(at98) + "x at Level 98");
	}
	// the map's experience roll, diluted by the character's own
	const Facts white = Item("m28", Normal, {});
	const Facts xp = Item("m28", Rare, {{"map_play_addexperience", 50}});
	check("map experience", LevelLineOf(xp, 90) == "~1.9x at Level 90");
	check("own experience dilutes the map's", LevelLineOf(xp, 90, 100) == "~1.6x at Level 90");
	check("own experience alone cancels", LevelLineOf(white, 90) == LevelLineOf(white, 90, 100));
	check("outside 80 to 98", LevelLineOf(white, 79).empty() && LevelLineOf(white, 99).empty());
	Facts unidentified = Item("m28", Rare, {});
	unidentified.identified = false;
	check("unidentified has no level line", LevelLineOf(unidentified, 90).empty());
	check("notes off adds nothing", Compose(Mode::Off, true, {LevelLineOf(white, 90)}).empty());
}

static void Setting() {
	check("unique maps are noted", Noted(Unique) && Noted(Normal));
	check("sets are noted for their skill totals, no quality outside the game's is", Noted(Set) && !Noted(0));
	check("off", Compose(Mode::Off, true, {}, true).empty() && !Shows(Mode::Off, true));
	check("hint for colours alone", Compose(Mode::Hold, false, {}, true).find("Hold Ctrl") != std::string::npos);
	check("no hint without notes or colours", Compose(Mode::Hold, false, {}, false).empty());
	check("colours alone add no text", Compose(Mode::Hold, true, {}, true).empty());
	check("shows", Shows(Mode::Always, false) && Shows(Mode::Hold, true) && !Shows(Mode::Hold, false));
}

int main() {
	const std::string types = Read("itemtypes.txt"), misc = Read("misc.txt"), stats = Read("itemstatcost.txt");
	g_data.tables = ParseTables(types, Read("armor.txt"), Read("weapons.txt"), misc, Read("charstats.txt"));
	g_data.maps.tables = maps::ParseMapTables(misc, Read("levels.txt"), Read("monstats.txt"), Read("monlvl.txt"),
	                                          Read("experience.txt"));
	g_data.maps.keys = maps::ParseLineKeys(stats);
	g_ids = ParseStatIds(stats);
	const lines::Table t = lines::ParseTable(stats);
	for (size_t id = 0; id < t.rows.size(); ++id) {
		g_stat.emplace(lines::Table::Cell(t.rows[id], t.Column("Stat")), static_cast<int>(id));
	}
	g_strings = Read("../../local/lng/strings/item-modifiers.json");
	check("tables", g_data.maps.tables.maps.size() == 40 && g_ids.mapStats.size() == maps::MapStats + std::size(maps::WideStatNames) && !g_strings.empty());
	Limits();
	CharacterLimits();
	Text_();
	Boss();
	BossPhysical();
	Experience();
	ValueLine();
	Setting();
	std::printf(g_fail == 0 ? "map notes wiring: ok\n" : "map notes wiring: %d failed\n", g_fail);
	return g_fail != 0;
}
