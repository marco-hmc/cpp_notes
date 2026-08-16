#!/usr/bin/env python3
"""
clang_tidy_fix.py

Recursively run clang-tidy on source files and optionally apply fixes.

Default behaviour replaces NULL with nullptr using the `modernize-use-nullptr`
check (when --checks not provided). The script runs clang-tidy per-file (so it
works with compile_commands.json per-file lookup). It supports:
 - --paths <paths...> : files or directories to scan (positional)
 - --checks <checks>  : clang-tidy checks string (default: modernize-use-nullptr)
 - --apply            : actually apply fixes (pass -fix to clang-tidy)
 - --dry-run          : don't apply fixes, only show clang-tidy output (default)
 - -p / --build-path  : value for clang-tidy -p (compile database directory)
 - --exts             : file extensions to include (default: .c,.cpp,.cc,.cxx,.h,.hpp)
 - --jobs             : parallel jobs (default 1)

Notes:
 - clang-tidy must be on PATH.
 - compile_commands.json should be present (or pass -p) for correct results.
 - This script shells out to clang-tidy; it's a thin orchestrator for batch fixes.

Example:
  # dry-run on current tree
  python3 scripts/clang_tidy_fix.py .

  # apply fixes for nullptr replacement
  python3 scripts/clang_tidy_fix.py src/ --apply

  # run with explicit build path
  python3 scripts/clang_tidy_fix.py app/src --apply -p build

"""

from __future__ import annotations
import json
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from typing import List, Tuple
import sys

DEFAULT_CHECKS = "modernize-use-nullptr"
DEFAULT_EXTS = (".c", ".cpp", ".cc", ".cxx", ".c++", ".h", ".hpp", ".hh")


def find_files(paths: List[Path], exts: Tuple[str, ...]) -> List[Path]:
    files: List[Path] = []
    for p in paths:
        if p.is_file():
            if p.suffix.lower() in exts:
                files.append(p)
        elif p.is_dir():
            for fp in p.rglob("*"):
                if fp.is_file() and fp.suffix.lower() in exts:
                    files.append(fp)
    # sort for deterministic order
    files.sort()
    return files


def run_clang_tidy_on_file(
    path: Path,
    checks: str,
    apply: bool,
    build_path: str | None,
    extra_checks_args: List[str],
) -> Tuple[Path, int, str]:
    """Run clang-tidy on a single file. Returns (path, exitcode, combined_output).

    If apply is True, adds -fix to command to apply fixes in place.
    """
    cmd = ["clang-tidy", str(path), f"-checks={checks}"]
    if apply:
        cmd.append("-fix")
    if build_path:
        cmd.extend(["-p", build_path])
    # Add -- to separate compiler args; allow user to pass additional compile flags
    if extra_checks_args:
        cmd.append("--")
        cmd.extend(extra_checks_args)

    try:
        proc = subprocess.run(cmd, capture_output=True, text=True)
        out = proc.stdout + proc.stderr
        return path, proc.returncode, out
    except FileNotFoundError:
        return path, -1, "clang-tidy not found on PATH"
    except Exception as e:
        return path, -2, f"Exception running clang-tidy: {e}"


