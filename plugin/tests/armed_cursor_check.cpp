// The identify cursor of an armed right-click material (common/armed_cursor.h, BRODIABLO/Diablo#1899)
#include "armed_cursor.h"

#include <cstdio>

namespace cursor = pd2rx::armed_cursor;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	g_failed += ok ? 0 : 1;
}

struct Table {
	cursor::Mode modes[10] {};
	Table() {
		for (uint64_t i = 0; i < 10; ++i) {
			modes[i] = {static_cast<int32_t>(i), 7, 0.5f, 1, i == 5 || i == 6 ? 0 : 100 + i};
		}
	}
	auto Hand(uint64_t a, uint64_t b, uint64_t c, uint64_t d) const -> bool {
		return modes[0].picture == a && modes[1].picture == b && modes[2].picture == c && modes[3].picture == d;
	}
	auto RestUntouched() const -> bool {
		const Table fresh;
		for (int i = 0; i < 10; ++i) {
			const auto &m = modes[i], &f = fresh.modes[i];
			if (m.art != f.art || m.next != f.next || m.frames != f.frames || m.flags != f.flags || (i > 3 && m.picture != f.picture)) {
				return false;
			}
		}
		return true;
	}
};

}  // namespace

int main() {
	constexpr uint64_t Identify = 900;
	{
		Table t;
		cursor::Swap swap;
		Check(!swap.Set(t.modes, Identify, false) && t.Hand(100, 101, 102, 103), "nothing armed: the hand stays");
		Check(swap.Set(t.modes, Identify, true) && t.Hand(900, 900, 900, 900) && t.RestUntouched(), "armed: only the hand's pictures change");
		Check(swap.Set(t.modes, Identify, true) && t.Hand(900, 900, 900, 900), "a second frame keeps it");
		Check(!swap.Set(t.modes, Identify, false) && t.Hand(100, 101, 102, 103) && t.RestUntouched(), "put away: the hand is back");
		Check(swap.Set(t.modes, Identify, true) && !swap.Set(t.modes, Identify, false) && t.Hand(100, 101, 102, 103), "armed again and put away");
	}
	{
		Table t;
		cursor::Swap swap;
		Check(!swap.Set(t.modes, 0, true) && t.Hand(100, 101, 102, 103), "no identify picture: the hand stays");
		swap.Set(t.modes, Identify, true);
		Check(!swap.Set(t.modes, 0, true) && t.Hand(100, 101, 102, 103), "the identify picture is gone while armed: the hand is back");
	}
	{
		Table t;
		cursor::Swap swap;
		swap.Set(t.modes, Identify, true);
		t.modes[1].picture = 201;  // the game made its pictures again
		Check(swap.Set(t.modes, Identify, true) && t.Hand(900, 900, 900, 900), "a new hand picture while armed is covered too");
		swap.Set(t.modes, Identify, false);
		Check(t.Hand(100, 201, 102, 103), "and the new one comes back");
		swap.Set(t.modes, Identify, true);
		t.modes[0].picture = 300;
		swap.Set(t.modes, Identify, false);
		Check(t.Hand(300, 201, 102, 103), "a picture the game replaced is not overwritten");
		swap.Set(t.modes, Identify, true);
		Check(swap.Set(t.modes, 901, true) && t.Hand(901, 901, 901, 901), "a new identify picture replaces the old one");
		swap.Set(t.modes, 901, false);
		Check(t.Hand(300, 201, 102, 103), "and the hand is back after it");
	}
	std::printf(g_failed == 0 ? "ok\n" : "%d failed\n", g_failed);
	return g_failed == 0 ? 0 : 1;
}
