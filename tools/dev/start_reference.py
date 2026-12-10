"""Start the configured LDPlayer instance and open the reference launcher."""
from __future__ import annotations

import argparse
import time

from env_common import adb, configuration, identity, run


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wait-seconds", type=int, default=120)
    args = parser.parse_args()
    if not 5 <= args.wait_seconds <= 120:
        parser.error("--wait-seconds must be 5..120")
    config = configuration()
    if adb(config, "get-state", check=False, timeout=5) != "device":
        run([config["Tools"]["LdConsole"], "launch", "--index", str(config["Android"]["InstanceIndex"])])
        print("Waiting for the configured emulator...", flush=True)
        deadline = time.monotonic() + args.wait_seconds
        while adb(config, "get-state", check=False, timeout=5) != "device":
            if time.monotonic() >= deadline:
                raise TimeoutError("Configured emulator is not online; inspect LDPlayer and adb devices")
            time.sleep(1)
    reference = identity(config)
    if reference["baseline_mismatches"]:
        raise RuntimeError(f"Reference mismatch: {reference['baseline_mismatches']}")
    print(adb(config, "shell", "am", "start", "-W", "-n", config["Android"]["LaunchComponent"]))
    print("Launcher opened; confirm the active core/OBB and visible game state before sampling.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