def load_config(config_path: Path):
    """Load configuration from a JSON file.

    Expected keys (all optional, defaults used when missing):
      - paths: list of file or directory paths to scan (required)
      - checks: clang-tidy checks string (default: modernize-use-nullptr)
      - apply: bool, whether to apply fixes (default: false)
      - dry_run: bool, if true do not apply fixes (default: true)
      - build_path: path to build dir containing compile_commands.json (optional)
      - exts: list of file extensions to include (e.g. [".cpp", ".h"]) (default common)
      - jobs: number of parallel jobs (default: 1)
      - extra_cflags: list of extra flags passed after -- to clang-tidy
    """
    if not config_path.exists():
        print(f"Config file not found: {config_path}", file=sys.stderr)
        return None
    try:
        with config_path.open("r", encoding="utf-8") as f:
            cfg = json.load(f)
    except Exception as e:
        print(f"Failed to read config {config_path}: {e}", file=sys.stderr)
        return None

    # normalize and provide defaults
    cfg_parsed = {}
    # required: paths
    paths = cfg.get("paths")
    if not paths:
        print(
            'Config must contain "paths" (list of files/dirs to scan)', file=sys.stderr
        )
        return None
    cfg_parsed["paths"] = [str(Path(p)) for p in paths]
    # checks may be a string or a list in the config; normalize to a string for clang-tidy
    checks_raw = cfg.get("checks", DEFAULT_CHECKS)
    if isinstance(checks_raw, list):
        cfg_parsed["checks"] = ",".join(str(x) for x in checks_raw)
    else:
        cfg_parsed["checks"] = str(checks_raw)
    cfg_parsed["apply"] = bool(cfg.get("apply", False))
    cfg_parsed["build_path"] = cfg.get("build_path")
    cfg_parsed["exts"] = tuple(cfg.get("exts", list(DEFAULT_EXTS)))
    cfg_parsed["jobs"] = int(cfg.get("jobs", 1))
    cfg_parsed["extra_cflags"] = cfg.get("extra_cflags", []) or []
    return cfg_parsed


def main():
    # load configuration from scripts/config.json (no CLI args)
    config_path = Path(__file__).parent / "config.json"
    cfg = load_config(config_path)
    if cfg is None:
        print("Aborting due to invalid or missing config.json.", file=sys.stderr)
        return 1

    # take values from config
    checks = cfg["checks"]
    apply = cfg["apply"]
    build_path = cfg["build_path"]
    exts = cfg["exts"]
    paths = [Path(p) for p in cfg["paths"]]
    jobs = cfg["jobs"]
    extra_cflags = cfg["extra_cflags"]

    # apply == True means make changes; False means dry-run

    files = find_files(paths, exts)

    if not files:
        print("No files found to process.", file=sys.stderr)
        return 1

    print(f"Found {len(files)} file(s) to process")
    # if build_path not provided, try to detect compile_commands.json in current or parent dirs
    if not build_path:
        cur = Path.cwd()
        for d in [cur] + list(cur.parents):
            if (d / "compile_commands.json").exists():
                build_path = str(d)
                break

    if build_path:
        print(f"Using build path: {build_path}")
    else:
        print(
            "No compile_commands.json detected; clang-tidy may fail to find compile flags. You can pass -p / --build-path"
        )

    # ensure clang-tidy exists
    if shutil.which("clang-tidy") is None:
        print(
            "Error: clang-tidy not found on PATH. Install clang-tidy or ensure it is available.",
            file=sys.stderr,
        )
        return 2

    total_ok = 0
    total_err = 0
    total_changed = 0

    # run serial or parallel
    if jobs <= 1:
        for f in files:
            path, code, out = run_clang_tidy_on_file(
                f, checks, apply, build_path, extra_cflags or []
            )
            print(f"---- {path} (exit {code}) ----")
            print(out)
            if code == 0:
                total_ok += 1
                # heuristics: if apply and clang-tidy printed "fixed" or returned 0, count as changed? We inspect output.
                if (
                    apply
                    and "fixed." in out
                    or "applying fixes" in out
                    or "warning:" in out
                ):
                    total_changed += 1
            else:
                total_err += 1
    else:
        with ThreadPoolExecutor(max_workers=jobs) as ex:
            futures = [
                ex.submit(
                    run_clang_tidy_on_file,
                    f,
                    checks,
                    apply,
                    build_path,
                    extra_cflags or [],
                )
                for f in files
            ]
            for fut in as_completed(futures):
                path, code, out = fut.result()
                print(f"---- {path} (exit {code}) ----")
                print(out)
                if code == 0:
                    total_ok += 1
                    if (
                        apply
                        and "fixed." in out
                        or "applying fixes" in out
                        or "warning:" in out
                    ):
                        total_changed += 1
                else:
                    total_err += 1

    print("Summary:")
    print(f"  files processed: {len(files)}")
    print(f"  succeeded: {total_ok}")
    print(f"  failed: {total_err}")
    if apply:
        print(f"  (attempted to apply fixes)")
        print(f"  heuristically modified: {total_changed}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
