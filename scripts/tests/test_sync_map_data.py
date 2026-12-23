"""sync_map_data refuses empty answers and writes atomically (audit 2026-12-23, etape 2)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import sync_map_data as sync  # noqa: E402


class SyncMapDataBounds(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name)
        (self.out / "data").mkdir()
        (self.out / "icons").mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def test_write_json_atomic_replaces_and_leaves_no_temp(self):
        target = self.out / "data" / "x.json"
        target.write_text('{"old": 1}', encoding="utf-8")
        sync.write_json_atomic(target, {"new": 2})
        self.assertEqual(json.loads(target.read_text(encoding="utf-8")), {"new": 2})
        self.assertEqual(list(target.parent.glob("*.tmp")), [])

    def test_write_json_atomic_failure_keeps_the_old_file(self):
        target = self.out / "data" / "x.json"
        target.write_text('{"old": 1}', encoding="utf-8")
        with self.assertRaises(TypeError):
            sync.write_json_atomic(target, {"bad": object()})
        self.assertEqual(target.read_text(encoding="utf-8"), '{"old": 1}')
        self.assertEqual(list(target.parent.glob("*.tmp")), [])

    def test_gamersky_empty_answer_refused_and_old_file_kept(self):
        target = self.out / "data" / "gamersky.json"
        target.write_text('{"markers": [1]}', encoding="utf-8")
        answers = iter([
            {"map": {"landmarkCatalogGroups": [], "gameMapAreas": []}},
            {"landmarks": []},
        ])
        with mock.patch.object(sync, "http_post_json", side_effect=lambda *a, **k: next(answers)):
            with self.assertRaises(RuntimeError):
                sync.sync_gamersky(self.out, dict(sync.DEFAULT_CAL))
        self.assertEqual(target.read_text(encoding="utf-8"), '{"markers": [1]}')

    def test_mapgenie_empty_locations_refused_and_old_files_kept(self):
        target = self.out / "data" / "mapgenie.json"
        target.write_text('{"markers": [1]}', encoding="utf-8")
        atlas = self.out / "icons" / "mapgenie_atlas.png"
        atlas.write_bytes(b"OLD")
        page = 'window.mapData = {"groups": [{"id": 1, "title": "G", "categories": []}]}'
        answers = iter([
            page.encode(),
            json.dumps({"g.x": {"x": 0, "y": 0, "width": 8, "height": 8}}).encode(),
            b"PNG",
            json.dumps({"regions": [], "locations": []}).encode(),
        ])
        with mock.patch.object(sync, "http_get", side_effect=lambda *a, **k: next(answers)):
            with self.assertRaises(RuntimeError):
                sync.sync_mapgenie(self.out, dict(sync.DEFAULT_CAL))
        self.assertEqual(target.read_text(encoding="utf-8"), '{"markers": [1]}')
        self.assertEqual(atlas.read_bytes(), b"OLD")


if __name__ == "__main__":
    unittest.main()
