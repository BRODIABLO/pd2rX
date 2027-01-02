// core-events, core-rules, core-ui: the compiled cubemain rows, read through the PluginSDK's DataTableService (BRODIABLO/Diablo#1791), for every part that
// walks the recipes. The service answers only on the thread that loaded the tables, and its row pointers expire at the next
// load. So each table load copies the rows here (DataTablesLoadedEvent), and a reader on any thread takes the current copy
// with Get and holds it while it keeps a row pointer: a reload replaces the copy and never frees one still held. Live gives
// the game's own row, for the game thread where the engine hands over or takes one. A missing or refused service, or rows of
// another size, leaves the rows empty, so their readers do nothing.
#pragma once

#include "log.h"
#include "pd2_engine.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/lifecycle_events.h>

#include <array>
#include <memory>
#include <mutex>
#include <vector>

namespace pd2::cuberecipes {

namespace tables = D2RL::DataTables;

class Table {
public:
	Table() = default;
	Table(const uint8_t* rows, uint32_t count) : bytes_(rows, rows + size_t {count} * d2r::rva::CubeRecordSize) {}
	auto Count() const noexcept -> int32_t { return static_cast<int32_t>(bytes_.size() / d2r::rva::CubeRecordSize); }
	// null past the last row
	auto Row(int32_t index) const noexcept -> const uint8_t* {
		return index >= 0 && index < Count() ? bytes_.data() + size_t {static_cast<uint32_t>(index)} * d2r::rva::CubeRecordSize
		                                     : nullptr;
	}

private:
	std::vector<uint8_t> bytes_;
};
using TablePtr = std::shared_ptr<const Table>;

// The SDK numbers its banks 1 to 3 (Classic, LoD, RotW), as the game's data flag does.
inline constexpr uint32_t FirstBank = static_cast<uint32_t>(tables::Bank::Classic);
inline constexpr uint32_t LastBank = static_cast<uint32_t>(tables::Bank::Rotw);

struct State {
	std::mutex guard;
	std::array<TablePtr, LastBank + 1> banks;  // indexed by the bank's number; 0 stays empty
	const D2RL::DataTableService* service = nullptr;
	bool bound = false;
};
inline State g_state;  // one per plugin DLL

// The copy of `bank`'s rows from the last load; empty when there is none. Never null.
inline auto Get(uint32_t bank) noexcept -> TablePtr {
	static const TablePtr none = std::make_shared<const Table>();
	const std::scoped_lock lock(g_state.guard);
	return bank <= LastBank && g_state.banks[bank] != nullptr ? g_state.banks[bank] : none;
}

// The game's own row, or null. Game thread only.
inline auto Live(const D2RL::PluginContext* context, const D2RL::DataTableService* service, uint32_t bank, int32_t index) noexcept
	-> const uint8_t* {
	tables::RowView row {.structSize = tables::RowViewSize};
	if (service == nullptr || index < 0 ||
	    service->getRow(context, static_cast<tables::Bank>(bank), tables::TableId::CubeMain, static_cast<uint32_t>(index), &row) !=
	        tables::Result::Success ||
	    row.rowSize != d2r::rva::CubeRecordSize) {
		plog::Warn("cube recipes: bank %u row %d not read (row size %u); nothing is done with it", bank, index, row.rowSize);
		return nullptr;
	}
	return static_cast<const uint8_t*>(row.row);
}

// Copies every bank. Runs on the table thread, after each load.
inline void __cdecl Copy(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	for (uint32_t bank = FirstBank; bank <= LastBank; ++bank) {
		tables::TableView view {.structSize = tables::TableViewSize};
		const auto result =
			g_state.service->getTable(context, static_cast<tables::Bank>(bank), tables::TableId::CubeMain, &view);
		TablePtr copy;
		if (result != tables::Result::Success || view.rows == nullptr) {
			plog::Warn("cube recipes: bank %u not read (%u); its recipes are off", bank, static_cast<uint32_t>(result));
		} else if (view.rowSize != d2r::rva::CubeRecordSize) {
			plog::Warn("cube recipes: bank %u rows are %u bytes, not %d; its recipes are off", bank, view.rowSize,
			           d2r::rva::CubeRecordSize);
		} else {
			if (view.rowCount == 0) {
				plog::Warn("cube recipes: bank %u is empty; its recipes are off", bank);
			}
			copy = std::make_shared<const Table>(static_cast<const uint8_t*>(view.rows), view.rowCount);
		}
		const std::scoped_lock lock(g_state.guard);
		g_state.banks[bank] = std::move(copy);
	}
}

// Call once from the plugin's load, before the tables load. A second call keeps the first one's listener.
inline auto Bind(const D2RL::PluginContext* context) noexcept -> bool {
	if (g_state.bound) {
		return true;
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_state.service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_state.service, D2RL::DataTableServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		plog::Warn("cube recipes: no data table or lifecycle service; every part that reads cubemain's rows is off");
		return false;
	}
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = Copy};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	g_state.bound = lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
	if (!g_state.bound) {
		plog::Warn("cube recipes: the table load listener was refused; every part that reads cubemain's rows is off");
	}
	return g_state.bound;
}

}  // namespace pd2::cuberecipes
