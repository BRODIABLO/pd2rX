// Host check of common/hidden_facts.h (BRODIABLO/Diablo#1495): what a player's tooltip knows of an unidentified item, when it
// asks the host, and which answers it takes.
#include "hidden_facts.h"

#include <cstdio>

using namespace pd2rx::hidden;
namespace sockets = pd2rx::sockets;
namespace orb = pd2rx::orb;

static int g_fail = 0;
static void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

int main() {
	const Item helm {20, 1, 0, 0}, sword {21, 2, 3, 0};
	Answers answers;
	auto view = answers.Look(helm, 1000);
	const uint32_t first = view.ask;
	Check(first != 0 && view.state == State::Waiting, "the first look asks, and claims nothing yet");
	view = answers.Look(helm, 1016);
	Check(view.ask == 0 && view.state == State::Waiting, "the next frames do not ask again");
	Check(answers.Look(sword, 1016).ask != 0, "another item has its own question");
	Check(answers.Learn(first, Sockets), "the host's answer is taken");
	Check(!answers.Learn(first, 0), "the same answer again changes nothing");
	view = answers.Look(helm, 900'000);
	Check(view.state == State::Known && view.facts == Sockets && view.ask == 0, "the answer stays while the item is the same");
	Check(!answers.Learn(0, Sockets) && !answers.Learn(99, Sockets), "an answer to no question is dropped");

	Item moved = helm;
	moved.x = 4;
	view = answers.Look(moved, 2000);
	Check(view.state == State::Waiting && view.ask != 0, "a moved item is asked again");
	const uint32_t before = view.ask;
	answers.Forget(moved.id);
	Check(!answers.Learn(before, 0), "an answer from before a click is dropped");
	view = answers.Look(moved, 2016);
	Check(view.ask > before && answers.Learn(view.ask, Sockets) && answers.Look(moved, 2032).facts == Sockets, "after a click the new state is asked");
	answers.Clear();
	Check(!answers.Learn(view.ask, 0) && answers.Look(moved, 2048).ask > view.ask, "a new arming or another game starts over, with new serials");

	Answers silent;  // a host with an older version
	int asked = 0;
	State state {};
	bool early = false;
	for (uint64_t now = 5000; now < 65'000; now += 16) {
		const auto look = silent.Look(helm, now);
		asked += look.ask != 0 ? 1 : 0;
		state = look.state;
		early |= state == State::Unanswered && now < 5000 + RetryMs * Tries;
	}
	Check(asked == Tries && state == State::Unanswered && !early, "a silent host is asked three times, then the safe line stays");
	Check(UnansweredText().find("Click to") == std::string::npos, "the safe line does not offer the click");

	Check(Needed(sockets::Puzzlebox) == (Sockets | Mirrored) && Needed(sockets::Malus) == Needed(sockets::Puzzlebox), "a Larzuk material learns no more than its refusals need");
	Check((Needed(orb::Fortification) & Sockets) == 0 && (Needed(orb::Fortification) & (Fortified | Event | Corrupted | Mirrored)) != 0, "nor does a map material");
	Check(Needed(sockets::Code("wss ")) == (Sockets | Mirrored | Corrupted), "nor a shard, whose rows depend on sockets");
	Check(Needed(pd2rx::craft::Code("crfh")) == (Mirrored | Filled | LevelMask), "nor an infusion, whose lines depend on what is in the sockets and on the level");
	Check(Needed(pd2rx::reroll::DemonicCube) == (Sockets | Mirrored | Corrupted | Filled), "nor a Demonic Cube, whose lines and refusals depend on those four");
	Check(LevelIn(WithLevel(Mirrored | Filled, 80)) == 80 && LevelIn(WithLevel(0, 300)) == 255 && (WithLevel(Mirrored | Filled, 80) & ~LevelMask) == (Mirrored | Filled) && LevelIn(Filled) == 0,
	      "the level travels beside the facts");

	// The answer in the plan: what the host would refuse is what the tooltip says
	const auto line = [](uint32_t facts) {
		const sockets::Facts f {.material = sockets::Puzzlebox, .quality = 4, .mirrored = (facts & Mirrored) != 0, .hasSockets = (facts & Sockets) != 0,
		                        .limit = 3, .width = 2, .height = 2};
		return sockets::TargetText(sockets::MakePlan({1, 2}, f), f.material);
	};
	Check(line(Sockets).find("Already has sockets") != std::string::npos, "sockets: 'Already has sockets'");
	Check(line(Mirrored).find("Mirrored items cannot be changed") != std::string::npos, "mirrored: 'Mirrored items cannot be changed'");
	Check(line(0).find("Click to add sockets") != std::string::npos, "neither: the click is offered");
	return g_fail == 0 ? 0 : 1;
}
