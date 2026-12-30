// Host self-check of common/stash_stack.h (#1537, #2616, #2656).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target stash_stack_check
#include "socket_stack.h"
#include "stash_owners.h"
#include "stash_stack.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {
struct Owner {
	uint32_t id;
	uint8_t pad[4], removeOnly, active, advanced, pad2[5];
	const Owner* next;
};
static_assert(offsetof(Owner, removeOnly) == 8 && offsetof(Owner, advanced) == 0x0a && offsetof(Owner, next) == 0x10);

// pd2rX's stash as read in game: 1000 Shared pages, then the RotW advanced stash (BRODIABLO/Diablo#1671)
template <class Check>
void Owners(const Check& check) {
	using namespace pd2rx_shared;
	static std::array<Owner, maxNativePages + 1> list {};
	for (uint32_t i = 0; i < list.size(); ++i) list[i] = {.id = 1004 + i, .active = 1, .next = i + 1 < list.size() ? &list[i + 1] : nullptr};
	list.back().advanced = 1;
	const auto at = [](size_t i) { return reinterpret_cast<const uint8_t*>(&list[i]); };
	uint32_t page = 0;
	check("the advanced stash is found after 1000 Shared pages", advancedStash(at(0)) == at(1000) && ownerId(at(1000)) == 2004);
	check("the last Shared page is page 999", sharedPage(at(0), 2003, page) == at(999) && page == 999);
	check("the first Shared page is page 0", sharedPage(at(0), 1004, page) == at(0) && page == 0);
	check("the advanced stash is no Shared page", sharedPage(at(0), 2004, page) == nullptr);
	check("no list, no owner", advancedStash(nullptr) == nullptr && sharedPage(nullptr, 1004, page) == nullptr);
	list[3].advanced = list[3].removeOnly = 1;
	check("a remove-only advanced stash is passed over", advancedStash(at(0)) == at(1000));
	check("an advanced stash between Shared pages takes no page number", sharedPage(at(0), 1008, page) == at(4) && page == 3);
	list[3].advanced = list[3].removeOnly = 0;
	list.back() = {.id = 2004, .next = list.data()};
	check("a list that loops still ends", advancedStash(at(0)) == nullptr && sharedPage(at(0), 5, page) == nullptr);
}
}  // namespace

