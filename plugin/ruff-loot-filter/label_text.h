#pragma once
// The label's text: the rule's own name, then the stack count.

#include "unit_cache.h"

#include <array>
#include <cstring>
#include <string_view>

namespace RuffLootFilter {

// Writes the new label to `output` and returns its length, or 0 to keep the game's own label. Gold already carries its
// amount.
[[nodiscard]] inline std::size_t BuildLabelText(const Schema::EvaluatedDecision& decision, std::string_view native,
                                                std::uint32_t quantity, bool gold, char* output,
                                                std::size_t capacity) noexcept {
    if (!output || capacity == 0 || native.empty()) return 0;
    const bool named = decision.matched && decision.hasName && decision.bytes > 1U;
    const bool counted = quantity > 1U && !gold;
    if (!named && !counted) return 0;
    std::array<char, 256> expanded{};
    std::string_view base = native;
    if (named) {
        const std::string_view rule(decision.name.data(), decision.bytes - 1U);
        std::size_t bytes = 0;
        base = Cache::QuantityFormat::ExpandNameTemplate(rule, native, expanded.data(), (std::min)(capacity, expanded.size()), bytes)
                   ? std::string_view(expanded.data(), bytes)
                   : rule;
    }
    std::size_t length = 0;
    if (counted && Cache::QuantityFormat::Append(base, quantity, output, capacity, length)) return length;
    if (!named || base.size() >= capacity) return 0;
    std::memcpy(output, base.data(), base.size());
    output[base.size()] = '\0';
    return base.size();
}

} // namespace RuffLootFilter
