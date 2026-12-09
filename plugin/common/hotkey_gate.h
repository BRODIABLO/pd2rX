// The inventory hotkeys' stash rule (#2619), with no engine types so it builds on the host: which action a click runs, and when
// a stash move may run at all. Either mouse button can carry the stash bind; the stash panel must be open for it either way.
#pragma once

namespace pd2::hotkey_gate {

enum class Act { Drop, Stash, Cube, Identify, Count };

// A stash move needs the stash panel open (no remote stash); a Cube move needs the Cube panel shut (pd2rX, BRODIABLO/Diablo#857:
// with it open, D2R's own Ctrl + click moves into the Cube); drop and identify run with any panel up
constexpr auto Runs(Act act, bool stashOpen, bool cubeOpen) noexcept -> bool {
	return act == Act::Stash ? stashOpen : act == Act::Cube ? !cubeOpen : true;
}

// The left-click item event's action: the bind that matched (`matched`, -1 for none), else the stash bind for D2R's Ctrl + click
// quick-move of an inventory item with the stash up and no Cube (#2115, `quick`), whether or not the stash bind is on (pd2rX,
// BRODIABLO/Diablo#857 turns it off to free Shift + right); -1 when D2R keeps the click
struct Left {
	int act;
	bool quick;
};
constexpr auto LeftAct(int matched, bool ctrlOnly, bool fromInventory, bool stashOpen, bool cubeOpen) noexcept -> Left {
	const bool quick = matched < 0 && ctrlOnly && fromInventory && stashOpen && !cubeOpen;
	const int act = quick ? static_cast<int>(Act::Stash) : matched;
	if (act < 0 || static_cast<Act>(act) == Act::Drop || !Runs(static_cast<Act>(act), stashOpen, cubeOpen)) {
		return {-1, false};
	}
	return {act, quick};
}

}  // namespace pd2::hotkey_gate
