# Little Seed development roadmap

Little Seed is intended to use microphone analysis to find the tempo and key of nearby music, generate in-scale notes with a cellular automaton, and synchronize with the MDMA firmware on the M-VAVE FM-1. The design includes FM, drone, granular, Karplus–Strong and bytebeat engines.

## Implementation priorities

1. Bring up the 8 MB Cardputer ADV target. Check Launcher installation and recovery, display and keyboard behavior, and whether the speaker and microphone can share the audio configuration.
2. Measure audio underruns, latency and available heap with the FM engine and the display active. Keep UI, analysis and radio activity outside the audio task.
3. Verify presets, modulation, granular recording and the note generator. Add host coverage for bytebeat, scales, sequencer, BPM and key detection.
4. Verify MIDI clock, transport and key messages with the FM-1. Evaluate BLE MIDI first and keep TRS MIDI as a wired option.

Record the firmware revision and hardware setup for each measurement. The 16 MB ESP-IDF proposal is retained as design history. [ESP-IDF design draft](design/esp-idf.md) · [MDMA](https://github.com/mdmarinato/MDMA)
