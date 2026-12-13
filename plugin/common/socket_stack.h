// A stack split in two around a native move that would take it whole (#2119, #2616, #3239), with no engine types so
// tests/socket_stack_check.cpp builds it on the host.
//
// A stash tab takes only what fits, and a stash deposit that stops short loses its detached source, so the stash hook
// refuses before anything is consumed and a later game update splits the stack (SplitOff): the rest is made in the
// inventory first, then the source is cut to what the next click may move.
//
// A socket click on a held stack is refused the same way, but before D2R's insert: D2R's socket click handler asserts on
// a 0 from the insert (BC_ASSERT(added), PlrMsg.cpp:5589), and D2RLoader 1.4.x ends the game on that assert. The
// handler first classifies the request and only goes on for SocketAccepted; any other result logs and returns before the
// cursor source is detached. So a held stack is classified as refused (RefusesHeldStack), a later game update splits it
// to one on the cursor (SplitOff, keep 1), and the next click inserts that one through D2R's own path.
#pragma once

#include <cstdint>

namespace pd2::socketstack {

// The socket request classifier's results: SocketAccepted lets the handler detach the cursor source and insert it;
// SocketRefused is the classifier's own refusal (it returns 0 to 4).
constexpr int32_t SocketAccepted = 3;
constexpr int32_t SocketRefused = 0;

// Whether an accepted socket click is refused so a later game update can split the held stack first. Only a stack held
// on the cursor: a single takes D2R's path unchanged, as does a click the classifier already refused.
constexpr auto RefusesHeldStack(int32_t classified, bool onCursor, int32_t quantity) noexcept -> bool {
	return classified == SocketAccepted && onCursor && quantity > 1;
}

enum class Outcome : uint8_t {
	Split,   // `keep` left on the source, the rest a new stack in the inventory
	NoRest,  // the rest could not be made (a full inventory, nothing to split): nothing changed
	NoCut,   // the source could not be cut to `keep`: the rest was taken back
};

// Each failure undoes the step before it, so the source and the rest always add up to `quantity`. An undo that fails keeps
// both (never fewer units).
template <typename MakeRest, typename Cut, typename DropRest>
auto SplitOff(int32_t quantity, int32_t keep, MakeRest makeRest, Cut cut, DropRest dropRest) noexcept -> Outcome {
	if (keep < 1 || quantity <= keep || !makeRest(quantity - keep)) {
		return Outcome::NoRest;
	}
	if (!cut(keep)) {
		dropRest();
		return Outcome::NoCut;
	}
	return Outcome::Split;
}

}  // namespace pd2::socketstack
