#!/usr/bin/env python3
"""Pure-Python checks for the versioned chest-mark registry (no host-sim)."""
from __future__ import annotations

import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(PLUGINS / "tools"))
import p4_chestmarks as cm  # noqa: E402


class ChestMarksTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = PLUGINS / "shared/data"
        cls.rows = cm.enumerate_chests(cls.data)
        cls.registry = cm.load_registry(cm.DEFAULT_REGISTRY)

    def test_current_index_counts(self):
        self.assertEqual(len(self.rows), 802)
        self.assertEqual(len({r["map_id"] for r in self.rows}), 83)
        by_point = {}
        for row in self.rows:
            point_key = f"{row['map_id']}:{row['floor']}:{row['point_id']}"
            by_point.setdefault(point_key, []).append(row)
        self.assertEqual(len(by_point), 801)
        multi = [(key, rows) for key, rows in by_point.items() if len(rows) > 1]
        self.assertEqual(len(multi), 1)
        key, pair = multi[0]
        self.assertEqual(key, "ma10a_f02:1:5532")
        self.assertEqual(sorted(row["entry_id"] for row in pair), [11862, 11863])
        self.assertEqual(sorted(row["state_key"] for row in pair),
                         ["ma10a_f02:1:5532", "ma10a_f02:1:5532#11863"])

    def test_registry_is_complete_and_slots_are_unique(self):
        records = cm.verify(cm.DEFAULT_REGISTRY, self.data)
        self.assertEqual(len(records), 802)
        self.assertEqual(len({r["slot"] for r in records}), 802)
        self.assertEqual(sorted(r["slot"] for r in records), list(range(802)))
        # Initial slot order must match the runtime's sorted key order, so no
        # pre-existing local configuration is remapped by adopting this table.
        ordered = sorted(self.rows, key=lambda r: (r["map_id"], r["floor"],
                                                   r["point_id"], r["entry_id"]))
        self.assertEqual([r["identity"] for r in records], [r["identity"] for r in ordered])

    def test_registry_refuses_unknown_and_inactive_keys(self):
        registry = copy.deepcopy(self.registry)
        registry["items"][0]["active"] = False
        with self.assertRaisesRegex(ValueError, "lacks current identities"):
            cm.build_records(registry, self.rows)
        registry = copy.deepcopy(self.registry)
        registry["items"] = [i for i in registry["items"] if i["identity"] != self.rows[0]["identity"]]
        with self.assertRaisesRegex(ValueError, "lacks current identities"):
            cm.build_records(registry, self.rows)

    def test_refresh_preserves_retired_and_allocates_new_without_reuse(self):
        old = {
            "schema": cm.REGISTRY_SCHEMA, "version": cm.VERSION, "capacity": cm.CAPACITY,
            "words": cm.WORDS, "next_slot": 3,
            "items": [
                {"identity": "a:1:2", "slot": 0, "state_key": "a:1:2", "active": True},
                {"identity": "retired:1:2", "slot": 2, "state_key": "retired:1:2", "active": True},
            ],
        }
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "registry.json"
            path.write_text(json.dumps(old), encoding="utf-8")
            # Only the first row is known; "a:1:2" must keep slot 0, new work
            # must avoid retired slot 2 and start at the old next_slot.
            saved = cm.enumerate_chests
            try:
                cm.enumerate_chests = lambda _data: [dict(self.rows[0], identity="a:1:2",
                                                           state_key="a:1:2")]
                registry = cm.refresh_registry(path, self.data)
                cm.enumerate_chests = lambda _data: [
                    dict(self.rows[0], identity="a:1:2", state_key="a:1:2"),
                    dict(self.rows[0], identity="new:1:2", state_key="new:1:2"),
                ]
                registry = cm.refresh_registry(path, self.data)
            finally:
                cm.enumerate_chests = saved
        by_id = {i["identity"]: i for i in registry["items"]}
        self.assertEqual(by_id["a:1:2"]["slot"], 0)
        self.assertFalse(by_id["retired:1:2"]["active"])
        self.assertEqual(by_id["retired:1:2"]["slot"], 2)
        self.assertEqual(by_id["new:1:2"]["slot"], 3)
        self.assertEqual(registry["next_slot"], 4)

    def test_capacity_failure_is_explicit(self):
        registry = {
            "schema": cm.REGISTRY_SCHEMA, "version": cm.VERSION, "capacity": cm.CAPACITY,
            "words": cm.WORDS, "next_slot": cm.CAPACITY,
            "items": [{"identity": "retired", "slot": 0, "active": False}],
        }
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "registry.json"
            path.write_text(json.dumps(registry), encoding="utf-8")
            saved = cm.enumerate_chests
            try:
                cm.enumerate_chests = lambda _data: [dict(self.rows[0], identity="brand-new",
                                                           state_key="brand-new")]
                with self.assertRaisesRegex(ValueError, "capacity exhausted"):
                    cm.refresh_registry(path, self.data)
            finally:
                cm.enumerate_chests = saved

    def test_binary_round_trip_and_crc_failure(self):
        blob = cm.pack_table(cm.verify(cm.DEFAULT_REGISTRY, self.data))
        parsed = cm.parse_table(blob)
        self.assertEqual(len(parsed), 802)
        corrupted = bytearray(blob)
        corrupted[cm.HEADER_SIZE + 2] ^= 0x40
        with self.assertRaisesRegex(ValueError, "CRC mismatch"):
            cm.parse_table(bytes(corrupted))
        short = bytearray(blob[:-1])
        with self.assertRaisesRegex(ValueError, "length mismatch"):
            cm.parse_table(bytes(short))


if __name__ == "__main__":
    unittest.main(verbosity=2)
