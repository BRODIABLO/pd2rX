// pd2rX announces finds itself (the Holy Grail's chat line), so the game's "Chronicle Item Discovered" line is hidden.
// One server command records the find and pushes that line, in the same call. The command always runs, so the
// Chronicle and its cosmetic rewards keep their progress; only a chat push made inside it is dropped.
#pragma once

namespace pd2::chat {

// One per thread.
class ChronicleLine {
public:
	template <class Next> void Dispatch(Next next) noexcept {
		const bool previous = inside_;
		inside_ = true;
		next();
		inside_ = previous;
	}
	auto Hidden() const noexcept -> bool { return inside_; }

private:
	bool inside_ {};
};

}  // namespace pd2::chat
