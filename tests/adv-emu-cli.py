"""Verify the emulator smoke CLI guards before any runner dependency loads."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "check-adv-emu.py"


class ConsoleOptions(unittest.TestCase):
    def test_uart0_rejects_native_only_flags_before_side_effects(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "lcd"
            for option in (["--walkthrough"], ["--screenshots", str(output)]):
                with self.subTest(option=option[0]):
                    result = subprocess.run(
                        [sys.executable, str(SCRIPT), str(root / "missing-runner"),
                         "--console", "uart0", *option],
                        capture_output=True, text=True, check=False,
                    )
                    self.assertEqual(result.returncode, 2, result.stderr)
                    self.assertIn(
                        f"{option[0]} requires --console both or --console usb-serial-jtag",
                        result.stderr,
                    )
                    self.assertFalse(output.exists())

    def test_help_needs_no_runner(self):
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--help"],
            capture_output=True, text=True, check=True,
        )
        for option in ("--console", "--walkthrough", "--screenshots"):
            self.assertIn(option, result.stdout)


if __name__ == "__main__":
    unittest.main()
