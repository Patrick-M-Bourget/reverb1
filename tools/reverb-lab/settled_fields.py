"""Fingerprint the non-default Space and Size responses after delay glides settle."""

import argparse
import hashlib
from pathlib import Path

from lab import render
from spatial import Host
from spatial_matrix import static_cases


def settled(path):
    host = Host(path, "reverb1")
    for name, values, sr, route, _ in static_cases(False):
        if name in ("Room", "Chamber", "Plate") or name.startswith(("morph-", "size-")):
            plugin, _params = host.fresh(values)
            y = render(plugin, sr, route=route, lead=5)
            print(name, route, hashlib.sha256(y.tobytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    settled(parser.parse_args().plugin)
