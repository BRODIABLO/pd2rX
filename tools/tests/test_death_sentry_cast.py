"""BRODIABLO/Diablo#2153: the Death Sentry AI rolls `aip3` percent to cast monster slot 2 in mode 14.

It does not check that the slot holds a skill, so a cast from an empty slot stops the game (Units.cpp:2835,
`ptUnit->hAnimSequence`). PD2 leaves `Skill2` blank, so the chance must be 0.
"""
import unittest

import data_tables


class DeathSentryCast(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_a_death_sentry_without_a_second_skill_never_casts_it(self):
        sentries = [row for row in data_tables.rows("monstats") if row["AI"].lower() == "deathsentry"]
        self.assertTrue(sentries, "no monstats row uses the Death Sentry AI")
        chances = {(row["Id"], column): row[column] for row in sentries if not row["Skill2"]
                   for column in ("aip3", "aip3(N)", "aip3(H)")}
        self.assertEqual(chances, dict.fromkeys(chances, "0"))


if __name__ == "__main__":
    unittest.main()
