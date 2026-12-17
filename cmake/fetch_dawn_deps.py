#!/usr/bin/env python3
# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""Download the source dependencies of Dawn that this build actually needs.

Dawn pins each of its dependencies to a commit in its DEPS file and ships
tools/fetch_dawn_dependencies.py to download them without Google's depot_tools.
That script always fetches a fixed list of 17 repositories, including the
DirectX shader compiler, protobuf and test frameworks, whichever GPU APIs are
enabled.

This wrapper runs the same code (so the commits still come from Dawn's own
DEPS file) with the shorter list given on the command line, and then checks
that every requested dependency really arrived, which Dawn's script does not.
"""

import argparse
import importlib.util
import subprocess
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dawn-dir", required=True, help="Dawn source checkout")
    parser.add_argument("--git", default="git", help="git executable")
    parser.add_argument("dependencies", nargs="+",
                        help="paths as they appear in Dawn's DEPS file, e.g. third_party/abseil-cpp")
    options = parser.parse_args()

    dawn_dir = Path(options.dawn_dir).resolve()
    script = dawn_dir / "tools" / "fetch_dawn_dependencies.py"
    if not script.is_file():
        print(f"error: {script} not found; is --dawn-dir a Dawn checkout?", file=sys.stderr)
        return 1

    spec = importlib.util.spec_from_file_location("fetch_dawn_dependencies", script)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    if not hasattr(module, "process_dir"):
        print("error: Dawn's fetch_dawn_dependencies.py no longer has process_dir(); "
              "cmake/fetch_dawn_deps.py must be adapted to this Dawn version.", file=sys.stderr)
        return 1

    # The attributes Dawn's script reads from its parsed command line.
    dawn_args = argparse.Namespace(directory=str(dawn_dir), git=options.git, shallow=True,
                                   use_test_deps=False, fetch_agility_sdk=False)
    module.process_dir(dawn_args, dawn_dir, options.dependencies)

    # Dawn's script ignores unknown names and failed git commands. Verify the result.
    missing = []
    for dependency in options.dependencies:
        path = dawn_dir / dependency
        head = subprocess.run([options.git, "-C", str(path), "rev-parse", "--verify", "HEAD"],
                              capture_output=True, text=True)
        toplevel = subprocess.run([options.git, "-C", str(path), "rev-parse", "--show-toplevel"],
                                  capture_output=True, text=True)
        is_own_checkout = (toplevel.returncode == 0
                           and Path(toplevel.stdout.strip()).resolve() == path.resolve())
        if head.returncode != 0 or not is_own_checkout or not any(
                child.name != ".git" for child in path.iterdir()):
            missing.append(dependency)
    if missing:
        print("error: these Dawn dependencies could not be downloaded: " + ", ".join(missing),
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
