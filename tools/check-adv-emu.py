"""Smoke-test the built littleseed firmware with the ADV-emu v0.5.2 local runner."""

import argparse
from pathlib import Path
import sys
import time


def wait_for(predicate, description, timeout=12):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if result := predicate():
            return result
        time.sleep(0.05)
    raise AssertionError(description)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("adv_emu", type=Path, help="Extracted ADV-emu v0.5.2 directory")
    parser.add_argument("--qemu", type=Path, help="Override the QEMU executable")
    args = parser.parse_args()
    root = args.adv_emu.resolve()
    sys.path.insert(0, str(root))

    from server import qmp
    from server.flash import Profile, build_flash
    from server.run import Session

    qemu = args.qemu or root / "qemu-cardputer-linux-x86-64/bin/qemu-system-xtensa"
    build = Path(__file__).resolve().parents[1] / "build"
    profile = Profile.read(build / "flash-profile")
    app = (build / "littleseed.bin").read_bytes()
    full_flash = build_flash(app, "app", profile)
    assert build_flash(full_flash, "flash", None) == full_flash

    def native_key(directory, code):
        qmp.command(directory, "send-key", keys=[{"type": "qcode", "data": code}], **{"hold-time": 150})

    def lcd(directory):
        frame = directory / "smoke.ppm"
        qmp.command(directory, "screendump", filename=str(frame), format="ppm")
        return frame.read_bytes().split(b"\n", 3)[3]

    def editor_has_text(pixels):
        stride = 240 * 3
        return any(b"\xff\xff\xff" in pixels[y * stride + 20 * 3:(y + 1) * stride]
                   for y in range(8, 16))

    def startup_screen(session):
        pixels = session.monitor(lcd)
        return pixels if editor_has_text(pixels) else None

    def prompt_cell(pixels):
        stride = 240 * 3
        return b"".join(pixels[y * stride + 8 * 3:y * stride + 14 * 3] for y in range(8, 16))

    def has_audio(state):
        return any(any(abs(sample - 128) > 8 for sample in bytes.fromhex(block))
                   for block in state["audio"])

    for native in (True, False):
        transport = "usb-serial-jtag" if native else "uart0"
        session = Session(str(qemu.resolve()), profile, transport, native)
        try:
            session.start(full_flash if native else app, "flash" if native else "app")
            wait_for(lambda: session.state()["bridgeDetected"], "No firmware bridge")
            if native:
                prompt = wait_for(lambda: startup_screen(session), "No startup text on the LCD")
                session.monitor(lambda directory: native_key(directory, "ret"))
                wait_for(lambda: not editor_has_text(session.monitor(lcd)), "Enter did not clear the startup text")
                session.input(b"littleseed start\n")
                time.sleep(0.25)
            else:
                wait_for(lambda: session.state()["lcd"] == ["> littleseed start", "", ""],
                         "Missing UART0 startup prompt")
                session.input(b"littleseed start\n")
                wait_for(lambda: session.state()["lcd"] == [">", "", ""], "UART0 session did not open")

            session.input(b"kick1 808 techno1; kick2 sub house5\n")
            wait_for(lambda: has_audio(session.state(0)), "Kick produced no nonzero PCM")
            if native:
                active = session.monitor(lcd)
                assert len(set(prompt_cell(prompt))) > 1, "The native prompt was not drawn"
                assert prompt_cell(active) == prompt_cell(prompt), "Playback moved the native prompt"
            else:
                wait_for(lambda: session.state()["lcd"][0] == ">", "Playback moved the UART0 prompt")
            session.input(b"drone1 additive cosmic1\n")
            if not native:
                wait_for(lambda: any("DRONE " in row for row in session.state()["lcd"]),
                         "Drone status was not displayed")
                assert "1:k" in session.state()["lcd"][1], "The drone stopped the sequencer"
            session.input(b"drone1 stop\n")
            if native:
                session.monitor(lambda directory: native_key(directory, "f1"))
            else:
                session.input(b"stop\n")
            time.sleep(0.75)
            count = session.state()["audioCursor"]
            time.sleep(0.25)
            state = session.state()
            assert state["audioCursor"] == count, f"{transport} did not stop playback"
            assert state["running"] and state["romBoots"] == 1 and state["guestAssertions"] == 0
            print(f"{transport}: fixed prompt, PCM and stop verified")
        except Exception:
            print(session.state()["serial"], file=sys.stderr)
            raise
        finally:
            session.stop()


if __name__ == "__main__":
    main()
