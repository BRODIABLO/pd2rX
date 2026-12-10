"""King Leoric's skeleton summon (#3169): #3128 cleared it with his new art. The map-boss AI casts Skill1
(plugin/core-events/maps/megademon_ai.cpp), and the nova's last missile raises leoricGuards."""
import unittest

import data_tables


class LeoricSummon(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_cast_and_summon_chain(self):
        monsters = [r for r in data_tables.rows("monstats") if r["Id"] != "Expansion"]
        boss = next(r for r in monsters if r["Id"] == "leoricMapBoss")
        self.assertEqual(("LeoricSummonNova", "SC", "1"), (boss["Skill1"], boss["Sk1mode"], boss["Sk1lvl"]))
        look = next(r for r in data_tables.rows("monstats2") if r["Id"] == boss["MonStatsEx"])
        self.assertEqual("1", look["mSC"])

        skill = next(r for r in data_tables.rows("skills") if r["skill"] == boss["Skill1"])
        missiles = {r["Missile"]: r for r in data_tables.rows("missiles")}
        nova = missiles[skill["srvmissilea"]]
        orb = missiles[nova["HitSubMissile1"]]
        bolt = missiles[orb["SubMissile1"]]
        self.assertEqual("leoricGuards", monsters[int(bolt["sHitPar1"])]["Id"])


if __name__ == "__main__":
    unittest.main()
