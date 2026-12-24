#pragma once
#include "stack_split_guest.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/threads.h>

namespace pd2::directsplit {
using Transfer = Result (*)(D2RL::PlayerHandle, const Intent&) noexcept;
// homeFailed: the split ran but the shared stash stack could not go back, so it is left in the inventory
using SplitBack = BackResult (*)(D2RL::PlayerHandle, const Back&, bool& homeFailed) noexcept;
void InstallChannel(const D2RL::PluginContext*, const D2RL::ThreadService*, Transfer, SplitBack) noexcept;
bool SendSplit(Intent intent) noexcept;
bool SendBack(Back back) noexcept;
// `split-trace on`: log each split request (off at start)
void SetTrace(bool on) noexcept;
bool Tracing() noexcept;
}
