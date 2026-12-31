"""Generate original generic rhythm and repeated-pitch exercises.

Legacy names remain saved-session identifiers. No external music is read.
"""
import argparse
from pathlib import Path

HEADER = Path(__file__).resolve().parents[1] / "firmware/src/reference_notes.h"
EXERCISES = {
    "houseSteps": ((0,4,8,12),(4,12),(4,12),(2,6,10,14),(2,10),(6,14),(3,11),(0,4,8,12),(0,8),(0,)),
    "garageSteps": ((0,8),(4,12),(4,12),(2,6,10,14),(2,10),(6,14),(3,11),(0,8),(0,8),(0,)),
    "psytranceSteps": ((0,4,8,12),(4,12),(4,12),(2,6,10,14),(2,10),(6,14),(3,11),(1,5,9,13),(0,8),(0,)),
}
PITCHES = {"subcultureBass":45,"subcultureLead":60,"subcultureLeadAlt":67,"subculturePad":48}

def mask(steps):
    return sum(1 << step for step in steps)

def render():
    lines = ["#pragma once", "#include <stdint.h>", "", "namespace seed {", "",
             "// Generated original exercise tables; legacy symbols are compatibility identifiers.",
             "struct ReferenceNote { unsigned char step, midi; };", ""]
    for name, tracks in EXERCISES.items():
        masks = ", ".join(f"0x{mask(steps):04x}" for steps in tracks)
        lines.append(f"constexpr uint64_t {name}[] = {{{masks}}};")
    lines.append(f"constexpr uint64_t subcultureKickSteps = 0x{mask(range(0,64,4)):016x}ULL;")
    lines.append("")
    for name,pitch in PITCHES.items():
        notes = ", ".join(f"{{{step}, {pitch}}}" for step in (1,17,33,49))
        lines.extend([f"constexpr ReferenceNote {name}[] = {{{notes}}};", ""])
    return "\n".join([*lines, "} // namespace seed", ""])

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    generated = render()
    if args.check:
        if HEADER.read_text(encoding="utf-8") != generated:
            parser.error("Original exercise tables are stale. Run python3 tools/generate-references.py.")
    else:
        HEADER.write_text(generated, encoding="utf-8")

if __name__ == "__main__":
    main()