int main() {
	using namespace pd2::stashstack;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	Owners(check);
	check("a single with no quantity stat is one item", Units(0) == 1);
	check("a stack of 12 is 12 items", Units(12) == 12);
	const auto is = [](TopUp t, int32_t added, int32_t left) { return t.added == added && t.left == left; };
	check("50 onto 250 adds 5, leaves 45", is(TopUpOf(250, 50, 255), 5, 45));
	check("10 onto 255 is refused (0 added)", is(TopUpOf(255, 10, 255), 0, 10));
	check("5 onto 250 adds 5, leaves 0", is(TopUpOf(250, 5, 255), 5, 0));
	check("50 onto 50 fits whole under 255", is(TopUpOf(50, 50, 255), 50, 0));
	check("50 onto 50 under 99 adds 49, leaves 1", is(TopUpOf(50, 50, 99), 49, 1));
	check("a single onto 254 fits", is(TopUpOf(254, 1, 255), 1, 0));
	check("a single onto 255 is refused", is(TopUpOf(255, 1, 255), 0, 1));
	check("a limit past 255 is clamped", is(TopUpOf(250, 50, 999), 5, 45));
	check("50 onto 250 is refused (it does not fit whole)", !Takes(250, 50, 255));
	check("5 onto 250 is taken", Takes(250, 5, 255));
	check("10 onto 255 is refused", !Takes(255, 10, 255));
	check("an empty cell takes a stack within the limit", Takes(0, 99, 99) && !Takes(0, 100, 99));
	check("no limit key is 99", LimitOf(-1) == 99);
	check("a limit of 300 is 255", LimitOf(300) == 255);
	check("a limit of 120 stays", LimitOf(120) == 120);
	// One click, the deferred split (ran: it was not discarded), then a second click. D2R detaches the source before its
	// add and a short add loses it (game check), so the plugin only lets a whole fit reach the add.
	struct World {
		int32_t slot, source, rest, updates;
	};
	struct Faults {
		bool discarded = false, fullInventory = false, addFails = false, rejected = false;
		int32_t coreCap = 255;  // where D2RCore's add refuses
	};
	const auto click = [](World& w, int32_t limit, Faults f) {
		const TopUp t = TopUpOf(static_cast<uint8_t>(w.slot), w.source, limit);
		if (!Takes(static_cast<uint8_t>(w.slot), w.source, limit)) {  // refused before the source moves
			if (!f.discarded && t.added > 0) {
				namespace items = D2RL::Items;
				const items::ItemInfo source {.structSize = items::ItemInfoSize, .handle = 42, .quantity = w.source};
				pd2::socketstack::SplitOff(7, source, t.added, [&](const items::Transaction& tx) {
					if (f.fullInventory) return items::Result::Conflict;
					if (f.rejected) return items::Result::PolicyRejected;
					w.source -= static_cast<int32_t>(tx.inputs->quantity);
					w.rest += static_cast<int32_t>(tx.outputs->quantity);
					return items::Result::Success;
				});
			}
			return false;
		}
		if (f.addFails) {  // the first native add failing leaves the source where it was (nothing detached yet)
			return false;
		}
		int32_t added = 0;
		const bool done = FinishTopUp(
		    w.source, w.source,
		    [&]() {
			    if (w.slot + added + 1 >= f.coreCap) {
				    return false;
			    }
			    ++added;
			    return true;
		    },
		    [&]() { ++w.updates; }, [&](int32_t) {});
		w.slot += added + 1;
		w.updates += 1;
		w.source = 0;  // the caller destroys the source, and a short add's put-back loses it (game check, #2616)
		return done;
	};
	const auto run = [&](int32_t slot, int32_t source, int32_t limit, Faults f, bool again = true) {
		World w {slot, source, 0, 0};
		if (!click(w, limit, f) && again) {
			click(w, limit, {});  // the second click
		}
		return w;
	};
	const auto whole = run(250, 5, 255, {});
	check("a whole fit lands in one click with one update per unit", whole.slot == 255 && whole.source == 0 && whole.updates == 5);
	const auto split = run(250, 50, 255, {});
	check("a stack that does not fit is split: five into the tab, 45 back in the inventory",
	      split.slot == 255 && split.source == 0 && split.rest == 45);
	World retry {251, 10, 0, 0};
	for (int i = 0; i < 2; ++i) {
		check("keep four: rejected exchanges leave all ten recoverable",
		      !click(retry, 255, {.rejected = true}) && retry.slot == 251 && retry.source == 10 && retry.rest == 0);
	}
	check("keep four: retry splits once and deposits exactly four",
	      !click(retry, 255, {}) && retry.source == 4 && retry.rest == 6 && click(retry, 255, {}) &&
	          retry.slot == 255 && retry.source == 0 && retry.rest == 6);
	const auto review = run(4, 3, 5, {});
	check("limit 5: four in the tab plus three gives five and two back", review.slot == 5 && review.rest == 2 && review.source == 0);
	const auto discarded = run(250, 50, 255, {.discarded = true}, false);
	check("discarded split work (session change, disconnect) leaves the stack whole",
	      discarded.slot == 250 && discarded.source == 50 && discarded.rest == 0);
	const auto full = run(250, 50, 255, {.fullInventory = true}, false);
	check("no room for the rest leaves the stack whole", full.slot == 250 && full.source == 50 && full.rest == 0);
	const auto failed = run(250, 5, 255, {.addFails = true});
	check("a failed first add leaves the source whole, so the next click deposits all of it", failed.slot == 255 && failed.source == 0);
	const auto emptyOversized = run(0, 120, 99, {});
	check("an empty cell takes 99 of 120 after the split, 21 back", emptyOversized.slot == 99 && emptyOversized.rest == 21);
	const auto atLimit = run(255, 10, 255, {});
	check("a full slot refuses with no split", atLimit.slot == 255 && atLimit.source == 10 && atLimit.rest == 0);
	const auto kept = [](const World& w, int32_t slot, int32_t source) { return w.slot - slot + w.source + w.rest == source; };
	check("every unit is in the tab, on the source or in the rest",
	      kept(whole, 250, 5) && kept(split, 250, 50) && kept(review, 4, 3) && kept(discarded, 250, 50) && kept(full, 250, 50) &&
	          kept(failed, 250, 5) && kept(emptyOversized, 0, 120) && kept(atLimit, 255, 10));
	// FinishTopUp's short add: unit k of 10 fails; the source keeps the units not added and each added unit was published
	int32_t adds = 0, published = 0, keptBack = -1;
	const bool shortDone = FinishTopUp(
	    10, 10, [&]() { return ++adds < 4; }, [&]() { ++published; }, [&](int32_t left) { keptBack = left; });
	check("a short add at unit 5 of 10 keeps 6 on the source", !shortDone && keptBack == 6 && published == 4 && adds == 4);
	keptBack = -1;
	published = 0;
	const bool plannedShort = FinishTopUp(10, 7, [&]() { return true; }, [&]() { ++published; }, [&](int32_t left) { keptBack = left; });
	check("a plan of 7 of 10 publishes the last unit and keeps 3", !plannedShort && keptBack == 3 && published == 7);
	keptBack = -1;
	check("a full plan keeps nothing back", FinishTopUp(4, 4, [&]() { return true; }, [&]() {}, [&](int32_t left) { keptBack = left; }) &&
	                                            keptBack == -1);
	// BRODIABLO/Diablo#1405: D2RCore's own limit, from its count check's answers and not from its code. The check (loader 1.4.1
	// 0x483b10 and 1.4.2 0x51a910) is `cmp [data+0x9c],limit; cmovb 99,0`: below the limit is accepted.
	const auto coreAt = [](int32_t limit) { return [limit](int32_t count) { return count < limit; }; };
	check("the count check's answers give the limit", ProbeLimit(coreAt(255)) == 255 && ProbeLimit(coreAt(99)) == 99 &&
	                                                       ProbeLimit(coreAt(30)) == 30 && ProbeLimit(coreAt(1)) == 1);
	check("D2RCore's limit is at most the saved 255", ProbeLimit(coreAt(300)) == 255);
	check("a count check that refuses an empty slot gives no limit", ProbeLimit(coreAt(0)) == 0);
	check("answers with no single limit give none", ProbeLimit([](int32_t count) { return count != 40; }) == 0);
	check("no limit takes nothing, whatever the stack", !Takes(0, 2, 0) && TopUpOf(0, 50, 0).added == 0);
	// The add is tried on the slot before the source moves, and undone
	const auto addAt = [](uint32_t& slot, uint32_t limit) {
		return [&slot, limit]() {
			if (slot >= limit) {
				return false;
			}
			++slot;
			return true;
		};
	};
	uint32_t slotCount = 200;
	check("an add with the same limit takes the last unit, and the slot is as it was",
	      AddTakes(slotCount, 55, addAt(slotCount, 255)) && slotCount == 200);
	check("an add with a lower limit is found before anything moves", !AddTakes(slotCount, 55, addAt(slotCount, 254)) && slotCount == 200);
	check("a single is tried the same way", AddTakes(slotCount, 1, addAt(slotCount, 201)) && !AddTakes(slotCount, 1, addAt(slotCount, 200)) &&
	                                            slotCount == 200);
	check("an add that says yes but adds nothing is refused", !AddTakes(slotCount, 5, []() { return true; }) && slotCount == 200);
	// The toml says 255 but D2RCore resolved 30: 20 onto 20 is refused before the source moves, then split to 10 for the next
	// click. With the toml's 255 the fit check took it and D2RCore's add stopped at 30, losing the other 10.
	const auto capped = run(20, 20, ProbeLimit(coreAt(30)), {.coreCap = 30});
	check("D2RCore at 30: 20 onto 20 fills to 30 and keeps 10", capped.slot == 30 && capped.rest == 10 && kept(capped, 20, 20));
	const auto tomlLimit = run(20, 20, 255, {.coreCap = 30}, false);
	check("the toml's 255 against D2RCore's 30 would lose 10 (the bug)", tomlLimit.slot == 30 && !kept(tomlLimit, 20, 20));
	// #2694: the count relay's answer to D2R's fixed `cmp al,0x63; jb accept`
	check("the count relay takes a whole fit past 99", CountAnswer(150, 50, 255) == 0);
	check("the count relay refuses a stack that does not fit whole", CountAnswer(250, 50, 255) == 255 && CountAnswer(99, 1, 99) == 255);
	// #2694: the relay patches, on the stock bytes of both sites (95032 and 93847 alike: 0x4f989d, 0x4f9cd8)
	const auto rel = [](const uint8_t* p) {
		return static_cast<int32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24);
	};
	const auto relays = [&](uint64_t site, const uint8_t* stock, size_t jccAt, size_t size, uint64_t target) {
		uint8_t out[16] = {};
		const uint64_t relay = site - 0x40000000;
		if (!RelayPatch(site, relay, stock, jccAt, size, out)) {
			return false;
		}
		bool nops = true;
		for (size_t i = 11; i < size; ++i) {
			nops = nops && out[i] == 0x90;
		}
		return out[0] == 0xe8 && site + 5 + rel(out + 1) == relay && out[5] == 0x0f && out[6] == stock[jccAt + 1] &&
		       site + 11 + rel(out + 7) == target && nops;
	};
	const uint8_t countStock[] = {0x3c, 0x63, 0x0f, 0x82, 0xbf, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x4c, 0x24, 0x68};
	const uint8_t addStock[] = {0x4c, 0x8b, 0xf8, 0x48, 0x85, 0xc0, 0x0f, 0x85, 0xb7, 0x01, 0x00, 0x00};
	check("the count site calls the relay, then jb to the same accept target",
	      relays(0x1404f989d, countStock, 2, sizeof countStock, 0x1404f9964));
	check("the add site calls the relay, then jne to the same success target", relays(0x1404f9cd8, addStock, 6, sizeof addStock, 0x1404f9e9b));
	uint8_t unused[16] = {};
	check("a relay out of rel32 reach is refused", !RelayPatch(0x1404f9cd8, 0x1404f9cd8 + 0x100000000ull, addStock, 6, sizeof addStock, unused));
	check("a site with no jcc where expected is refused", !RelayPatch(0x1404f9cd8, 0x1404f9000, addStock, 3, sizeof addStock, unused));
	// the stubs, checked against their capstone disassembly (stash_stack.h): count `sub rsp,0x48; mov [rsp+0x20],r15;
	// mov rcx,rax; mov rdx,rdi; mov r8,rbx; mov r9,rbp; mov rax,imm64; call rax; mov rcx,[rsp+0xb8]; add rsp,0x48;
	// cmp al,0x63; ret`, add `... mov [rsp+0x20],rbp; ... mov r8,r15; mov r9,rbx; ...; add rsp,0x48; mov r15,rax; test rax,rax; ret`
	constexpr uint8_t countStub[] = {0x48, 0x83, 0xec, 0x48, 0x4c, 0x89, 0x7c, 0x24, 0x20, 0x48, 0x89, 0xc1, 0x48, 0x89, 0xfa, 0x49,
	                                 0x89, 0xd8, 0x49, 0x89, 0xe9, 0x48, 0xb8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0xff,
	                                 0xd0, 0x48, 0x8b, 0x8c, 0x24, 0xb8, 0x00, 0x00, 0x00, 0x48, 0x83, 0xc4, 0x48, 0x3c, 0x63, 0xc3};
	constexpr uint8_t addStub[] = {0x48, 0x83, 0xec, 0x48, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x48, 0x89, 0xc1, 0x48, 0x89, 0xfa,
	                               0x4d, 0x89, 0xf8, 0x49, 0x89, 0xd9, 0x48, 0xb8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22,
	                               0x11, 0xff, 0xd0, 0x48, 0x83, 0xc4, 0x48, 0x49, 0x89, 0xc7, 0x48, 0x85, 0xc0, 0xc3};
	uint8_t stub[StubSize] = {};
	check("the count stub is its disassembled bytes", WriteStub(stub, CountStubHead, 0x1122334455667788ull, CountStubTail) == sizeof countStub &&
	                                                       std::memcmp(stub, countStub, sizeof countStub) == 0);
	check("the add stub is its disassembled bytes", WriteStub(stub, AddStubHead, 0x1122334455667788ull, AddStubTail) == sizeof addStub &&
	                                                     std::memcmp(stub, addStub, sizeof addStub) == 0);
	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
