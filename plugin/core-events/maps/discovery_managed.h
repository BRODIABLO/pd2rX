#pragma once

#include <cstdint>

namespace grail {

enum class ManagedScopeResult : uint32_t { Refused, Unmanaged, Verified };

struct ManagedScopeIdentity {
    char profile[37]{};
    char character[37]{};
};

using ResolveManagedScope = ManagedScopeResult (*)(const wchar_t* profile, const char* name,
    const uint8_t* save, uint32_t saveSize, ManagedScopeIdentity* identity, uint32_t identitySize) noexcept;
}
