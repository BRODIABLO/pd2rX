// address_rows.h gives the search's own result or nothing (BRODIABLO/Diablo#1548). Without an argument it runs on a made-up image. With a
// memdump.py folder it resolves every shared and PD2R entry twice on that image, by full search and with the committed rows, and fails on
// any difference; `clean` after the folder also fails when a row is not used (a dump taken with no plugin).
//   address_rows_check.exe <dump folder> [clean]
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "address_rows.h"
#include "log.h"
#include "pd2_engine.h"
#include "signatures.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using sigscan::Entry;
using sigscan::Kind;
using sigscan::State;

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct Result {
	State state;
	uint64_t rva;
	bool cached;
};

auto Snapshot(std::span<Entry* const> entries) -> std::vector<Result> {
	std::vector<Result> out;
	for (const Entry* e : entries) {
		out.push_back({e->state, e->rva, e->cached});
	}
	return out;
}

auto Search(std::span<Entry* const> entries, uint64_t base) -> std::vector<Result> {
	sigscan::Resolve(entries.data(), entries.size(), base, nullptr, 0);
	return Snapshot(entries);
}

auto WithRows(std::span<Entry* const> entries, uint64_t base, std::span<const address_rows::FoundAt> found, uint32_t core = address_rows::CoreStamp)
    -> std::vector<Result> {
	const address_rows::Rows rows(entries, base, core, found);
	const sigscan::Cache cache = rows.Cache();
	sigscan::Resolve(entries.data(), entries.size(), base, &cache, 1, core);
	return Snapshot(entries);
}

// Entries whose two results differ in state or address.
auto Differences(std::span<Entry* const> entries, const std::vector<Result>& a, const std::vector<Result>& b, bool print) -> int {
	int count = 0;
	for (size_t i = 0; i < entries.size(); ++i) {
		if (a[i].state != b[i].state || a[i].rva != b[i].rva) {
			++count;
			if (print) {
				std::printf("  %s: search %s 0x%llx, rows %s 0x%llx\n", entries[i]->name, sigscan::StateText(a[i].state), a[i].rva,
				            sigscan::StateText(b[i].state), b[i].rva);
			}
		}
	}
	return count;
}

auto Milliseconds(LARGE_INTEGER from) -> double {
	LARGE_INTEGER now, frequency;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	return 1000.0 * static_cast<double>(now.QuadPart - from.QuadPart) / static_cast<double>(frequency.QuadPart);
}

int Dump(const std::string& folder, bool clean) {
	FILE* f = nullptr;
	if (fopen_s(&f, (folder + "/image.bin").c_str(), "rb") != 0 || f == nullptr) {
		std::printf("FAIL: no image.bin in %s\n", folder.c_str());
		return 1;
	}
	_fseeki64(f, 0, SEEK_END);
	const auto size = static_cast<size_t>(_ftelli64(f));
	_fseeki64(f, 0, SEEK_SET);
	auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	const bool read = image != nullptr && std::fread(image, 1, size, f) == size;
	std::fclose(f);
	const auto base = reinterpret_cast<uint64_t>(image);
	Check(read && build_guard::ImageStamp(base) == address_rows::GameStamp && address_rows::ImageSize(base) == size, "the dump is the rows' game image");
	if (g_failures != 0) {
		return 1;
	}
	std::vector<Entry*> entries(std::begin(d2r::sig::Shared), std::end(d2r::sig::Shared));
	entries.insert(entries.end(), std::begin(d2r::sig::Pd2r), std::end(d2r::sig::Pd2r));
	LARGE_INTEGER start;
	QueryPerformanceCounter(&start);
	const auto search = Search(entries, base);
	const double searchTime = Milliseconds(start);
	QueryPerformanceCounter(&start);
	const auto rows = WithRows(entries, base, address_rows::Found);
	const double rowsTime = Milliseconds(start);
	size_t found = 0, cached = 0;
	for (size_t i = 0; i < entries.size(); ++i) {
		found += search[i].state == State::Ok ? 1 : 0;
		cached += rows[i].cached ? 1 : 0;
		if (search[i].state != State::Ok) {
			std::printf("  %s %s (rows: %s)\n", entries[i]->name, sigscan::StateText(search[i].state), sigscan::StateText(rows[i].state));
		} else if (!rows[i].cached) {
			std::printf("  %s was searched, its row does not hold here\n", entries[i]->name);
		}
	}
	std::printf("%zu entries: %zu found by search in %.0f ms; with rows in %.0f ms, %zu from their row\n", entries.size(), found, searchTime, rowsTime, cached);
	Check(Differences(entries, search, rows, true) == 0, "every entry has the search's state and address");
	if (clean) {
		Check(cached == std::size(address_rows::Found) && cached == found, "every row is used and every found address has one");
	}
	return g_failures == 0 ? 0 : 1;
}

struct FakeImage {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	IMAGE_SECTION_HEADER text {};
	alignas(16) uint8_t code[0x400] {};
	uint8_t data[0x100] {};
};

