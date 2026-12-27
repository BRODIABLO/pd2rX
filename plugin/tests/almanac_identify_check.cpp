#include "../core-rules/almanac.h"

#include <cstdio>

int main() {
    using namespace D2RL::Items;
    int failed = 0;
    auto check = [&](bool ok) { if (!ok) ++failed; };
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
