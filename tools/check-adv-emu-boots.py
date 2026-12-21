"""Repeat disposable ADV-emu USB cold boots; never accept a second ROM banner."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    parser.add_argument("qemu", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("--trials", type=int, default=10, help="Fresh QEMU processes per condition")
    parser.add_argument("--observe", type=float, default=4, help="Seconds after bridge detection")
    args = parser.parse_args()
    if args.trials < 1 or not 0 < args.observe < 60:
        parser.error("need at least one trial and a window between zero and 60 seconds")
    sys.path.insert(0, str(args.runner.resolve()))
    from server.flash import Profile, build_flash
    from server.run import Session

    if not hasattr(os, "sched_setaffinity"):
        parser.error("the same-CPU load comparison needs Linux CPU affinity")
    cpu = min(os.sched_getaffinity(0))
    os.sched_setaffinity(0, {cpu})
    app = (args.build / "littleseed.bin").read_bytes()
    profile = Profile.read(args.build / "flash-profile")
    flash = build_flash(app, "app", profile)
    print(json.dumps({"image_sha256": hashlib.sha256(app).hexdigest(), "cpu": cpu,
                      "observe_after_bridge_s": args.observe, "trials_per_condition": args.trials}), flush=True)
    failed = False
    for condition in ("serial", "contended"):
        load = None
        counts = Counter()
        try:
            if condition == "contended":
                load = subprocess.Popen([sys.executable, "-c", "while True: pass"])
                time.sleep(0.25)
                if load.poll() is not None:
                    raise RuntimeError("The competing CPU worker exited before the measurements")
            for number in range(1, args.trials + 1):
                session = Session(str(args.qemu.resolve()), profile, "usb-serial-jtag", True)
                try:
                    session.start(flash, "flash")
                    start = time.monotonic()
                    bridge_at = None
                    while True:
                        state = session.state()
                        now = time.monotonic()
                        if state["bridgeDetected"] and bridge_at is None:
                            bridge_at = now
                        if (not state["running"] or state["romBoots"] > 1 or state["guestAssertions"]
                            or (bridge_at is not None and now - bridge_at >= args.observe)
                            or (bridge_at is None and now - start >= 15)):
                            break
                        time.sleep(0.05)
                    ok = state["running"] and state["bridgeDetected"] and state["romBoots"] == 1 and not state["guestAssertions"]
                    failed |= not ok
                    counts["valid"] += ok
                    counts["multiple_rom_boots"] += state["romBoots"] > 1
                    counts["guest_assertions"] += bool(state["guestAssertions"])
                    counts["no_bridge"] += not state["bridgeDetected"]
                    print(json.dumps({"condition": condition, "trial": number, "valid": ok,
                                      "rom_boots": state["romBoots"], "assertions": state["guestAssertions"],
                                      "bridge": state["bridgeDetected"], "elapsed_s": round(now-start, 3)}), flush=True)
                    if not ok:
                        print(state["serial"], file=sys.stderr, flush=True)
                finally:
                    session.stop()
        finally:
            if load is not None:
                load.terminate()
                load.wait(timeout=5)
        print(json.dumps({"condition": condition, "counts": counts}), flush=True)
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
