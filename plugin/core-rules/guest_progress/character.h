// The one place that says which character a TCP/IP guest's progress belongs to (BRODIABLO/Diablo#1674). Today the guest's
// own machine names it, from its own save file. An ID the loader checks (D2RLoader/PluginSDK#101) would replace this file.
#pragma once

#include "../player_persistence.h"

namespace pd2::guest_progress {

struct Character {
	persistence::HomeIdentity identity;  // the row of this machine's own profile
	int64_t created;
	persistence::ProgressMode mode;
};

// Guest, any thread; reads the save file and the profile. Null, or why the character's progress cannot be kept.
auto NameCharacter(const char* name, Character& out) noexcept -> const char*;

}  // namespace pd2::guest_progress
