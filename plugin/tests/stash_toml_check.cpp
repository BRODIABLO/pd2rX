// Host self-check of plugin/common/stash_toml.h (#1808): the add_shared_tabs rewrite.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target stash_toml_check
#include "loader_settings.h"
#include "stash_home.h"
#include "stash_toml.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace ls = pd2::loader_settings;
using pd2::toml_edit::IsSet;
using pd2::toml_edit::WithKey;
using pd2::stash_toml::WithExtraTabs;
using pd2::stash_toml::WithStashKey;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

// #2618: how many lines of `text` set `key` (bare or quoted) in `[d2rcore.stash]`; TOML rejects a file where that is above 1
static auto LiveKeys(const std::string& text, const char* key) -> int {
	int count = 0;
	bool inStash = false;
	for (size_t at = 0; at < text.size();) {
		const size_t nl = text.find('\n', at);
		const std::string line = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
		at = nl == std::string::npos ? text.size() : nl + 1;
		if (const int32_t section = pd2::stash_toml::SectionOf(line.c_str()); section >= 0) {
			inStash = section == 1;
		} else if (inStash && pd2::stash_toml::IsKeyLine(line.c_str(), key)) {
			++count;
		}
	}
	return count;
}

// `text` written to a temp file and read back with ReadKey
static auto ReadBack(const std::string& text, const char* key) -> int32_t {
	const std::filesystem::path path = std::filesystem::temp_directory_path() / "pd2r_stash_toml_check.toml";
	std::ofstream(path, std::ios::binary) << text;
	const int32_t value = pd2::stash_toml::ReadKey(path.wstring(), key);
	std::filesystem::remove(path);
	return value;
}

static auto Slurp(const std::filesystem::path& path) -> std::string {
	std::string text;
	return ls::ReadText(path.wstring(), text) ? text : "<none>";
}

