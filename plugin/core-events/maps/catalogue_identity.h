#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace catalogue_identity {
enum Flag : std::uint8_t {
    Displayed = 1, Ownable = 2, Discoverable = 4, Counted = 8, Secret = 16,
};

struct IdentityRecord {
    int record;
    int identity;
    std::uint8_t flags;

    constexpr bool has(Flag flag) const noexcept { return (flags & flag) != 0; }
};

#include "catalogue_identity_records.h"

constexpr std::span<const IdentityRecord> records(int category) noexcept {
    switch (category) {
        case 0: return identitiesU;
        case 1: return identitiesS;
        default: return {};
    }
}

constexpr const IdentityRecord* lookup(int category, int record) noexcept {
    const auto table = records(category);
    const auto found = std::lower_bound(table.begin(), table.end(), record,
        [](const IdentityRecord& entry, int id) { return entry.record < id; });
    return found != table.end() && found->record == record ? &*found : nullptr;
}

constexpr int discoveryKey(int category, int record) noexcept {
    const auto entry = lookup(category, record);
    return entry && entry->has(Discoverable) ? entry->identity : -1;
}

struct Progress {
    int discovered = 0;
    int total = 0;
};

template<class HasDiscovery>
constexpr Progress progress(int category, HasDiscovery hasDiscovery) {
    Progress result;
    for (const auto& row : records(category)) {
        if (row.record != row.identity) continue;
        if (row.has(Counted)) ++result.total;
        if (row.has(Discoverable) && hasDiscovery(row.identity)) ++result.discovered;
    }
    return result;
}
}
