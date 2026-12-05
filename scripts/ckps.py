"""Reader for CK-MPM binary particle snapshots (.ckps, format version 2)."""

from __future__ import annotations

import os
import struct
from pathlib import Path
from typing import Any

import numpy as np

HEADER_FORMAT = "<8sQQdIIIIdd"
HEADER_SIZE = 64
MAGIC_PREFIX = b"CKPS\x00\x00\x00"
FORMAT_VERSION = 2
BYTES_PER_PARTICLE = (3 + 3 + 9 + 9) * 8
KERNEL_NAMES = {0: "q", 1: "ck"}


def load(path: str | os.PathLike[str]) -> dict[str, Any]:
    """Load a format-v2 .ckps snapshot into a dictionary of metadata and float64 NumPy arrays."""
    file_path = Path(path)
    try:
        file_size = file_path.stat().st_size
    except OSError as exc:
        raise ValueError(f"{file_path}: cannot open ({exc})") from exc

    with open(file_path, "rb") as f:
        header = f.read(HEADER_SIZE)
        if not header.startswith(MAGIC_PREFIX[: min(len(header), 7)]):
            raise ValueError(f"{file_path}: not a CKPS snapshot (bad magic)")
        if len(header) < HEADER_SIZE:
            raise ValueError(
                f"{file_path}: truncated (header is {len(header)} of {HEADER_SIZE} bytes)"
            )

        magic, count, step, time, kernel_id, cells, ppc, _reserved, domain, dt = (
            struct.unpack(HEADER_FORMAT, header)
        )
        version = magic[7]
        if version != FORMAT_VERSION:
            raise ValueError(
                f"{file_path}: snapshot format version {version}, "
                f"this reader reads version {FORMAT_VERSION}"
            )
        if kernel_id not in KERNEL_NAMES:
            raise ValueError(f"{file_path}: unknown kernel value {kernel_id}")

        payload = file_size - HEADER_SIZE
        expected_payload = count * BYTES_PER_PARTICLE
        if payload < expected_payload:
            raise ValueError(
                f"{file_path}: truncated ({payload} bytes of payload, "
                f"{count} particles need {expected_payload})"
            )
        if payload != expected_payload:
            raise ValueError(
                f"{file_path}: size mismatch ({payload} bytes of payload for {count} particles)"
            )

        data = np.fromfile(f, dtype="<f8", count=24 * count)

    if data.size != 24 * count:
        raise ValueError(f"{file_path}: truncated (read failed)")

    n = int(count)
    x = np.array(data[0 : 3 * n].reshape(n, 3), dtype=np.float64, copy=True)
    v = np.array(data[3 * n : 6 * n].reshape(n, 3), dtype=np.float64, copy=True)
    # Matrices are column-major on disk; transpose each 3x3 to row-major.
    F = np.array(
        data[6 * n : 15 * n].reshape(n, 3, 3).transpose(0, 2, 1),
        dtype=np.float64,
        copy=True,
    )
    C = np.array(
        data[15 * n : 24 * n].reshape(n, 3, 3).transpose(0, 2, 1),
        dtype=np.float64,
        copy=True,
    )

    return {
        "x": x,
        "v": v,
        "F": F,
        "C": C,
        "step": int(step),
        "time": float(time),
        "kernel": KERNEL_NAMES[kernel_id],
        "cells": int(cells),
        "ppc": int(ppc),
        "domain": float(domain),
        "dt": float(dt),
    }