Entry g_code {"Code", "test", Kind::Code, 2, 0, "11 22 33 44"};
Entry g_rip {"Rip", "test", Kind::Rip, 2, 6, "51 52 ?? ?? ?? ?? 53"};
Entry g_twice {"Twice", "test", Kind::Code, 0, 0, "61 62 63"};
Entry* const Entries[] = {&g_code, &g_rip, &g_twice};

}  // namespace

int main(int argc, char** argv) {
	if (argc > 1) {
		return Dump(argv[1], argc > 2 && std::strcmp(argv[2], "clean") == 0);
	}
	static FakeImage image;
	const auto base = reinterpret_cast<uint64_t>(&image);
	image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	image.dos.e_lfanew = offsetof(FakeImage, nt);
	image.nt.Signature = IMAGE_NT_SIGNATURE;
	image.nt.FileHeader.TimeDateStamp = address_rows::GameStamp;
	image.nt.FileHeader.NumberOfSections = 1;
	image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	image.nt.OptionalHeader.SizeOfImage = sizeof(FakeImage);
	constexpr uint32_t Text = offsetof(FakeImage, code), Data = offsetof(FakeImage, data);
	image.text.VirtualAddress = Text;
	image.text.Misc.VirtualSize = sizeof(image.code);
	image.text.Characteristics = IMAGE_SCN_MEM_EXECUTE;
	const auto put = [](uint32_t at, std::initializer_list<uint8_t> bytes) { std::copy(bytes.begin(), bytes.end(), image.code + at); };
	const auto pointRip = [](int64_t rva) {
		const auto field = static_cast<int32_t>(rva - (Text + 0x80 + 6));
		std::memcpy(image.code + 0x82, &field, 4);
	};
	put(0x40, {0x11, 0x22, 0x33, 0x44});
	put(0x80, {0x51, 0x52, 0, 0, 0, 0, 0x53});
	pointRip(Data + 8);
	put(0xc0, {0x61, 0x62, 0x63});
	const address_rows::FoundAt found[] = {{"Code", Text + 0x40}, {"Rip", Text + 0x80}, {"Twice", Text + 0xc0}, {"Unknown", 0x10}};

	auto search = Search(Entries, base);
	auto rows = WithRows(Entries, base, found);
	Check(g_code.rva == Text + 0x42 && g_rip.rva == Data + 8 && Differences(Entries, search, rows, true) == 0, "rows give the search's addresses");
	Check(rows[0].cached && rows[1].cached && rows[2].cached, "every address comes from its row");

	rows = WithRows(Entries, base, found, address_rows::CoreStamp + 1);
	Check(!rows[0].cached && !rows[1].cached && Differences(Entries, search, rows, true) == 0, "another D2RCore uses no row");
	image.nt.FileHeader.TimeDateStamp = address_rows::GameStamp + 1;
	Check(address_rows::Rows(Entries, base, address_rows::CoreStamp, found).Cache().count == 0, "another game image gets no row");
	image.nt.FileHeader.TimeDateStamp = address_rows::GameStamp;

	const address_rows::FoundAt wrong[] = {{"Code", Text + 0x44}, {"Rip", 0xfffffff0}, {"Twice", Text + 0xc0}};
	rows = WithRows(Entries, base, wrong);
	Check(!rows[0].cached && !rows[1].cached && rows[2].cached && Differences(Entries, search, rows, true) == 0, "a wrong row goes to the search");

	pointRip(Data + 0x20);  // the loader or a plugin moved the table: the address follows, as the search's does
	search = Search(Entries, base);
	rows = WithRows(Entries, base, found);
	Check(rows[1].cached && rows[1].rva == Data + 0x20 && Differences(Entries, search, rows, true) == 0, "a moved address is read from the image");
	pointRip(int64_t {sizeof(FakeImage)} + 0x100);
	search = Search(Entries, base);
	rows = WithRows(Entries, base, found);
	Check(search[1].state == State::OutOfImage && Differences(Entries, search, rows, true) == 0, "an address outside the image fails as the search's does");
	pointRip(Data + 8);

	put(0x40, {0xe9});  // another plugin patched the signature
	search = Search(Entries, base);
	rows = WithRows(Entries, base, found);
	Check(search[0].state == State::NotFound && Differences(Entries, search, rows, true) == 0, "a patched signature fails as the search's does");
	put(0x40, {0x11});

	{
		const address_rows::Rows made(Entries, base, address_rows::CoreStamp, found);
		const sigscan::Cache cache = made.Cache();
		image.data[8] ^= 1;
		sigscan::Resolve(Entries, std::size(Entries), base, &cache, 1, address_rows::CoreStamp);
		Check(made.Stale(), "a value that changed before Resolve asks for a new search");
		image.data[8] ^= 1;
		sigscan::Resolve(Entries, std::size(Entries), base, &cache, 1, address_rows::CoreStamp);
		Check(!made.Stale(), "an unchanged one does not");
	}

	// The comparison itself must see a wrong address: a second match makes the search refuse what the row still accepts.
	put(0x200, {0x61, 0x62, 0x63});
	search = Search(Entries, base);
	rows = WithRows(Entries, base, found);
	Check(Differences(Entries, search, rows, false) == 1, "the comparison reports a row that disagrees with the search");
	return g_failures == 0 ? 0 : 1;
}
