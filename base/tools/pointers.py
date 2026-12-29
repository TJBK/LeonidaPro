#!/usr/bin/env python3
"""Write down some of the function pointers in a game version's data, by which the loader recognizes it.

The compiler places the functions anew for every version, so the pointers to them change too. They can also be
read where the code is hidden.

Usage: pointers.py eboot.bin --out base/offsets/pointers/01.003.001.json
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from eboot import Eboot

COUNT = 256


def spread(pointers: dict[int, int], count: int) -> dict[int, int]:
    """Some of them, to functions all over the code: a change moves only the functions behind it."""
    by_target = {target: place for place, target in sorted(pointers.items(), reverse=True)}
    targets = sorted(by_target)
    if len(targets) < count:
        raise ValueError(f"has only {len(targets)} function pointers")
    chosen = (targets[i * (len(targets) - 1) // (count - 1)] for i in range(count))
    return dict(sorted((by_target[target], target) for target in chosen))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("eboot", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        chosen = spread(Eboot(args.eboot).function_pointers(), COUNT)
    except ValueError as error:
        sys.exit(f"error: {args.eboot}: {error}")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    table = {f"{place:#x}": f"{target:#x}" for place, target in chosen.items()}
    args.out.write_text(json.dumps(table, indent=2) + "\n")


if __name__ == "__main__":
    main()
