// Characters of one mode share their Holy Grail discoveries. Softcore and Hardcore stay apart.
#include "maps/discovery_history.h"

#include <cstdio>

namespace {

namespace fs = std::filesystem;

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

size_t Count(const fs::path& directory) {
	const auto rows = grail::readHistory(directory);
	return rows ? (*rows)[0].count() + (*rows)[1].count() + (*rows)[2].count() : size_t(-1);
}

}  // namespace

int main() {
	const fs::path profile = fs::temp_directory_path() / ("grail_history_check-" + std::to_string(GetCurrentProcessId()));
	std::error_code error;
	fs::remove_all(profile, error);

	const grail::CharacterScope first{"first", "10", false}, second{"second", "managed-id", false}, hardcore{"third", "12", true};
	const auto softcoreShared = grail::sharedHistoryDirectory(profile, false);
	const auto hardcoreShared = grail::sharedHistoryDirectory(profile, true);
	Check(softcoreShared != hardcoreShared, "Softcore and Hardcore have separate records");
	Check(grail::characterDirectory(profile, first) != grail::characterDirectory(profile, second),
		"each character keeps its own multiplayer identity");

	Check(grail::mergeCharacterHistories(profile, false) && Count(softcoreShared) == 0, "a new profile starts empty");

	// Finds saved while each character had its own record.
	grail::writeMarker(grail::characterDirectory(profile, first), 0, 0);
	grail::writeMarker(grail::characterDirectory(profile, first), 2, 27);
	grail::writeMarker(grail::characterDirectory(profile, second), 0, 0);
	grail::writeMarker(grail::characterDirectory(profile, second), 1, 0);
	grail::writeMarker(grail::characterDirectory(profile, hardcore), 1, 1);
	Check(grail::mergeCharacterHistories(profile, false), "the old Softcore finds merge");
	Check(Count(softcoreShared) == 3, "both characters' finds are shared, a common one once");
	Check(Count(hardcoreShared) == 0, "no Softcore find reaches Hardcore");
	Check(grail::mergeCharacterHistories(profile, true) && Count(hardcoreShared) == 1, "Hardcore merges its own find only");
	Check(Count(grail::characterDirectory(profile, first)) == 2, "the old record stays as a backup");

	Check(grail::writeMarker(softcoreShared, 1, 2) == grail::WriteResult::Saved, "a new find saves");
	Check(grail::mergeCharacterHistories(profile, false) && Count(softcoreShared) == 4, "merging again changes nothing");
	fs::remove_all(grail::characterDirectory(profile, first), error);
	Check(grail::mergeCharacterHistories(profile, false) && Count(softcoreShared) == 4, "a deleted character's finds stay");

	fs::remove_all(profile, error);
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
