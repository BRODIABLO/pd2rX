// The mod's save folder (shared_waypoints.cpp): the modinfo.json savepath under Saved Games, where D2R keeps this mod's
// characters. Shared Waypoints keeps its ledger there; revives that come back (BRODIABLO/Diablo#1115) keep each
// character's record there.
#pragma once

#include <filesystem>

namespace D2RL {
struct PluginContext;
}

namespace pd2::waypoints {

// Empty on any doubt (a -save argument, no savepath, no Saved Games folder); `why` then names the reason.
auto ModSaveFolder(const D2RL::PluginContext* context, const char** why) -> std::filesystem::path;

}  // namespace pd2::waypoints
