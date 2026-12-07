# Install and verify Little Seed

## Browser simulator

Open [simulator.html](https://github.com/mdmarinato/Little-Seed/blob/main/docs/simulator.html) on GitHub, select **Download raw file**, and open the downloaded HTML in a browser with Web Audio support.

1. Tap a key on the board, or focus the LCD and press A. Release the key to hear the note decay.
2. Open **Synth** to inspect the FM algorithms and operator controls.
3. Open **Seq**, tap a step, then use **Play** and **Stop** to verify the pattern.

The standalone HTML embeds all the resources it needs for playback. If your browser blocks local HTML files, serve the page using the [build guide](build.md).

## Cardputer ADV firmware

The firmware release is pending build and hardware verification. Before publishing an installable image, check the artifact and its SHA-256 digest, install it on an 8 MB Cardputer ADV, and document the Launcher version and recovery procedure. [Firmware build](build.md#cardputer-adv-firmware)
