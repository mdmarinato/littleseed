#!/usr/bin/env python3
"""Reproducible native sampler workload; host render timings, not device audio timing."""
import argparse
from pathlib import Path
import subprocess
import tempfile

TOOL = Path(__file__).resolve().parents[1] / "build/take-shell"
ACCEPTED = {"Preset playing", "Session updated", "Stopped", "Playing on beat 1",
            "Queued for next beat", "Queued for next bar", "Drone started", "take"}


def run(root, commands):
    result = subprocess.run([TOOL, root, *commands], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    for line in result.stdout.splitlines():
        if line.startswith("owner: ") and line[7:] not in ACCEPTED:
            raise RuntimeError(f"Unexpected owner result: {line}\n{result.stdout}")
    return result.stdout


def commands(blocks, edited=True):
    sequence = []

    def command(text):
        sequence.extend((text, "drain"))

    command("sample load 1")
    command("vol 30")
    command("clip soft")
    command("tempo 240")
    for i in range(1, 9):
        command(f"pad{i} pulse house2")
    command("drone1 additive cosmic1 voices 6 space 100 bloom 100 journey 1")
    command("drone2 additive cosmic2 voices 6 space 100 bloom 100 journey 1")
    command("bus verb 75")
    sequence.append("render 23000")  # let the structural edits reach their bar
    for i in range(1, 9):
        command(f"patch {i} osc {6 if i % 2 else 7}")
        command(f"patch {i} width {i * 11}")
    sequence.append("render 23000")  # lets each edited voice retrigger
    sequence.append(f"measure {blocks * 256}")
    # Rehearse live edits between measured sections. The owner never performs
    # file I/O; the active captured/reversed take remains unchanged.
    if edited:
        command("map 1 position 5 35 65")
        command("map 2 position 94 52 10")
        command("pad1 level down 5")
        command("pad2 cutoff down 10")
        command("patch 8 width 90")
        command("bus verb 55")
    sequence.append(f"measure {blocks * 256}")
    return sequence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blocks", type=int, default=512, help="256-frame blocks per measured section")
    parser.add_argument("--rounds", type=int, default=2, help="independent runs for exact PCM comparison")
    args = parser.parse_args()
    if not 16 <= args.blocks <= 5167 or not 1 <= args.rounds <= 10:
        parser.error("blocks 16-5167; rounds 1-10")
    with tempfile.TemporaryDirectory(prefix="littleseed-rehearsal-") as tmp:
        root = Path(tmp)
        captured = run(root, ["preset acid", "drain", "sample capture", "drain", "render 8192",
                              "stop", "sample reverse", "sample save 1", "drain"])
        take = root / "take1.wav"
        if "take[1]: saved" not in captured or take.stat().st_size != 16428:
            raise RuntimeError("Native take capture/reverse/save did not complete")
        source = take.read_bytes()
        reference = None

        def measured(output, prefix):
            if "take[1]: loaded" not in output:
                raise RuntimeError("Rehearsal failed to load the reversed take")
            measures = [line for line in output.splitlines() if line.startswith("measure: ")]
            if len(measures) != 2:
                raise RuntimeError(f"Expected two measured sections:\n{output}")
            fingerprints = []
            for section, line in enumerate(measures, 1):
                values = dict(item.split("=", 1) for item in line[9:].split())
                if (int(values["frames"]) != args.blocks * 256 or int(values["blocks"]) != args.blocks or
                    int(values["active_tracks"]) != 8 or int(values["grain_tracks"]) != 4 or
                    int(values["slice_tracks"]) != 4 or int(values["drones"]) != 2 or
                    int(values["drone_voices"]) != 12 or int(values["full_scale"]) != 0 or float(values["peak"]) <= 0):
                    raise RuntimeError(f"Dense workload/level check failed: {line}")
                fingerprints.append(values["pcm"])
                print(f"{prefix} section={section} {line}")
            if take.read_bytes() != source:
                raise RuntimeError("The loaded slot was modified during rehearsal")
            return fingerprints

        for n in range(args.rounds):
            hashes = measured(run(root, commands(args.blocks)), f"round={n + 1}")
            if reference is None:
                reference = hashes
            elif hashes != reference:
                raise RuntimeError("PCM changed between identical rehearsals")
        control = measured(run(root, commands(args.blocks, edited=False)), "control")
        if control[0] != reference[0] or control[1] == reference[1]:
            raise RuntimeError("Live edits did not change the expected section relative to the unedited control")
        print(f"Pass: {args.rounds} edited round(s) + unedited control, eight sequencer pads (four grain/four slice), two six-voice drones; exact repeated PCM and isolated edit difference.")
        print("Timing covers host Player prepare/render only. No physical queue/underrun/DMA or FreeRTOS deadline evidence.")


if __name__ == "__main__":
    main()
