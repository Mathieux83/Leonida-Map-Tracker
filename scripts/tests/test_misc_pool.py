"""An unnamed id joins the position pool of its game category instead of staying in 'misc'."""
import sys
import unittest
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import build_game_item_map as build  # noqa: E402


def table():
    text = (ROOT / "assets/data/game_items.txt").read_text(encoding="ascii")
    return [line.split() for line in text.splitlines() if not line.startswith("#")]


class MiscPool(unittest.TestCase):
    def test_rule(self):
        lines = ["AAAAAAA1 p style", "AAAAAAA2 p misc", "BBBBBBB1 p misc", "CCCCCCC1 p style", "CCCCCCC2 p watch", "CCCCCCC3 p misc",
                 "DDDDDDD1 c mg:1", "DDDDDDD2 p misc"]
        category = {line.split()[0]: line[0] for line in lines}
        self.assertEqual(build.pool_misc_by_category(lines, category), 1)
        self.assertEqual(lines[1], "AAAAAAA2 p style")
        self.assertEqual([line.split()[2] for line in lines[2:]], ["misc", "style", "watch", "misc", "mg:1", "misc"])

    def test_jason_styles_have_as_many_ids_as_markers(self):
        # Each with its own marker since (collectable_markers.txt)
        category = build.read_categories(ROOT / "scripts/data/collectable_categories.txt")[1]
        ids = [r[0] for r in table() if r[1] == "c" and category.get(r[0]) == category["DDC7AB2B"]]
        self.assertEqual(len(ids), 13)
        self.assertIn(["DDC7AB2B", "c", "mg:1099445"], table())  # Facial Hairstyle - Lumberjack, picked up in game

    def test_table_has_no_id_left_in_misc_by_mistake(self):
        category = build.read_categories(ROOT / "scripts/data/collectable_categories.txt")[1]
        pools = defaultdict(set)
        for row in table():
            if len(row) == 3 and row[1] == "p" and row[0] in category:
                pools[category[row[0]]].add(row[2])
        self.assertEqual({c: p for c, p in pools.items() if "misc" in p and len(p) > 1}, {})


if __name__ == "__main__":
    unittest.main()
