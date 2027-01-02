#pragma once
// The rules in use. A file that does not load leaves the last good rules in place.

#include "rules/filter_files.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace RuffLootFilter {

class RuleStore {
public:
    using Table = std::shared_ptr<const Schema::FilterRuleTable>;

    [[nodiscard]] Table Current() const noexcept {
        std::lock_guard lock(mutex_);
        return current_;
    }

    [[nodiscard]] bool Load(const std::filesystem::path& file, const std::filesystem::path& modRoot,
                            const Schema::LogFn& log, std::string& error, bool* unreadable = nullptr,
                            const std::function<void(Schema::FilterRuleTable&)>& adjust = {}) {
        const auto fresh = Schema::LoadFilterRuleTable(file, generation_ + 1U, log, modRoot, &error, unreadable);
        if (!fresh) return false;
        if (adjust) adjust(*fresh);
        ++generation_;
        Table next = fresh;
        std::lock_guard lock(mutex_);
        current_.swap(next);
        return true;
    }

    void Clear() noexcept {
        Table old;
        std::lock_guard lock(mutex_);
        current_.swap(old);
    }

private:
    mutable std::mutex mutex_;
    Table current_;
    std::uint64_t generation_{};
};

} // namespace RuffLootFilter
