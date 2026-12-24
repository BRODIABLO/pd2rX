#pragma once
#include "stack_split_guest.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/threads.h>

namespace pd2::directsplit {
using Transfer = Result (*)(D2RL::PlayerHandle, const Intent&) noexcept;
using SplitBack = BackResult (*)(D2RL::PlayerHandle, const Back&) noexcept;
void InstallChannel(const D2RL::PluginContext*, const D2RL::ThreadService*, Transfer, SplitBack) noexcept;
bool SendSplit(Intent intent) noexcept;
bool SendBack(Back back) noexcept;
}
