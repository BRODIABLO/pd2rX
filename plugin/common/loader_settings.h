// core-ui: the loader settings pd2rX depends on, put into the mod's d2rloader.toml at game start when a kept file lacks them
// (BRODIABLO/Diablo#1470, after add_shared_tabs #1808 and set_materials_limit #2182). No engine types, so it builds on the host.
#pragma once

#include "stash_home.h"
#include "stash_stack.h"
#include "stash_toml.h"
#include "toml_edit.h"

#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace pd2::loader_settings {

struct Setting {
	const char* section;
	const char* key;
	const char* value;  // a TOML literal
	int32_t minimum;  // 0: added when the mod's file does not set it, else the player's value stays; above 0 (the two stash
	                  // keys): the value in effect, the mod's else the game-wide one, is raised to it
};

// companions/manifest.json loader_settings and the save format (release.toml required_settings), without
// floor_item_display_limit, which is how many labels the player likes to see. pd2rx/tests/test_loader_settings.py holds them equal.
inline constexpr Setting Settings[] = {
    {"d2rcore.save_format", "mode", "\"extended\"", 0},
    {"d2rcore.stash", "add_shared_tabs", "19", static_cast<int32_t>(affinity::RequiredExtraTabs)},
    {"d2rcore.stash", "set_materials_limit", "255", static_cast<int32_t>(stashstack::TabMax)},
    {"d2rcore.stash", "use_shared_gold_for_payments", "false", 0},
    {"d2rcore.game_rules", "shared_stash_gold_per_tab", "25000000", 0},
    {"d2rcore.game_rules", "carried_gold_limit", "50505", 0},
    {"d2rcore.game_rules", "baal_wave_delay_frames", "125", 0},
    {"d2rcore.items", "item_stat_ranges", "true", 0},
    {"d2rcore.player", "drop_mercenary_equipment_on_hire", "true", 0},
    {"d2rcore.gold", "enabled", "true", 0},
    {"d2rloader.advanced", "entity_pool_mb", "2040", 0},
};

enum class State { Unchanged, Written, Failed };

struct Result {
	State state = State::Unchanged;
	std::string changed;  // "key = value, ..." written to the mod's file
	std::string byHand;   // "[section] key = value, ..." the player has to set
};

inline auto ReadText(const std::wstring& path, std::string& text) noexcept -> bool {
	FILE* file = nullptr;
	if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || file == nullptr) {
		return false;
	}
	char buf[4096];
	for (size_t n; (n = std::fread(buf, 1, sizeof buf, file)) > 0;) {
		text.append(buf, n);
	}
	std::fclose(file);
	return true;
}

// `text` is in a backup of `path`: the first free of .bak, .bak2 ... .bak9, or one that already holds it. Older backups stay.
inline auto BackUp(const std::wstring& path, const std::string& text) noexcept -> bool {
	for (int i = 1; i <= 9; ++i) {
		const std::wstring backup = path + L".bak" + (i > 1 ? std::to_wstring(i) : L"");
		if (CopyFileW(path.c_str(), backup.c_str(), TRUE)) {
			return true;
		}
		std::string kept;
		if (GetLastError() != ERROR_FILE_EXISTS) {
			return false;
		}
		if (ReadText(backup, kept) && kept == text) {
			return true;
		}
	}
	return false;
}

// A backup, then a temp file moved over `path`; false leaves `path` as it was
inline auto Write(const std::wstring& path, const std::string& old, const std::string& text) noexcept -> bool {
	if (!BackUp(path, old)) {
		return false;
	}
	const std::wstring temp = path + L".tmp";
	FILE* out = nullptr;
	if (_wfopen_s(&out, temp.c_str(), L"wb") != 0 || out == nullptr) {
		return false;
	}
	const bool wrote = std::fwrite(text.data(), 1, text.size(), out) == text.size();
	if (std::fclose(out) != 0 || !wrote || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
		DeleteFileW(temp.c_str());
		return false;
	}
	return true;
}

// One write of the mod's file with everything it lacks. A file that cannot be read is left alone, and none is created.
inline auto Restore(const std::wstring& modToml, const std::wstring& gameToml) noexcept -> Result {
	Result result;
	std::string old;
	if (!ReadText(modToml, old)) {
		return result;
	}
	std::string text = old, ifWritten;  // the changes again, as lines to set by hand when the write fails
	const auto add = [](std::string& list, const std::string& item) { list += (list.empty() ? "" : ", ") + item; };
	for (const Setting& s : Settings) {
		if (s.minimum > 0) {
			const int32_t mod = stash_toml::ReadKey(modToml, s.key);
			if ((mod >= 0 ? mod : stash_toml::ReadKey(gameToml, s.key)) >= s.minimum) {
				continue;
			}
		} else if (toml_edit::IsSet(old, s.section, s.key)) {
			continue;
		}
		if (const std::string next = toml_edit::WithKey(text, s.section, s.key, s.value); !next.empty()) {
			text = next;
			add(result.changed, std::string(s.key) + " = " + s.value);
			add(ifWritten, "[" + std::string(s.section) + "] " + s.key + " = " + s.value);
		} else {
			add(result.byHand, "[" + std::string(s.section) + "] " + s.key + " = " + s.value);
		}
	}
	if (text != old && !Write(modToml, old, text)) {
		add(result.byHand, ifWritten);
		result.changed.clear();
		result.state = State::Failed;
		return result;
	}
	result.state = text != old ? State::Written : result.byHand.empty() ? State::Unchanged : State::Failed;
	return result;
}

}  // namespace pd2::loader_settings
