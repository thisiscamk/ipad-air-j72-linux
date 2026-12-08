#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only

import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from one_shot_state import StateError, append_evidence, consume_once, verify_artifacts


class OneShotStateTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)

    def tearDown(self) -> None:
        self.temporary.cleanup()

    def test_exact_artifact_passes_and_changed_artifact_fails(self) -> None:
        artifact = self.root / "payload.test"
        artifact.write_bytes(b"redistributable fixture")
        expected = hashlib.sha256(artifact.read_bytes()).hexdigest()
        verify_artifacts({artifact: expected})
        artifact.write_bytes(b"changed")
        with self.assertRaisesRegex(StateError, "digest mismatch"):
            verify_artifacts({artifact: expected})

    def test_attempt_can_be_consumed_only_once(self) -> None:
        marker = self.root / "state" / "used.json"
        consume_once(marker, "public-test-identity")
        self.assertEqual(json.loads(marker.read_text())["identity"], "public-test-identity")
        with self.assertRaisesRegex(StateError, "already consumed"):
            consume_once(marker, "public-test-identity")

    def test_evidence_is_append_only_json_lines(self) -> None:
        journal = self.root / "state" / "journal.jsonl"
        append_evidence(journal, {"event": "before", "sequence": 1})
        append_evidence(journal, {"event": "after", "sequence": 2})
        records = [json.loads(line) for line in journal.read_text().splitlines()]
        self.assertEqual([record["event"] for record in records], ["before", "after"])


if __name__ == "__main__":
    unittest.main()
