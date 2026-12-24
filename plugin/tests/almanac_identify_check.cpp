#include "almanac_identify.h"
#include "../core-rules/almanac.h"

#include <cstdio>

int main() {
    using namespace D2RL::Items;
    int failed = 0;
    auto check = [&](bool ok) { if (!ok) ++failed; };
    ExistingItemOperation clicked {};
    clicked.item = 1;
    std::vector<ExistingItemOperation> ops {clicked};
    auto visit = [&](D2RL::ItemHandle handle, ItemContainer container, uint32_t flags = 0) {
        ItemInfo item {.structSize = ItemInfoSize};
        item.handle = handle;
        item.container = container;
        item.stateFlags = flags;
        check(hotkeys::CollectAlmanacTarget(nullptr, &item, &ops) == D2RL::Inventory::IterationAction::Continue);
    };
    visit(1, ItemContainer::Inventory);  // clicked item is not duplicated
    visit(2, ItemContainer::Inventory);
    visit(3, ItemContainer::Cube);
    visit(4, ItemContainer::Inventory, ItemStateIdentified);
    visit(5, ItemContainer::PersonalStash);
    visit(6, ItemContainer::SharedStash);
    visit(7, ItemContainer::Equipment);
    visit(8, ItemContainer::CustomPage);
    check(ops.size() == 3);
    if (ops.size() == 3) check(ops[0].item == 1 && ops[1].item == 2 && ops[2].item == 3);
    for (size_t i = 1; i < ops.size(); ++i) {
        check(ops[i].structSize == ExistingItemOperationSize);
        check(ops[i].kind == ExistingItemOperationKind::Edit);
        check(ops[i].edit.fields == EditFieldBit(EditField::Identified));
        check(ops[i].edit.stateFlags == ItemStateIdentified);
    }
    // Keep an explicitly clicked stash target without sweeping its neighbors.
    ops.resize(1);
    visit(1, ItemContainer::PersonalStash);
    visit(9, ItemContainer::PersonalStash);
    visit(2, ItemContainer::Inventory);
    check(ops.size() == 2);
    // The right click (core-rules/almanac.h): the item id of client command 0x26 and what it identifies.
    uint8_t use[0x24] = {0x26, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0x2a, 0x01};
    uint32_t id = 0;
    check(almanac::UsedItemId(use, sizeof use, &id) && id == 0x12a);
    check(!almanac::UsedItemId(use, sizeof use - 1, &id) && !almanac::UsedItemId(nullptr, sizeof use, &id));
    use[0] = 0x27;
    check(!almanac::UsedItemId(use, sizeof use, &id));
    ItemInfo item {.structSize = ItemInfoSize};
    for (const auto container : {ItemContainer::Inventory, ItemContainer::Cube}) {
        item.container = container;
        item.stateFlags = 0;
        check(almanac::IsTarget(item));
        item.stateFlags = ItemStateIdentified;
        check(!almanac::IsTarget(item));
    }
    item.stateFlags = 0;
    for (const auto container : {ItemContainer::PersonalStash, ItemContainer::SharedStash, ItemContainer::Equipment,
                                 ItemContainer::Belt, ItemContainer::Cursor, ItemContainer::CustomPage}) {
        item.container = container;
        check(!almanac::IsTarget(item));
    }
    std::printf("Almanac identify targets: %s (%d failures)\n", failed == 0 ? "PASS" : "FAIL", failed);
    return failed != 0;
}
