#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Portable fail-closed state helpers for a single handoff attempt."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
from typing import Mapping


class StateError(RuntimeError):
    """Raised when an invariant prevents the handoff."""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def verify_artifacts(expected: Mapping[Path, str]) -> None:
    """Fail unless every regular file has its exact expected SHA-256."""
    for path, wanted in expected.items():
        if len(wanted) != 64 or any(c not in "0123456789abcdef" for c in wanted):
            raise StateError(f"invalid expected digest for {path.name}")
        if not path.is_file() or path.is_symlink():
            raise StateError(f"artifact is not a regular file: {path.name}")
        actual = sha256_file(path)
        if actual != wanted:
            raise StateError(f"artifact digest mismatch: {path.name}")


def _sync_directory(path: Path) -> None:
    descriptor = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def consume_once(marker: Path, identity: str) -> None:
    """Create and sync a one-shot marker, failing if it already exists."""
    marker.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    payload = (json.dumps({"identity": identity}, sort_keys=True) + "\n").encode()
    try:
        descriptor = os.open(
            marker,
            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
            0o600,
        )
    except FileExistsError as error:
        raise StateError("attempt already consumed") from error
    try:
        written = os.write(descriptor, payload)
        if written != len(payload):
            raise StateError("short one-shot marker write")
        os.fsync(descriptor)
    finally:
        os.close(descriptor)
    _sync_directory(marker.parent)


def append_evidence(journal: Path, record: Mapping[str, object]) -> None:
    """Append and sync one bounded JSON record without rewriting history."""
    journal.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    payload = (json.dumps(dict(record), sort_keys=True, separators=(",", ":")) + "\n").encode()
    descriptor = os.open(
        journal,
        os.O_WRONLY | os.O_CREAT | os.O_APPEND | os.O_NOFOLLOW,
        0o600,
    )
    try:
        written = os.write(descriptor, payload)
        if written != len(payload):
            raise StateError("short evidence write")
        os.fsync(descriptor)
    finally:
        os.close(descriptor)
    _sync_directory(journal.parent)
