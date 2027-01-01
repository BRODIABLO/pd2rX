// The Holy Grail's chat line starts with the game's own yellow marker: blue lines in chat are item drops.
#include "maps/discovery_feedback_text.h"

#include <cstdio>
#include <span>
#include <string_view>

namespace {

#include "maps/discovery_feedback_keys.h"

int g_failures = 0;

void Check(const std::string& got, const char* want, const char* what) {
	const bool ok = got == want;
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) std::printf("      got \"%s\", want \"%s\"\n", got.c_str(), want);
	g_failures += ok ? 0 : 1;
}

// D2R matches a string key exactly, so a key with a stray space finds no name.
void CheckKeys(std::span<const char* const> keys, const char* what) {
	for (const std::string_view key : keys) {
		if (key.empty() || (key.front() != ' ' && key.back() != ' ')) continue;
		std::printf("FAIL: %s key \"%s\" has a stray space\n", what, key.data());
		++g_failures;
	}
}

}  // namespace

int main() {
	using discovery_feedback::message;
	Check(discovery_feedback::dropMessage(), "\xEE\x81\xBE" "9Holy Grail Item Discovered", "the drop line names no item");
	Check(message("Discovered", "Pelta Lunata"), "\xEE\x81\xBE" "9Holy Grail New Item Discovered: Pelta Lunata", "the English line is yellow");
	Check(message("", "Pelta Lunata"), "\xEE\x81\xBE" "9Holy Grail New Item Discovered: Pelta Lunata", "so is the line without a label");
	Check(message("Entdeckt", "Pelta Lunata"), "\xEE\x81\xBE" "9Entdeckt: Pelta Lunata", "so is a translated line");
	CheckKeys(uniqueKeys, "unique");
	CheckKeys(setKeys, "set");
	CheckKeys(recipeKeys, "runeword");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
