"""Validate the #911 probability proof and its source-table witnesses."""

import sys
import unittest
from fractions import Fraction as F
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import soul_drops as lab  # noqa: E402


class SoulShardOdds(unittest.TestCase):
    def test_native_admission_and_stat_cap(self):
        offline = [lab.exponent(p) for p in lab.PLAYERS]
        self.assertEqual(offline, [1, 2, 3, 4])
        self.assertEqual([lab.scaled_nodrop(16, 16, n) for n in offline], [16, 5, 2, 1])
        self.assertEqual(lab.exponent(8, party=8), 8)
        self.assertEqual(lab.exponent(8, party=8, stat100=2), 2)
        self.assertEqual(lab.scaled_nodrop(16, 16, 8), 0)
        self.assertEqual(lab.scaled_nodrop(0, 16, 8), 0)

    def test_all_approved_categories_hit_p1_and_scale_under_same_graph(self):
        self.assertEqual(len(lab.TARGETS), 32)
        for source, target in lab.TARGETS.items():
            classes = lab.lab_graph(target)
            for players, multiplier in zip(lab.PLAYERS, (F(1), F(32, 21), F(16, 9), F(32, 17))):
                with self.subTest(source=source, players=players):
                    items = lab.distribution(classes, lab.GATE, lab.exponent(players))
                    success = target * multiplier
                    self.assertEqual(items, {lab.Drop(): 1 - success, lab.Drop(shards=1): success})
                    self.assertLessEqual(max(sum(w for _, w in tc.entries) for tc in classes.values()), 1000)

    def test_ordinary_worked_examples(self):
        hell = lab.lab_graph(F(1, 500000))
        t3 = lab.lab_graph(F(1, 160000))
        self.assertEqual(hell["Soul lab payload 1"].entries, (("Soul lab payload 2", 1), (lab.MISS, 249)))
        self.assertEqual(t3["Soul lab payload 1"].entries, (("Soul lab payload 2", 1), (lab.MISS, 79)))
        self.assertEqual(hell["Soul lab payload 2"].entries, ((lab.SHARD, 1), (lab.MISS, 999)))
        self.assertEqual(t3["Soul lab payload 2"], hell["Soul lab payload 2"])

    def test_a_shared_cap_clips_a_suffix_and_displaces_loot_if_reserved_first(self):
        lab_classes = lab.lab_graph(F(1, 20))
        rows = {**lab_classes, "loot": lab.TC(-6, 0, (("r01", 6),))}
        rows["suffix"] = lab.TC(-2, 0, (("loot", 1), (lab.GATE, 1)))
        rows["prefix"] = lab.TC(-2, 0, ((lab.GATE, 1), ("loot", 1)))
        self.assertEqual(lab.distribution(rows, "suffix", 1), {lab.Drop(old_items=6): F(1)})
        self.assertEqual(lab.distribution(rows, "prefix", 1),
                         {lab.Drop(old_items=5, shards=1): F(1, 20), lab.Drop(old_items=6): F(19, 20)})
        self.assertEqual(lab.distribution(rows, "loot", 1), {lab.Drop(old_items=6): F(1)})
        self.assertEqual(lab.shard_probability(lab.distribution(rows, lab.GATE, 1, cap=1)), F(1, 20))

    def test_source_table_witnesses_for_existing_loot(self):
        rows = lab.load_tcs(lab.ROOT)
        hell = rows["Act 1 (H) H2H A"]
        t3 = rows["Map H2H t3"]
        self.assertEqual((hell.picks, hell.no_drop, sum(w for _, w in hell.entries)), (1, 95, 903))
        self.assertEqual((t3.picks, t3.no_drop, sum(w for _, w in t3.entries)), (1, 95, 903))
        self.assertEqual(rows["Map Miniboss t3"].entries, ())
        for root, count in (("Duriel (H)", 6), ("Map Boss T3", 5), ("UberAncients", 6), ("Uber Izual", 6)):
            with self.subTest(root=root):
                self.assertEqual(lab.distribution(rows, root, 1), {lab.Drop(old_items=count): F(1)})

    def test_act_boss_map_copies_share_base_and_quest_classes(self):
        monstats = {row["Id"]: row for row in lab.read_rows(lab.ROOT, "monstats")}
        for boss in ("andariel", "duriel", "mephisto", "diablo", "baalcrab"):
            for field in ("TreasureClass(H)", "TreasureClassQuest(H)"):
                with self.subTest(boss=boss, field=field):
                    self.assertEqual(monstats[boss][field], monstats[boss + "Map"][field])


if __name__ == "__main__":
    unittest.main()
