// Soul Shards from Hell monsters (BRODIABLO/Diablo#914, parent #300): one native roll per eligible death, after every
// existing death reward (soul_shard_drop.cpp, common/soul_shard_drop.h).
#pragma once

#include "death_steps.h"

#include <cstddef>

// Called last by key_drops' monster-death listener. Rolls the monster's Soul Shard gate once and drops at most one shard.
auto SoulShardDrop(const DeathContext& death) noexcept -> void;
// Live counters for the status command.
auto SoulShardCounters(char* out, size_t size) noexcept -> void;