// BRODIABLO/Diablo#1470: the whole restore over a player's file in a temp folder
static auto CheckLoaderSettings() -> void {
	namespace fs = std::filesystem;
	const fs::path dir = fs::temp_directory_path() / "pd2rx_loader_settings_check";
	fs::remove_all(dir);
	fs::create_directories(dir);
	const fs::path mod = dir / "d2rloader.toml", game = dir / "game.toml";
	const auto put = [](const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; };
	// a player's file: an own comment, unknown keys, CRLF, a changed value, a loader template line, another commented out on purpose
	const std::string player =
	    "# my settings\r\n[d2rcore.save_format]\r\nmode = \"extended\"\r\n[d2rcore.game_rules]\r\n"
	    "carried_gold_limit = 0 # the standard game\r\n# 0 to 32767 frames.\r\n# baal_wave_delay_frames = 250\r\n"
	    "[d2rcore.items]\r\n# item_stat_ranges = false\r\nfloor_item_display_limit = 128\r\n[my.own]\r\nkey = [\r\n\t\"[d2rcore.gold]\",\r\n]\r\n";
	put(mod, player);
	const ls::Result first = ls::Restore(mod.wstring(), game.wstring());
	const std::string fixed = Slurp(mod);
	CHECK("the restore writes", first.state == ls::State::Written && first.byHand.empty() && !first.changed.empty());
	bool all = true;
	for (const ls::Setting& s : ls::Settings) {
		all = all && IsSet(fixed, s.section, s.key);
	}
	CHECK("every setting is live afterwards", all);
	CHECK("a value the player set stays, with its comment", fixed.find("carried_gold_limit = 0 # the standard game\r\n") != std::string::npos &&
	                                                            fixed.find("carried_gold_limit = 50505") == std::string::npos);
	CHECK("a commented key stays, the live line follows", fixed.find("# baal_wave_delay_frames = 250\r\nbaal_wave_delay_frames = 125\r\n") != std::string::npos &&
	                                                          fixed.find("# item_stat_ranges = false\r\nitem_stat_ranges = true\r\n") != std::string::npos);
	bool inOrder = true;  // every line of the player's file is still there, in order
	size_t from = 0;
	for (size_t at = 0; at < player.size();) {
		const size_t nl = player.find('\n', at);
		const std::string line = player.substr(at, nl - at + 1);
		const size_t found = fixed.find(line, from);
		inOrder = inOrder && found != std::string::npos;
		from = inOrder ? found + line.size() : from;
		at = nl + 1;
	}
	CHECK("no line of the player's file is lost or moved", inOrder);
	bool crlf = true;
	for (size_t i = 0; i < fixed.size(); ++i) {
		crlf = crlf && (fixed[i] != '\n' || (i > 0 && fixed[i - 1] == '\r'));
	}
	CHECK("new lines are CRLF too", crlf);
	CHECK("the backup holds the file as it was", Slurp(dir / "d2rloader.toml.bak") == player);
	CHECK("a second start changes nothing", ls::Restore(mod.wstring(), game.wstring()).state == ls::State::Unchanged && Slurp(mod) == fixed &&
	                                            !fs::exists(dir / "d2rloader.toml.bak2"));
	put(mod, player);
	CHECK("the same file again keeps one backup", ls::Restore(mod.wstring(), game.wstring()).state == ls::State::Written && !fs::exists(dir / "d2rloader.toml.bak2"));
	put(mod, "[d2rcore.items]\nfloor_item_display_limit = 32\n");
	CHECK("an older backup stays and the new file gets its own", ls::Restore(mod.wstring(), game.wstring()).state == ls::State::Written &&
	          Slurp(dir / "d2rloader.toml.bak") == player && Slurp(dir / "d2rloader.toml.bak2") == "[d2rcore.items]\nfloor_item_display_limit = 32\n");
	// a failed backup means no write
	const auto backup = [&](int i) { return dir / ("d2rloader.toml.bak" + (i > 1 ? std::to_string(i) : std::string())); };
	for (int i = 1; i <= 9; ++i) {  // every backup name is taken by something that is not a copy of the file
		fs::remove(backup(i));
		fs::create_directory(backup(i));
	}
	put(mod, player);
	const ls::Result blocked = ls::Restore(mod.wstring(), game.wstring());
	CHECK("no backup, no write", blocked.state == ls::State::Failed && blocked.changed.empty() && Slurp(mod) == player);
	CHECK("the player is told each line to add", blocked.byHand.find("[d2rcore.gold] enabled = true") != std::string::npos);
	for (int i = 1; i <= 9; ++i) {
		fs::remove(backup(i));
	}
	// the stash minimums count the game-wide value and raise a lower one, as before (#1808, #2182)
	put(game, "[d2rcore.stash]\nadd_shared_tabs = 100\nset_materials_limit = 99\n");
	put(mod, "[d2rcore.stash]\n");
	ls::Restore(mod.wstring(), game.wstring());
	CHECK("a game-wide value at the minimum is left in charge", !IsSet(Slurp(mod), "d2rcore.stash", "add_shared_tabs"));
	CHECK("a game-wide value below it gets the minimum in the mod's file", pd2::stash_toml::ReadKey(mod.wstring(), "set_materials_limit") == 255);
	put(mod, "[d2rcore.stash]\nadd_shared_tabs = 5 # few\nset_materials_limit = 255\n");
	ls::Restore(mod.wstring(), game.wstring());
	CHECK("a live value below the minimum is raised, its comment stays", Slurp(mod).find("add_shared_tabs = 19 # few\n") != std::string::npos);
	// other ways of writing a setting: the value counts, and nothing is added that would break the file
	put(mod, "d2rcore.game_rules.carried_gold_limit = 7\n[d2rcore]\ngold = { enabled = false }\n");
	const ls::Result odd = ls::Restore(mod.wstring(), game.wstring());
	const std::string kept = Slurp(mod);
	CHECK("dotted keys and inline tables count as set", kept.find("carried_gold_limit = 50505") == std::string::npos && kept.find("enabled = true") == std::string::npos);
	CHECK("a table made by dotted keys is left to the player", kept.find("[d2rcore.game_rules]") == std::string::npos &&
	                                                              odd.byHand.find("baal_wave_delay_frames = 125") != std::string::npos);
	CHECK("a spaced header is left to the player", WithKey("[ d2rcore.gold ]\n", "d2rcore.gold", "enabled", "true").empty());
	CHECK("a multi-line string is left to the player", WithKey("[a]\nx = \"\"\"\n[d2rcore.gold]\n\"\"\"\n", "d2rcore.gold", "enabled", "true").empty());
	const std::string inArray = "[d2rcore.game_rules]\nmine = [\n# baal_wave_delay_frames = 250\n1,\n]\n";
	CHECK("a comment inside a value is no place for the line",
	      WithKey(inArray, "d2rcore.game_rules", "baal_wave_delay_frames", "125") ==
	          "[d2rcore.game_rules]\nbaal_wave_delay_frames = 125\nmine = [\n# baal_wave_delay_frames = 250\n1,\n]\n");
	CHECK("an escaped key is left to the player",
	      WithKey("[d2rcore.game_rules]\n\"baal_wave_delay_frame\\u0073\" = 250\n", "d2rcore.game_rules", "baal_wave_delay_frames", "125").empty());
	CHECK("an escaped header is left to the player",
	      WithKey("[\"d2rcor\\u0065\".gold]\nenabled = false\n", "d2rcore.gold", "enabled", "true").empty());
	fs::remove(mod);
	CHECK("no file, none is made", ls::Restore(mod.wstring(), game.wstring()).state == ls::State::Unchanged && !fs::exists(mod));
	fs::remove_all(dir);
}

