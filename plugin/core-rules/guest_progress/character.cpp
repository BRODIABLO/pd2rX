#include "character.h"

namespace pd2::guest_progress {

auto NameCharacter(const char* name, Character& out) noexcept -> const char* {
	out = {};
	std::array<uint8_t, 32> digest {};
	// An enrolled character is known by its save's digest, as in single player; any other by its save file.
	const bool hashed = persistence::ReadSaveDigest(name, digest);
	if (!persistence::ResolveHomeIdentity(name, hashed ? &digest : nullptr, out.identity, &out.created, &out.mode)) {
		return "its save is not the one this profile knows";
	}
	out.mode = persistence::ReadSaveMode(name);
	return nullptr;
}

}  // namespace pd2::guest_progress
