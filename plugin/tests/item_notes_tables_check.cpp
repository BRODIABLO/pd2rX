// Host check of common/item_notes/ against the committed tables (BRODIABLO/Diablo#1536): the brick bases' codes and names,
// the shard chance their note prints and the socket recipe rows. A renamed base or a changed row fails it.
#include "item_notes/notes.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace pd2rx::item_notes;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

static auto Read(const char* name) -> std::string {
	std::ifstream file(std::string(PD2RX_EXCEL_DIR) + "/" + name, std::ios::binary);
	const std::string text {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	check(std::string(name) + " is read", !text.empty());
	return text;
}

static Data g_data;
static std::vector<std::vector<std::string>> g_inputs;  // cubemain inputs 1 to 4 by row

// The first input of a row as far as these items need it; any other token takes none of them
static auto Matches(const Row& row, void* user) -> bool {
	const Facts& f = *static_cast<const Facts*>(user);
	bool ok = row.index < g_inputs.size();
	for (const auto t : ok ? Tokens(g_inputs[row.index][0]) : std::vector<std::string_view> {}) {
		if (const int q = QualityOf(t); q != 0) {
			ok = ok && q == f.quality;
		} else if (t == "nos") {
			ok = ok && f.sockets == 0;
		} else {
			ok = ok && (t == f.code || f.Is(t));
		}
	}
	return ok;
}

static auto Run(const std::string& code, int quality, bool ethereal, int classId) -> Lines {
	Facts f;
	f.code = code;
	f.types = TypesOf(g_data.tables, code);
	f.quality = quality;
	f.itemLevel = 99;
	f.identified = true;
	f.ethereal = ethereal;
	Context c {g_data, f, {classId, 90, 0}, {}, {}};
	c.match = {Matches, &c.facts};
	return Collect(c);
}

static auto Name(std::string_view code) -> std::string {
	const auto it = g_data.tables.names.find(code);
	return it != g_data.tables.names.end() ? it->second : "?" + std::string(code);
}

// The share of the shard's rolls that make a picked base a rare
static constexpr const char* Chance = "50%";

// The committed tables' types give the craft level's weapon groups (BRODIABLO/Diablo#1883)
static void CraftWeapons() {
	static constexpr std::pair<const char*, int> Expected[] = {
	    {"clb", 50}, {"9sp", 50}, {"7cl", 56}, {"7sp", 56}, {"whm", 56}, {"mau", 56}, {"mac", 75}, {"7fl", 75},
	};
	for (const auto& [code, wanted] : Expected) {
		Facts f;
		f.code = code;
		f.types = TypesOf(g_data.tables, code);
		check(std::string("craft level wanted on ") + code, WantedAffixLevel(f) == wanted);
	}
}

static void Bases() {
	static constexpr std::pair<const char*, const char*> Expected[] = {
	    {"glv", "Glaive"}, {"9gl", "Spiculum"}, {"7gl", "Ghost Glaive"}, {"mau", "Maul"}, {"9m9", "War Club"},
	    {"7m7", "Ogre Maul"}, {"pik", "Pike"}, {"9p9", "Lance"}, {"7p7", "War Pike"}, {"ssp", "Short Spear"},
	    {"9s9", "Simbilan"}, {"7s7", "Balrog Spear"}, {"fla", "Flail"}, {"9fl", "Knout"}, {"7fl", "Scourge"},
	    {"whm", "War Hammer"}, {"9wh", "Battle Hammer"}, {"7wh", "Legendary Mallet"}, {"am5", "Maiden Javelin"},
	    {"ama", "Ceremonial Javelin"}, {"amf", "MatriarchalJavelin"}, {"axf", "Hatchet Hands"}, {"9xf", "Fascia"},
	    {"7xf", "War Fist"}, {"gax", "Great Axe"}, {"9ga", "Gothic Axe"}, {"7ga", "Champion Axe"}};
	check("as many picks as expected", std::size(Expected) == std::size(brick::Picks));
	for (const brick::Pick& pick : brick::Picks) {
		const std::string code(pick.code);
		const auto expected = std::find_if(std::begin(Expected), std::end(Expected), [&](const auto& e) { return code == e.first; });
		check(code + ": an expected pick", expected != std::end(Expected));
		if (expected == std::end(Expected)) {
			continue;
		}
		check(code + ": a base named " + expected->second + ", not " + Name(code),
		      g_data.tables.bases.contains(code) && Name(code) == expected->second);
		const std::string note = "Good base to corrupt: " + std::string(Chance) + " to become a " + pd2rx::shard::Coloured('9', "Rare");
		for (const int quality : {Normal, Superior}) {
			const Lines out = Run(code, quality, true, pick.classId);
			check(code + ": the note prints " + Chance, !out.empty() && out[0] == note);
			if (out.empty() || out[0] != note) {
				std::printf("      got: %s\n", out.empty() ? "nothing" : out[0].c_str());
			}
		}
	}
}

static void SocketRows() {
	static const std::vector<std::string> Expected = {
	    "tors,nor,nos: Tal Rune Generic Thul Rune Generic Generic P Topaz",
	    "tors,hiq,nos: Tal Rune Generic Thul Rune Generic Generic P Topaz",
	    "weap,nor,nos: Ral Rune Generic Amn Rune Generic Generic P Amethyst",
	    "weap,hiq,nos: Ral Rune Generic Amn Rune Generic Generic P Amethyst",
	    "helm,nor,nos: Ral Rune Generic Thul Rune Generic Generic P Sapphire",
	    "helm,hiq,nos: Ral Rune Generic Thul Rune Generic Generic P Sapphire",
	    "shld,nor,nos: Tal Rune Generic Amn Rune Generic Generic P Ruby",
	    "shld,hiq,nos: Tal Rune Generic Amn Rune Generic Generic P Ruby",
	    "misl,nor,nos: Tal Rune Generic Amn Rune Generic Generic P Ruby",
	    "\"tors,nor,nos\": Tal Rune Thul Rune Perfect Topaz",
	    "\"weap,nor,nos\": Ral Rune Amn Rune Perfect Amethyst",
	    "\"helm,nor,nos\": Ral Rune Thul Rune Perfect Saphire",
	    "\"shld,nor,nos\": Tal Rune Amn Rune Perfect Ruby",
	};
	std::vector<std::string> rows;
	for (const SocketRecipe& recipe : g_data.recipes.sockets) {
		const auto& in = g_inputs[recipe.row.index];
		std::string row = in[0] + ":";
		for (size_t i = 1; i < in.size(); ++i) {
			const auto tokens = Tokens(in[i]);
			row += tokens.empty() ? "" : " " + Name(tokens.front());
		}
		rows.push_back(row);
	}
	check("the socket recipe rows", rows == Expected);
	if (rows != Expected) {
		for (const std::string& row : rows) {
			std::printf("      row: \"%s\",\n", row.c_str());
		}
	}
	// one base of each kind a recipe row names: the line it shows
	struct Kind {
		const char* code;
		const char* first;
		const char* second;
		bool superior;
	};
	static constexpr Kind Kinds[] = {{"7ga", "Ral", "Amn", true}, {"qui", "Tal", "Thul", true}, {"cap", "Ral", "Thul", true},
	                                 {"buc", "Tal", "Amn", true},
	                                 {"aqv", "Tal", "Amn", false}};
	for (const Kind& kind : Kinds) {
		for (const int quality : {Normal, Superior}) {
			if (quality == Superior && !kind.superior) {
				continue;  // no superior row
			}
			const Lines out = Run(kind.code, quality, false, 4);
			const bool ok = out.size() == 1 && out[0].starts_with("Socket recipe: ") &&
			                out[0].find(kind.first) != std::string::npos && out[0].find(kind.second) != std::string::npos &&
			                out[0].find(pd2rx::upgrade_note::GemGlyph) != std::string::npos;
			check(std::string(kind.code) + ": " + kind.first + " + " + kind.second + " + gem", ok);
			if (!ok) {
				for (const std::string& line : out) {
					std::printf("      got: %s\n", line.c_str());
				}
			}
		}
	}
}

int main() {
	const std::string types = Read("itemtypes.txt"), armor = Read("armor.txt"), weapons = Read("weapons.txt"),
	                  misc = Read("misc.txt"), cube = Read("cubemain.txt");
	g_data.tables = ParseTables(types, armor, weapons, misc, Read("charstats.txt"));
	g_data.recipes = ParseRecipes(cube, g_data.tables);
	const lines::Table t = lines::ParseTable(cube);
	for (const auto& row : t.rows) {
		std::vector<std::string> in;
		for (int i = 1; i <= 4; ++i) {
			in.emplace_back(lines::Table::Cell(row, t.Column("input " + std::to_string(i))));
		}
		g_inputs.push_back(std::move(in));
	}
	Bases();
	CraftWeapons();
	SocketRows();
	std::printf(g_fail == 0 ? "all passed\n" : "%d failed\n", g_fail);
	return g_fail == 0 ? 0 : 1;
}
