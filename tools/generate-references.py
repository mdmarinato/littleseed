"""Compile local rhythm references into tables shared by the firmware and simulator."""

import argparse
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REFERENCES = ROOT / "data" / "references"
HEADER = ROOT / "firmware" / "src" / "reference_notes.h"
TRACKS = (
    "kick", "clap", "snare", "closed_hat", "open_hat",
    "shaker", "percussion", "bass", "lead", "pad",
)


def load(name):
    return json.loads((REFERENCES / name).read_text(encoding="utf-8"))


def step_mask(steps, length):
    mask = 0
    for step in steps:
        if not 0 <= step < length:
            raise ValueError(f"Step {step} is outside a {length}-step pattern")
        mask |= 1 << step
    return mask


def bar_table(study):
    masks = []
    for track in TRACKS:
        source = study["layers"].get(track)
        if source is None and track == "closed_hat":
            source = study["layers"].get("hat")
        source = source or {}
        steps = source.get("steps", source.get("large_mark_steps", []))
        if track == "shaker":
            steps = steps + source.get("small_mark_steps", [])
        masks.append(step_mask(steps, study["steps_per_bar"]))
    return masks


def note_table(name, notes):
    entries = []
    for note in sorted(notes, key=lambda event: event["step"]):
        step, midi = note["step"], note["midi"]
        step_mask([step], 64)
        if not 0 <= midi <= 127:
            raise ValueError(f"Invalid MIDI note {midi}")
        entries.append(f"{{{step}, {midi}}}")
    return [
        f"constexpr ReferenceNote {name}[] = {{",
        *("    " + ", ".join(entries[i:i + 8]) + "," for i in range(0, len(entries), 8)),
        "};",
        "",
    ]


def render():
    studies = {}
    for name in ("anexos_rhythm_studies.json", "anexos_1_rhythm_studies.json"):
        for study in load(name)["studies"]:
            studies[study["id"]] = study
    layers = load("casepeat_subculture_midi_database.json")["layers"]
    lines = [
        "#pragma once", "#include <stdint.h>", "",
        "namespace seed {", "",
        "// Generated from the JSON in data/references by tools/generate-references.py.",
        "struct ReferenceNote { unsigned char step, midi; };",
        "",
    ]
    for name, study in (
        ("houseSteps", "house_909"),
        ("garageSteps", "united_kingdom_garage_two_step"),
        ("psytranceSteps", "psytrance_full_drop"),
    ):
        masks = ", ".join(f"0x{mask:04x}" for mask in bar_table(studies[study]))
        lines.append(f"constexpr uint64_t {name}[] = {{{masks}}};")
    kick_steps = step_mask((event["step"] for event in layers["kick"]["events"]), 64)
    lines.extend([f"constexpr uint64_t subcultureKickSteps = 0x{kick_steps:016x}ULL;", ""])
    lines.extend(note_table("subcultureBass", layers["bass"]["events"]))
    for name, variant in (("subcultureLead", "variant_slide3"), ("subcultureLeadAlt", "variant_slide4")):
        lines.extend(note_table(name, (event for part in layers["lead"][variant].values() for event in part)))
    lines.extend(note_table("subculturePad", layers["pads_fx"]["events"]))
    return "\n".join([*lines, "} // namespace seed", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    generated = render()
    if args.check:
        if HEADER.read_text(encoding="utf-8") != generated:
            parser.error("Reference tables are stale. Run python3 tools/generate-references.py.")
    else:
        HEADER.write_text(generated, encoding="utf-8")


if __name__ == "__main__":
    main()
