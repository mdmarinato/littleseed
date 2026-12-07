# Little Seed development plan

Maintained by **mdmarinato**.

## Current baseline

Little Seed is a single-screen musical terminal for the M5Stack Cardputer ADV. The first instrument is a four-on-the-floor kick with a sub timbre. Tempo changes and filter automation start on the next beat during playback. The physical firmware and standalone browser simulator share the same C++ engine. [Commands and controls](terminal.md)

| Location | Responsibility |
| --- | --- |
| [firmware/src](../firmware/src/) | Shared command parser, transport, and audio engine, plus the Cardputer keyboard, LCD, and speaker adapter. |
| [simulator](../simulator/) | ADV-emu board and keyboard, browser terminal, and AudioWorklet running the engine compiled to WebAssembly. |
| [tests](../tests/) | Native checks for command validation, beat timing, automation, and audio. |
| [tools](../tools/) | WAV renderer and the Arduino CLI build alternative. |

## Next work

1. **Validate the Cardputer build on hardware.** Install the CI application image through Launcher. Verify boot, keyboard entry and recall, the G0 stop button, and stable speaker playback during a full cutoff sweep. Record the firmware revision and Launcher version. [Device checklist](build.md#verify-on-the-device)
2. **Resolve defects found on the device.** Keep Cardputer display, keyboard, and speaker handling in the firmware adapter. Add regression coverage in the shared engine or browser where the behavior can be reproduced there.
3. **Extend the terminal one musical behavior at a time.** Choose the next command after testing the current interaction on hardware. Define its syntax, when it takes effect, and how it behaves in a chain. Update the [command reference](terminal.md), the shared engine tests, and the generated simulator in the same change.

Run the native, WebAssembly, and browser checks when changing the engine or terminal. Use the same command line in the simulator and on the board when comparing behavior. [Build and checks](build.md)
