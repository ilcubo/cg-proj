#!/usr/bin/env python3
"""Run clang-tidy on the files pre-commit passes in (staged files, or all with --all-files).

Used by the `clang-tidy-staged` hook in .pre-commit-config.yaml, which installs the pinned
clang-tidy wheel into the hook's virtualenv. Pure standard library, works on Windows and Linux.

- The compilation database is `compile_commands.json` at the repo root (the `make lsp` symlink),
  else `build/debug/compile_commands.json`. Without one the hook is skipped (exit 0): CI lints.
- A header is not linted on its own: the translation units in the database that include it are
  linted instead, and HeaderFilterRegex in .clang-tidy reports the header's diagnostics.
- Translation units are linted in parallel (one clang-tidy per file); the hook is serial so
  each file is linted once. Exit code is non-zero if any clang-tidy run fails (any finding,
  as WarningsAsErrors is '*').
"""

from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HEADER_SUFFIXES = {".hpp", ".h"}
SOURCE_SUFFIXES = {".cpp"}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)


def repo_root() -> Path:
    out = subprocess.run(
        ["git", "rev-parse", "--show-toplevel"], capture_output=True, text=True, check=True
    )
    return Path(out.stdout.strip())


def find_compile_db(root: Path) -> Path | None:
    for candidate in (root / "compile_commands.json", root / "build" / "debug" / "compile_commands.json"):
        if candidate.is_file():  # follows the `make lsp` symlink; a dangling one is skipped
            return candidate
    return None


def norm(path: Path) -> str:
    return os.path.normcase(str(path.resolve()))


def database_sources(db_path: Path, root: Path) -> dict[str, Path]:
    """Repo-owned translation units in the database (no fetched or generated sources)."""
    with db_path.open(encoding="utf-8") as f:
        entries = json.load(f)
    sources: dict[str, Path] = {}
    for entry in entries:
        file = Path(entry["file"])
        if not file.is_absolute():
            file = Path(entry["directory"]) / file
        try:
            rel = file.resolve().relative_to(root.resolve())
        except ValueError:
            continue  # outside the repo
        if rel.parts and rel.parts[0] in ("build", "_deps"):
            continue
        sources[norm(file)] = file.resolve()
    return sources


def includers(header: Path, sources: dict[str, Path]) -> list[Path]:
    """Translation units that #include the header (matched on the include path's suffix)."""
    name = header.name
    rel_parts = header.parts
    found = []
    for tu in sources.values():
        try:
            text = tu.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for inc in INCLUDE_RE.findall(text):
            inc_parts = Path(inc).parts
            if inc_parts and inc_parts[-1] == name and rel_parts[-len(inc_parts):] == inc_parts:
                found.append(tu)
                break
    return found


def main(argv: list[str]) -> int:
    root = repo_root()
    db = find_compile_db(root)
    if db is None:
        print("clang-tidy skipped: run 'make configure' first (CI still lints)")
        return 0

    clang_tidy = shutil.which("clang-tidy")
    if clang_tidy is None:
        print("clang-tidy-staged: clang-tidy not found on PATH", file=sys.stderr)
        return 1

    sources = database_sources(db, root)
    targets: dict[str, Path] = {}
    for arg in argv:
        path = (root / arg).resolve() if not Path(arg).is_absolute() else Path(arg).resolve()
        if path.suffix in SOURCE_SUFFIXES:
            targets[norm(path)] = path
        elif path.suffix in HEADER_SUFFIXES:
            try:
                rel = path.relative_to(root.resolve())
            except ValueError:
                print(f"clang-tidy-staged: warning: {arg} is outside the repo, not checked")
                continue
            tus = includers(rel, sources)
            if not tus:
                print(
                    f"clang-tidy-staged: warning: {rel.as_posix()} is not included by any "
                    "translation unit in compile_commands.json, so it is not checked "
                    "(re-run 'make configure' if it is new)"
                )
            for tu in tus:
                targets[norm(tu)] = tu

    if not targets:
        return 0
    base = [clang_tidy, "-p", str(db.parent), "--quiet", "--warnings-as-errors=*"]

    def run(tu: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run(base + [str(tu)], capture_output=True, text=True, check=False)

    status = 0
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 1) as pool:
        for result in pool.map(run, sorted(targets.values())):
            sys.stdout.write(result.stdout)
            sys.stderr.write(result.stderr if result.returncode != 0 else "")
            if result.returncode != 0:
                status = 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
