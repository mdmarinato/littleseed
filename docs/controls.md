# Little Seed controls

## Browser simulator

| Control | Action |
| --- | --- |
| Note keys on the image or host keyboard | Play notes while held |
| Octave buttons, Z and X | Shift the note register |
| G0, F1 or Space | Release active notes |
| SIDE or F2 | Cycle through simulator pages |
| RST | Stop the sequencer, release active notes and return to Perform |
| **Perform** | Play notes and inspect the current voice state |
| **Synth** | Select an FM algorithm and edit operator settings |
| **Seq** | Toggle steps, set the tempo and start or stop playback |

The **MIDI** and **System** pages show simulated settings. Physical MIDI, power and Launcher behavior need verification on a Cardputer ADV.

## Cardputer ADV firmware

The firmware defines Main, FM, Drone, KS, Bytebeat, Granular, CA, DJ, MIDI and Settings pages. Check physical key mapping, navigation and audio on the board before using the firmware for performance. [Firmware application](../firmware/src/Engine.cpp)