int main() {
	CheckLoaderSettings();
	// #1854: the extra tabs the self-heal writes reach every reserved page in every game mode (3 stock pages Classic/LoD, 5 RotW)
	CHECK("Classic/LoD reach Bossing", pd2::affinity::MinStockSharedPages + pd2::affinity::RequiredExtraTabs > pd2::affinity::BossingPage);
	CHECK("RotW reaches Bossing", pd2::affinity::VanillaSharedPages + pd2::affinity::RequiredExtraTabs > pd2::affinity::BossingPage);
	CHECK("a commented key stays and a live one follows", WithExtraTabs("[a]\nx = 1\n[d2rcore.stash]\n# add_shared_tabs = 0\nset_materials_limit = 9\n[b]\n",
	                                                15) == "[a]\nx = 1\n[d2rcore.stash]\n# add_shared_tabs = 0\nadd_shared_tabs = 15\nset_materials_limit = 9\n[b]\n");
	CHECK("live key gets the value", WithExtraTabs("[d2rcore.stash]\nadd_shared_tabs = 0\n", 15) == "[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("missing key is added under the header", WithExtraTabs("[d2rcore.stash]\nset_materials_limit = 9\n", 15) ==
	                                                   "[d2rcore.stash]\nadd_shared_tabs = 15\nset_materials_limit = 9\n");
	CHECK("missing section is appended", WithExtraTabs("[a]\nx = 1\n", 15) == "[a]\nx = 1\n\n[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("empty file", WithExtraTabs("", 15) == "[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("a key in another section is left alone", WithExtraTabs("[a]\n# add_shared_tabs = 0\n[d2rcore.stash]\n", 15) ==
	                                                    "[a]\n# add_shared_tabs = 0\n[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("CRLF is kept", WithExtraTabs("[d2rcore.stash]\r\n# add_shared_tabs = 0\r\nx = 1\r\n", 15) == "[d2rcore.stash]\r\n# add_shared_tabs = 0\r\nadd_shared_tabs = 15\r\nx = 1\r\n");
	CHECK("CRLF section appended", WithExtraTabs("[a]\r\nx = 1\r\n", 15) == "[a]\r\nx = 1\r\n\r\n[d2rcore.stash]\r\nadd_shared_tabs = 15\r\n");
	CHECK("one header only", [] {
		const std::string out = WithExtraTabs("[d2rcore.stash]\n", 15);
		return out.find("[d2rcore.stash]") == out.rfind("[d2rcore.stash]");
	}());
	CHECK("a string value is replaced, no duplicate key", WithExtraTabs("[d2rcore.stash]\nadd_shared_tabs = \"3\"\n", 15) == "[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("a hex or signed value is replaced", WithExtraTabs("[d2rcore.stash]\nadd_shared_tabs=0x0F\n", 15) == "[d2rcore.stash]\nadd_shared_tabs = 15\n" &&
	                                           WithExtraTabs("[d2rcore.stash]\nadd_shared_tabs = +15\n", 15) == "[d2rcore.stash]\nadd_shared_tabs = 15\n");
	CHECK("a BOM stays and the section is found", WithExtraTabs("\xEF\xBB\xBF[d2rcore.stash]\n# add_shared_tabs = 0\n", 15) ==
	                                                  "\xEF\xBB\xBF[d2rcore.stash]\n# add_shared_tabs = 0\nadd_shared_tabs = 15\n");
	CHECK("a spaced header is left to the player", WithExtraTabs("[ d2rcore.stash ]\nx = 1\n", 15).empty());
	CHECK("an inline table is left to the player", WithExtraTabs("[d2rcore]\nstash = { add_shared_tabs = 0 }\n", 15).empty());
	CHECK("a comment mentioning stash is no block", !WithExtraTabs("# the stash\n[a]\n", 15).empty());
	CHECK("a commented set_materials_limit gets a live line (#2182)", WithStashKey("[d2rcore.stash]\nadd_shared_tabs = 17\n# set_materials_limit = 99\n", "set_materials_limit", 255) ==
	                                                               "[d2rcore.stash]\nadd_shared_tabs = 17\n# set_materials_limit = 99\nset_materials_limit = 255\n");
	CHECK("a live set_materials_limit of 99 gets 255", WithStashKey("[d2rcore.stash]\nset_materials_limit = 99\n", "set_materials_limit", 255) == "[d2rcore.stash]\nset_materials_limit = 255\n");
	CHECK("add_shared_tabs is not mistaken for set_materials_limit", WithStashKey("[d2rcore.stash]\nadd_shared_tabs = 17\n", "set_materials_limit", 255) ==
	                                                                     "[d2rcore.stash]\nset_materials_limit = 255\nadd_shared_tabs = 17\n");
	// #2618: TOML's quoted keys ("key" and 'key') are the same key: read, and replaced in place, never a second bare copy
	for (const char* key : {"add_shared_tabs", "set_materials_limit"}) {
		for (const char* form : {"\"%s\"", "'%s'"}) {
			char quoted[64];
			std::snprintf(quoted, sizeof quoted, form, key);
			const std::string set = std::string("[a]\nx = 1\n[d2rcore.stash]\n") + quoted + " = 255 # kept\n[b]\ny = 2\n";
			const std::string low = std::string("[a]\nx = 1\n[d2rcore.stash]\n") + quoted + " = 3\n[b]\ny = 2\n";
			const std::string fixed = WithStashKey(low, key, 255);
			const std::string name = std::string(quoted) + ": ";
			CHECK((name + "read at the desired value").c_str(), ReadBack(set, key) == 255);
			CHECK((name + "read below it").c_str(), ReadBack(low, key) == 3);
			CHECK((name + "rewrite replaces the quoted line, one live key").c_str(),
			      fixed == "[a]\nx = 1\n[d2rcore.stash]\n" + std::string(key) + " = 255\n[b]\ny = 2\n" && LiveKeys(fixed, key) == 1);
			CHECK((name + "a commented quoted key stays, a live one follows").c_str(),
			      WithStashKey(std::string("[d2rcore.stash]\n# ") + quoted + " = 0\n", key, 255) == std::string("[d2rcore.stash]\n# ") + quoted + " = 0\n" + key + " = 255\n");
		}
	}
	CHECK("a longer key with the same prefix is not the key", LiveKeys(WithExtraTabs("[d2rcore.stash]\nadd_shared_tabs2 = 1\n", 15), "add_shared_tabs") == 1);
	CHECK("mismatched quotes are not the key", ReadBack("[d2rcore.stash]\n\"add_shared_tabs' = 4\n", "add_shared_tabs") == -1);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
