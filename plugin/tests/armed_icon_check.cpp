// Host check of common/armed_icon.h (BRODIABLO/Diablo#1899): when the armed material's icon is drawn, where it stands at
// 720p, 1440p and 4K, at every screen edge, and that each material has its own committed sprite.
#include "armed_icon.h"
#include "craft_infusion.h"
#include "demonic_reroll.h"
#include "larzuk_sockets.h"
#include "map_orb.h"
#include "shadow_inspect_parts/item_art.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace pd2rx::armed_icon;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static auto Near(float a, float b) -> bool { return a - b < 0.01f && b - a < 0.01f; }

static auto Root(std::filesystem::path dir) -> std::filesystem::path {
	for (dir = dir.parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / "files/data/hd/items/items.json")) {
			return dir;
		}
	}
	return {};
}

int main(int, char** argv) {
	const Facts armed {.code = 1, .pointer = true, .x = 100, .y = 100, .width = 1280, .height = 720};
	const auto with = [&](auto change) { Facts f = armed; change(f); return Shown(f); };
	Check(Shown(armed), "armed: shown");
	Check(!with([](Facts& f) { f.code = 0; }), "used, refused, put away, Esc, inventory closed or game left (nothing armed): hidden");
	Check(!with([](Facts& f) { f.pointer = false; }), "no pointer: hidden");
	Check(!with([](Facts& f) { f.controller = true; }), "a pad has the input: hidden");
	Check(!with([](Facts& f) { f.x = -1; }) && !with([](Facts& f) { f.y = -1; }) && !with([](Facts& f) { f.x = 1280; }) &&
	          !with([](Facts& f) { f.y = 720; }), "pointer outside the window: hidden");
	Check(!Shown({.code = 1, .pointer = true}), "no window size: hidden");

	struct Screen { float w, h; };
	for (const Screen s : {Screen {1280, 720}, Screen {2560, 1440}, Screen {3840, 2160}, Screen {3440, 1440}, Screen {1024, 768}}) {
		const std::string at = std::to_string(static_cast<int>(s.w)) + "x" + std::to_string(static_cast<int>(s.h));
		const float unit = s.h / ArtHeight, cell = 98 * unit, grid = s.h * 0.4236f;
		bool inside = true, clear = true, size = true, tips = true, room = true;
		for (int ix = 0; ix <= 40; ++ix) {
			for (int iy = 0; iy <= 40; ++iy) {
				const Facts f {.code = 1, .pointer = true, .x = (s.w - 1) * ix / 40, .y = (s.h - 1) * iy / 40, .width = s.w, .height = s.h};
				Box b;
				inside = inside && Place(f, {}, &b) && b.left >= 0 && b.top >= 0 && b.right <= s.w + 0.01f && b.bottom <= s.h + 0.01f;
				clear = clear && (b.left > f.x || b.right < f.x);
				size = size && Near(b.bottom - b.top, Plate * unit) && Near(b.right - b.left, Plate * unit);
			}
		}
		// every inventory row, items one to four rows tall, tooltips up to 36 lines: beside the text, on screen
		for (int row = 0; row < 8; ++row) {
			for (int rows = 1; rows <= 4 && row + rows <= 8; ++rows) {
				for (int lines = 1; lines <= 36; ++lines) {
					const Tip tip {lines, grid + cell * row, grid + cell * (row + rows)};
					const Facts f {.code = 1, .pointer = true, .x = s.w * 0.7f, .y = tip.itemTop + cell * rows * 0.3f, .width = s.w, .height = s.h};
					const Box span = TipSpan(tip, s.h);
					Box b;
					const bool placed = Place(f, tip, &b);
					room = room && placed;
					tips = tips && (!placed || ((b.bottom <= span.top || b.top >= span.bottom) && b.top >= 0 && b.bottom <= s.h + 0.01f && b.left > f.x));
				}
			}
		}
		Check(inside, at + ": the whole plate stays on screen");
		Check(clear, at + ": it never covers the click point");
		Check(size, at + ": one size");
		Check(tips, at + ": it never covers the hovered item's tooltip");
		Check(room, at + ": there is room for it with tooltips up to 36 lines");
	}
	const auto place = [](const Facts& f, const Tip& tip = {}) { Box b; Place(f, tip, &b); return b; };
	const Box small = place({.x = 640, .y = 360, .width = 1280, .height = 720}), large = place({.x = 1920, .y = 1080, .width = 3840, .height = 2160});
	Check(Near(large.right - large.left, 86) && Near(large.left, small.left * 3) && Near(large.bottom, small.bottom * 3), "4K is 720p three times larger");
	Check(place({.x = 3830, .y = 1080, .width = 3840, .height = 2160}).right < 3830, "right edge: left of the cursor");
	const Box malus = Art({0, 0, 86, 86}, 98, 196), orb = Art({0, 0, 86, 86}, 98, 98);
	Check(Near(orb.left, 6) && Near(orb.bottom, 80) && Near(malus.top, 6) && Near(malus.bottom, 80) && Near(malus.right - malus.left, 37), "the art fills the plate in its own proportions");

	// Tooltips measured on 1280x720 screenshots (D2RLoader 1.4.2): lines, the item's rows, the box
	struct Seen { Tip tip; float top, bottom; const char* name; };
	for (const Seen& s : {Seen {{11, 370.4f, 435.7f}, 156, 370, "a cap"}, Seen {{17, 501, 566.4f}, 180, 501, "a rare cap"},
	                      Seen {{6, 305, 337.7f}, 181, 305, "a map in the top row"}, Seen {{6, 533.7f, 566.4f}, 410, 534, "a map in the bottom row"},
	                      Seen {{21, 305, 370.4f}, 325, 720, "Harlequin Crest, over the item"}}) {
		const Box span = TipSpan(s.tip, 720);
		Check(span.top - s.top < 2 && s.top - span.top < 2 && span.bottom - s.bottom < 2 && s.bottom - span.bottom < 2, std::string("tooltip where the game draws it: ") + s.name);
	}
	Check(Lines("") == 0 && Lines("a") == 1 && Lines("a\nb") == 2 && Lines("a\nb\n") == 2, "tooltip lines");
	Box none;
	Check(!Place({.x = 870, .y = 330, .width = 1280, .height = 720}, {39, 305, 370}, &none), "a tooltip as tall as the window: no icon over its text");

	std::vector<uint32_t> codes {pd2rx::orb::Code("wss "), pd2rx::orb::Code("cwss"), pd2rx::orb::Arcane, pd2rx::orb::Zakarum, pd2rx::orb::Angelic,
	                             pd2rx::orb::Horadrim, pd2rx::orb::Destruction, pd2rx::orb::Fortification, pd2rx::orb::Catalyst,
	                             pd2rx::sockets::Puzzlebox, pd2rx::sockets::Puzzlepiece, pd2rx::sockets::Malus, pd2rx::reroll::DemonicCube};
	codes.insert(codes.end(), std::begin(pd2rx::craft::Infusions), std::end(pd2rx::craft::Infusions));
	const auto root = Root(std::filesystem::absolute(argv[0]));
	std::ifstream file(root / "files/data/hd/items/items.json", std::ios::binary);
	std::stringstream json;
	json << file.rdbuf();
	const std::string text = json.str();
	std::set<std::string> seen;
	for (const uint32_t code : codes) {
		std::string name(reinterpret_cast<const char*>(&code), 4);
		name.resize(name.find_last_not_of(' ') + 1);
		const auto art = item_art::Choose(code, 0, {});
		const std::string asset = art.asset != nullptr ? art.asset : "";
		const size_t key = text.find("\"" + name + "\":"), value = text.find("\"asset\": \"", key), end = text.find('"', value + 10);
		Check(!asset.empty() && key != std::string::npos && text.substr(value + 10, end - value - 10) == asset, name + ": the art items.json names, " + asset);
		Check(!asset.empty() && std::filesystem::exists(root / "files/data/hd/global/ui/items" / art.folder / (asset + ".sprite")), name + ": its sprite is committed");
		Check(seen.insert(asset).second, name + ": no other material has this icon");
	}
	Check(codes.size() == 20, "all 20 materials");
	std::printf("%s\n", g_fail == 0 ? "armed_icon_check: ok" : "armed_icon_check: FAILED");
	return g_fail == 0 ? 0 : 1;
}
