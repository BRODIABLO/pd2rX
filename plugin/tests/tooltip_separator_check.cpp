// Host self-check of plugin/common/tooltip_separator.h: the pd2rX tooltip separator (BRODIABLO/Diablo#1346).
#include "tooltip_separator.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace pd2rx::tooltip_separator;
namespace lines = pd2::corruption_lines;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

static auto Added(const std::string& start, const std::string& built, bool* ok = nullptr, size_t size = 1024) -> std::string {
	char buf[1024] = {};
	std::snprintf(buf, sizeof(buf), "%s%s", start.c_str(), built.c_str());
	const bool r = Add(buf, size, start.size());
	if (ok != nullptr) {
		*ok = r;
	}
	return buf;
}

int main() {
	const std::string bar = "\n" + std::string(lines::Lead) + GoldCode + std::string(Dashes) + std::string(lines::Lead);
	CHECK("the bar follows the top property line (the last one), then the blue comes back",
	      Added("", "+10 to Strength\n+20% Faster Cast Rate") == "+10 to Strength\n+20% Faster Cast Rate" + bar + "3");
	CHECK("a trailing newline stays last", Added("", "+10 to Strength\n") == "+10 to Strength" + bar + "3\n");
	bool ok = true;
	CHECK("no property line, no bar", Added("", "", &ok).empty() && !ok);
	CHECK("a build that added only a newline gets no bar", Added("x", "\n", &ok) == "x\n" && !ok);
	CHECK("text before the build is kept as it is", Added("below\n", "a") == "below\na" + bar + "3");
	const std::string red = std::string(lines::Lead) + lines::RedCode;
	CHECK("the bar ends on the colour active before it", Added("", red + "a") == red + "a" + bar + lines::RedCode);
	CHECK("a result that does not fit leaves the text untouched", Added("", "abc", &ok, 10) == "abc" && !ok);
	std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
