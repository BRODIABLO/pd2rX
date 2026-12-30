"""BRODIABLO/Diablo#1578: skill and missile functions reach their rows through the SDK, never through D2R's tables."""
import re
import unittest
from pathlib import Path

PLUGIN = Path(__file__).resolve().parents[2] / "plugin"
# the eight tables the SDK has a kind for; missiles' srvdmg (MissileSrvDmgTable) has none
TABLE = r"\b(?:SrvDo|CltDo|SrvSt|CltSt|MissileSrvDo|MissileSrvHit|MissileCltDo|MissileCltHit)Table"


def sources() -> dict[str, str]:
    files = [p for p in PLUGIN.rglob("*") if p.suffix in (".cpp", ".h") and p.relative_to(PLUGIN).parts[0] not in ("build", "tests")]
    return {p.relative_to(PLUGIN).as_posix(): p.read_text(encoding="utf-8", errors="replace") for p in files}


class SkillFunctionTables(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.sources = sources()

    def test_no_source_computes_a_slot_address(self) -> None:
        # a write needs the slot's address; sdk_functions.h takes the table and the number instead
        users = [name for name, text in self.sources.items() if re.search(TABLE + r"(?:\.rva|\.address)?\s*\+", text)]
        self.assertEqual(users, [])

    def test_the_toolkit_router_is_not_installed(self) -> None:
        # skill_router::InstallRouter writes slot 190 of D2R's srvdo table
        self.assertEqual([name for name, text in self.sources.items() if "skill_router::InstallRouter" in text], [])

    def test_the_layer_writes_no_image_bytes(self) -> None:
        text = self.sources["core-rules/sdk_functions/sdk_functions.cpp"]
        self.assertIsNone(re.search(r"PatchWrite|MutationService|InstallInlineHook", text))

    def test_only_the_damage_column_is_written(self) -> None:
        text = self.sources["core-rules/skill_functions.cpp"]
        self.assertEqual(text.count("PatchWriteU64("), 1)
        self.assertRegex(text, r"table\.entry == &d2r::sig::MissileSrvDmgTable\s*\? context->PatchWriteU64\(")


if __name__ == "__main__":
    unittest.main()
