"""Check a local build or an extracted littleseed release with the ADV-emu runner."""

import argparse
from pathlib import Path
import sys
import time


def wait_for(predicate, description, timeout=12):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if result := predicate():
            return result
        time.sleep(0.15)
    raise AssertionError(description)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("adv_emu", type=Path, help="ADV-emu checkout or extracted runner directory")
    parser.add_argument("--qemu", type=Path, help="Override the QEMU executable")
    parser.add_argument("--build-dir", type=Path, default=Path(__file__).resolve().parents[1] / "build",
                        help="Directory containing littleseed.bin and flash-profile/ (default: build/)")
    parser.add_argument("--screenshots", type=Path, help="Save native USB Serial/JTAG LCD frames in PPM format")
    parser.add_argument("--console", choices=("both", "uart0", "usb-serial-jtag"), default="both",
                        help="Run just one console path, or both (default: both)")
    parser.add_argument("--walkthrough", action="store_true", help="Also test the native USB Serial/JTAG Tab walkthrough")
    args = parser.parse_args()
    if args.console == "uart0":
        for option, value in (("--walkthrough", args.walkthrough), ("--screenshots", args.screenshots)):
            if value:
                parser.error(f"{option} requires --console both or --console usb-serial-jtag")
    if args.screenshots:
        args.screenshots.mkdir(parents=True, exist_ok=True)
    root = args.adv_emu.resolve()
    sys.path.insert(0, str(root))

    from server import qmp
    from server.flash import Profile, build_flash
    from server.run import Session

    qemu = args.qemu or root / "qemu-cardputer-linux-x86-64/bin/qemu-system-xtensa"
    build = args.build_dir
    profile = Profile.read(build / "flash-profile")
    app = (build / "littleseed.bin").read_bytes()
    full_flash = build_flash(app, "app", profile)
    assert build_flash(full_flash, "flash", None) == full_flash

    def native_key(directory, *codes):
        qmp.command(directory, "send-key", keys=[{"type": "qcode", "data": code} for code in codes], **{"hold-time": 1000})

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
        return pixels if editor_has_text(pixels) and row_has_text(pixels, 8, 8, 14) else None

    def prompt_cell(pixels):
        stride = 240 * 3
        return b"".join(pixels[y * stride + 8 * 3:y * stride + 14 * 3] for y in range(8, 16))

    def row_has_text(pixels, top, left=8, right=120):
        # Compare each scanline with its left margin. The panel's top border is black.
        for y in range(top, top + 8):
            start = y * 240 * 3
            if pixels[start + left * 3:start + right * 3] != pixels[start:start + 3] * (right - left):
                return True
        return False

    def paused_screen(pixels):
        # "Paused" replaces the longer bar and beat counter.
        return row_has_text(pixels, 126) and not row_has_text(pixels, 126, 48)

    def quiet_cursor(session):
        cursor = session.state()["audioCursor"]
        time.sleep(0.5)
        return cursor if session.state()["audioCursor"] == cursor else None

    def has_audio(state):
        return any(any(abs(sample - 128) > 8 for sample in bytes.fromhex(block))
                   for block in state["audio"])

    if args.walkthrough:
        tutorial = Session(str(qemu.resolve()), profile, "usb-serial-jtag", True)
        try:
            tutorial.start(full_flash, "flash")
            wait_for(lambda: tutorial.state()["bridgeDetected"], "No walkthrough bridge")
            wait_for(lambda: startup_screen(tutorial), "Missing walkthrough welcome panel")

            def tap(key):
                tutorial.monitor(lambda d: qmp.command(d, "send-key",
                                 keys=[{"type": "qcode", "data": key}], **{"hold-time": 400}))
                time.sleep(0.70)

            def hint():
                pixels = tutorial.monitor(lcd)
                stride = 240 * 3
                return pixels[59 * stride:67 * stride]

            tap("tab")
            wait_for(lambda: has_audio(tutorial.state(0)), "Tab did not start Acid Bloom")
            wait_for(lambda: not editor_has_text(tutorial.monitor(lcd)), "Demo did not clear the prompt")
            # The transient "Starting" text also reaches x=120. Wait until
            # the full lesson hint and the track list are both visible.
            def lesson_ready():
                pixels = tutorial.monitor(lcd)
                return row_has_text(pixels, 59, 165, 220) and row_has_text(pixels, 87, 8, 220)
            wait_for(lesson_ready, "Missing tutorial hint and track list")
            if args.screenshots:
                (args.screenshots / "walkthrough-first.ppm").write_bytes(b"P6\n240 135\n255\n" + tutorial.monitor(lcd))
            for lesson in ("mix", "undo", "rhythm"):
                before = hint()
                tap("tab")
                wait_for(lambda: editor_has_text(tutorial.monitor(lcd)), f"Tab did not copy {lesson}")
                tap("ret")
                wait_for(lambda: not editor_has_text(tutorial.monitor(lcd)) and hint() != before,
                         f"{lesson} did not confirm and advance")
            finished = hint()
            cursor = tutorial.state()["audioCursor"]
            tap("backspace")
            wait_for(lambda: hint() != finished and has_audio(tutorial.state(cursor)), "Leaving tutorial stopped the mix")
            state = tutorial.state()
            assert state["romBoots"] == 1 and state["guestAssertions"] == 0
            print("walkthrough: native Tab demo, copy/Enter lessons and exit verified without stopping playback")
        except Exception:
            print(tutorial.state()["serial"], file=sys.stderr)
            raise
        finally:
            tutorial.stop()

    for transport in ("usb-serial-jtag", "uart0"):
        if args.console != "both" and args.console != transport:
            continue
        native = transport == "usb-serial-jtag"
        session = Session(str(qemu.resolve()), profile, transport, native)
        try:
            session.start(full_flash if native else app, "flash" if native else "app")
            wait_for(lambda: session.state()["bridgeDetected"], "No firmware bridge")
            if native:
                prompt = wait_for(lambda: startup_screen(session), "No startup text on the LCD")
                session.monitor(lambda directory: native_key(directory, "ret"))
                wait_for(lambda: not editor_has_text(session.monitor(lcd)), "Enter did not clear the startup text")
            else:
                wait_for(lambda: session.state()["lcd"] == ["> littleseed start", "", ""],
                         "Missing UART0 startup prompt")
                session.input(b"littleseed start\n")
                wait_for(lambda: session.state()["lcd"] == [">", "", ""], "UART0 session did not open")

            session.input(b"kick1 808 techno1; kick2 sub house5\n")
            wait_for(lambda: has_audio(session.state(0)), "Kick produced no nonzero PCM")
            if native:
                wait_for(lambda: row_has_text(session.monitor(lcd), 86, 124, 240), "Second kick missing")
                active = session.monitor(lcd)
                assert len(set(prompt_cell(prompt))) > 1, "The native prompt was not drawn"
                assert prompt_cell(active) == prompt_cell(prompt), "Playback moved the native prompt"
            else:
                wait_for(lambda: session.state()["lcd"][0] == ">", "Playback moved the UART0 prompt")
            if native:
                session.input(b"mix\n")
                wait_for(lambda: row_has_text(session.monitor(lcd), 102, 24, 94), "Missing second send row")
                session.monitor(lambda directory: native_key(directory, "backspace"))
                wait_for(lambda: row_has_text(session.monitor(lcd), 86, 124, 240), "Backspace did not dismiss mix")
                # QEMU maps the physical Fn switch to Menu.
                session.monitor(lambda directory: native_key(directory, "menu", "spc"))
                wait_for(lambda: paused_screen(session.monitor(lcd)), "Paused status missing")
            else:
                session.input(b"pause\n")
                wait_for(lambda: session.state()["lcd"][2] == "Paused", "UART0 pause missing")
            paused = wait_for(lambda: quiet_cursor(session), f"{transport} did not pause playback")
            session.input(b"play\n")
            wait_for(lambda: has_audio(session.state(paused)), f"{transport} did not resume PCM")
            session.input(b"drone1 additive cosmic1\n")
            if native:
                wait_for(lambda: row_has_text(session.monitor(lcd), 96), "Drone missing from mixer")
            else:
                wait_for(lambda: any("DRONE " in row for row in session.state()["lcd"]),
                         "Drone status was not displayed")
                assert "1:k" in session.state()["lcd"][1], "The drone stopped the sequencer"
            session.input(b"drone1 stop\n")
            if native:
                session.monitor(lambda directory: native_key(directory, "f1"))
                wait_for(lambda: not row_has_text(session.monitor(lcd), 86), "G0 did not clear the mixer")
            else:
                session.input(b"stop\n")
                wait_for(lambda: session.state()["lcd"] == [">", "", ""], "UART0 stop missing")
            wait_for(lambda: quiet_cursor(session), f"{transport} did not stop playback")
            if native:
                # The native console writes the session to the emulated ESP32 NVS.
                # Wait for "Session saved" and "Loaded. Type play" beyond the
                # right edge of the shorter pending messages.
                session.input(b"save 1\n")
                wait_for(lambda: row_has_text(session.monitor(lcd), 46, 72, 90), "Save did not finish")
                session.input(b"preset empty\n")
                wait_for(lambda: row_has_text(session.monitor(lcd), 46, 87, 98), "Reset did not finish")
                session.input(b"load 1\n")
                wait_for(lambda: row_has_text(session.monitor(lcd), 46, 99, 110), "Load did not finish")
                cursor = session.state()["audioCursor"]
                session.input(b"play\n")
                wait_for(lambda: has_audio(session.state(cursor)), "Restored mix did not play")
                wait_for(lambda: row_has_text(session.monitor(lcd), 86, 124, 240), "Saved track missing")
                print("usb-serial-jtag: restored two tracks and PCM from NVS")
            session.input(b"preset acid\n")
            if native:
                wait_for(lambda: row_has_text(session.monitor(lcd), 96, 124, 240), "Acid bass missing")
            else:
                wait_for(lambda: "4:b" in session.state()["lcd"][1], "Acid pattern missing")
            session.input(b"lock 4 3 cutoff 24\n")
            if native:
                wait_for(lambda: row_has_text(session.monitor(lcd), 46, 87, 98), "Lock feedback missing")
            else:
                wait_for(lambda: session.state()["lcd"][2] == "Session updated", "Lock rejected")
            cursor = session.state()["audioCursor"]
            wait_for(lambda: has_audio(session.state(cursor)), "Edited preset did not produce PCM")
            session.input(b"study d2\n")
            if native:
                wait_for(lambda: row_has_text(session.monitor(lcd), 59), "Grain study did not load")
            else:
                wait_for(lambda: "136 BPM" in session.state()["lcd"][1], "Grain study did not load")
            session.input(b"map 5 position 4 81 30 70\n")
            cursor = session.state()["audioCursor"]
            wait_for(lambda: has_audio(session.state(cursor)), "No audio from edited study")
            if native:
                def snapshot(name, pixels):
                    if args.screenshots:
                        (args.screenshots / (name + ".ppm")).write_bytes(b"P6\n240 135\n255\n" + pixels)

                def view(name, visible):
                    def ready():
                        frame = session.monitor(lcd)
                        return frame if visible(frame) else None
                    wait_for(ready, name + " screen did not appear")
                    # The first match can occur halfway through an SPI transfer.
                    if args.screenshots:
                        time.sleep(0.3)
                        snapshot(name, wait_for(ready, name + " screen disappeared"))

                session.input(b"study a8\n")
                session.input(b"orbit\n")
                def lit(pixels, x, y):
                    offset = (240*y+x)*3
                    return pixels[offset:offset+3] != pixels[240*y*3:240*y*3+3]

                view("orbit", lambda p: row_has_text(p, 4, 126, 194) and
                     sum(lit(p, x, 60) for x in range(50, 73)) > 12 and row_has_text(p, 108, 126, 184))
                session.monitor(lambda directory: native_key(directory, "t"))
                view("timeline", lambda p: row_has_text(p, 4, 5, 35) and
                     any(all(lit(p, x, y) for y in range(19, 58)) for x in range(98, 101)))
                session.input(b"study\n")
                view("library", lambda p: row_has_text(p, 26, 6, 60) and
                     any(all(lit(p, x, y) for x in range(10, 230)) for y in range(18, 22)))
                session.monitor(lambda directory: native_key(directory, "ret"))
                def at_prompt(p):
                    return prompt_cell(p) == prompt_cell(prompt) and not editor_has_text(p)
                view("console", lambda p: at_prompt(p) and row_has_text(p, 72, 8, 95) and
                     row_has_text(p, 86, 8, 80) and not row_has_text(p, 115, 124, 220))
                session.input(b"help\n")
                view("help", lambda p: at_prompt(p) and row_has_text(p, 76, 124, 225) and
                     row_has_text(p, 115, 124, 225) and not row_has_text(p, 126))
                session.monitor(lambda directory: native_key(directory, "2"))
                view("example", lambda p: at_prompt(p) and row_has_text(p, 74, 8, 100) and
                     row_has_text(p, 89, 8, 180) and not row_has_text(p, 115, 124, 225))
                session.monitor(lambda directory: native_key(directory, "tab"))
                wait_for(lambda: editor_has_text(session.monitor(lcd)), "Tab did not copy the example")
                session.input(b"drone1 additive cosmic1\n")
                session.input(b"drone2 additive cosmic2\n")
                session.input(b"mix\n")
                view("mixer", lambda p: at_prompt(p) and row_has_text(p, 102, 24, 94) and row_has_text(p, 81, 105, 164))
                session.monitor(lambda directory: native_key(directory, "0"))
                view("drones", lambda p: at_prompt(p) and row_has_text(p, 72, 8, 104) and
                     row_has_text(p, 93, 8, 104) and not row_has_text(p, 81, 105, 164))
                def drone_state(pixels):
                    return b"".join(pixels[(y * 240 + 170) * 3:(y * 240 + 225) * 3]
                                    for y in range(102, 110))
                before_mute = drone_state(session.monitor(lcd))
                session.monitor(lambda directory: native_key(directory, "m"))
                view("mute", lambda p: at_prompt(p) and row_has_text(p, 102, 170, 225) and
                     drone_state(p) != before_mute)
                session.monitor(lambda directory: native_key(directory, "backspace"))
            for address in ("A1", "A2"):
                session.input(b"stop\n")
                wait_for(lambda: quiet_cursor(session), "Playback did not stop before the genre test")
                cursor = session.state()["audioCursor"]
                session.input(f"genre {address}\n".encode())
                wait_for(lambda: has_audio(session.state(cursor)), f"No audio from genre {address}")
                if native:
                    wait_for(lambda: row_has_text(session.monitor(lcd), 116, 124, 240),
                             f"Missing eighth channel in genre {address}")
                else:
                    wait_for(lambda: "138 BPM" in session.state()["lcd"][1], "Uplifting tempo missing")
            print(f"{transport}: both Uplifting variations produced PCM")
            session.input(b"chain cross b3 b4\n")
            if not native:
                wait_for(lambda: "172 BPM" in session.state()["lcd"][1], "Crossover chain did not load")
            cursor = session.state()["audioCursor"]
            wait_for(lambda: has_audio(session.state(cursor)), "Crossover produced no PCM")
            if not native:
                def reply(command, expected):
                    session.input((command + "\n").encode())
                    wait_for(lambda: session.state()["lcd"][2] == expected, f"{command}: expected {expected}")
                def gesture_state(expected):
                    session.input(b"gesture kick1\n")
                    time.sleep(0.10)
                    return session.state()["lcd"][2] == expected

                reply("preset empty", "Session cleared")
                reply("tempo 240; kick1 808 house1; pad1 sine house1", "Playing on beat 1")
                reply("kick1 level down 15", "Session updated")
                reply("undo", "Live edit undone")
                reply("pad1 voicing open", "Session updated")
                reply("pad1 tie on", "Session updated")
                reply("scene kick1 genre A1 ch1", "Queued for next bar")
                wait_for(lambda: "[QUEUED]" not in session.state()["lcd"][1], "Layer scene did not apply")
                reply("scene pad1 genre A1 ch8", "Queued for next bar")
                wait_for(lambda: "[QUEUED]" not in session.state()["lcd"][1], "Borrowed pad did not apply")
                reply("gesture kick1 rec 1", "Gesture records from next bar")
                wait_for(lambda: gesture_state("Gesture recording"), "Gesture never began recording")
                reply("kick1 level 55", "Session updated")
                wait_for(lambda: gesture_state("Gesture ready. Use gesture ... play"), "Gesture did not finish")
                reply("gesture kick1 play", "Gesture plays from next bar")
                wait_for(lambda: gesture_state("Gesture looping"), "Gesture did not loop")
                cursor = session.state()["audioCursor"]
                wait_for(lambda: has_audio(session.state(cursor)), "Live tools did not keep PCM flowing")
                print(f"{transport}: undo, pad voicing, pad tie, layer scene and recorded gesture commands verified")
            state = session.state()
            assert state["running"] and state["romBoots"] == 1 and state["guestAssertions"] == 0
            print(f"{transport}: fixed prompt, PCM, pause, resume, stop, Acid lock, study mapping and crossover PCM verified")
        except Exception:
            print(session.state()["serial"], file=sys.stderr)
            raise
        finally:
            session.stop()


if __name__ == "__main__":
    main()
