"""Static Warlock balance checks T1-T4 (docs/research/warlock/rebalance-proposal.md section 9.1, #2986)."""
import re
import unittest

import data_tables as dt


class WarlockBalance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if dt.DATA is None:
            raise unittest.SkipTest("no built tables")
        cls.skills = dt.rows("skills")
        cls.war = [r for r in cls.skills if r["charclass"] == "war"]
        cls.missiles = {r["Missile"]: r for r in dt.rows("missiles")}

    def test_t1_war_calcs_balanced_and_resolve(self):
        names = {r["skill"] for r in self.skills}
        for r in self.war:
            for col, v in r.items():
                if "calc" not in col or not v:
                    continue
                self.assertEqual(v.count("("), v.count(")"), f"{r['skill']}/{col}: {v}")
                for n in re.findall(r"skill\('([^']+)'", v):
                    self.assertIn(n, names, f"{r['skill']}/{col}")
                for n in re.findall(r"miss\('([^']+)'", v):
                    self.assertIn(n, self.missiles, f"{r['skill']}/{col}")

    def test_t2_grimoire_automagic_group_unshared(self):
        groups = {r["auto prefix"] for r in dt.rows("armor") if r["type"] == "grim"}
        self.assertEqual(len(groups), 1)
        for r in dt.rows("armor"):
            if r["type"] != "grim":
                self.assertNotIn(r["auto prefix"], groups, r["name"])
        for r in dt.rows("automagic"):
            if r["group"] in groups:
                self.assertNotEqual(r["mod1code"], "move1", r["Name"])

    def test_t3_casting_delay_tooltips_match_localdelay(self):
        desc = {r["skilldesc"]: r for r in dt.rows("skilldesc")}
        for r in self.war:
            d = desc.get(r["skilldesc"])
            if not d:
                continue
            for page in ("dsc2", "dsc3"):
                for i in range(1, 10):
                    if d.get(f"{page}texta{i}") == "StrSkillCastingDelaySingular":
                        self.assertEqual(d[f"{page}calca{i}"], r["localdelay"], r["skill"])

    def test_t4_flame_wave_burn_is_not_pd2_meteorfire(self):
        for n in ("flamewavefire", "flamewavelingerfire"):
            for i in (1, 2, 3):
                sub = self.missiles[n].get(f"SubMissile{i}")
                if sub:
                    self.assertIn(sub, self.missiles)
                    self.assertNotEqual(sub, "meteorfire", n)
                    self.assertEqual(self.missiles[sub]["HitShift"], "3", sub)  # D2R's value

    def test_t10_demon_summon_cells(self):
        # shortcut: guards the proposal 3.1/7.1 cells, not the evaluated tooltip numbers (no calc evaluator); upgrade with one
        by = {r["skill"]: r for r in self.war}
        g, t, b = by["Summon Goatman"], by["Summon Tainted"], by["Blood Oath"]
        self.assertEqual((g["Param5"], g["Param6"]), ("15", "15"))
        for src in ("Summon Tainted", "Summon Defiler"):
            self.assertIn(f"skill('{src}'.blvl)", g["passivecalc3"])
        self.assertIn("12*(", g["passivecalc3"])
        self.assertEqual(g["passivestat7"], "")
        self.assertEqual((g["localdelay"], t["localdelay"]), ("25", "25"))
        f = next(r for r in self.skills if r["skill"] == "Tainted Fire Ball")
        self.assertEqual(f["Param8"], "8")
        self.assertEqual([f[k] for k in ("EMinLev4", "EMinLev5", "EMaxLev4", "EMaxLev5")], ["38", "36", "40", "38"])
        for src in ("Blood Boil", "Summon Goatman"):
            self.assertIn(f"skill('{src}'.blvl)", f["EDmgSymPerCalc"])
        self.assertEqual((b["Param5"], b["Param6"], b["Param8"]), ("25", "15", "50"))


if __name__ == "__main__":
    unittest.main()
