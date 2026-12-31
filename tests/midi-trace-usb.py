#!/usr/bin/env python3
"""Offline USB MIDI event packet representation of the actual native trace."""
import csv
import io
import subprocess
import unittest
from pathlib import Path

BIN = Path(__file__).resolve().parents[1] / 'build' / 'midi-trace'
PATTERN = 'tempo 240; kick1 808 techno4; bass1 303 house1'


class UsbTrace(unittest.TestCase):
    def compare(self, *args):
        def run(extra):
            return subprocess.run([BIN, *map(str, args), *extra], capture_output=True, text=True, check=True)
        def rows(result):
            return [{k: int(v) for k, v in row.items()} for row in csv.DictReader(io.StringIO(result.stdout))]
        ordinary = run([])
        usb = run(['--usb-packets'])
        self.assertTrue(usb.stdout.startswith('frame,due_ms,cable,cin,header,status,data1,data2\n'))
        source, packets = rows(ordinary), rows(usb)
        self.assertEqual(len(source), len(packets))
        self.assertGreater(len(source), 0)
        for event, packet in zip(source, packets):
            self.assertEqual(packet['cable'], 0)
            self.assertEqual(packet['cin'], 15 if event['status'] >= 240 else event['status'] >> 4)
            self.assertEqual(packet['header'], packet['cin'])
            self.assertEqual({k: packet[k] for k in ('frame', 'due_ms', 'status', 'data1', 'data2')},
                             {k: event[k] for k in ('frame', 'due_ms', 'status', 'data1', 'data2')})
            self.assertEqual(bytes(packet[k] for k in ('header', 'status', 'data1', 'data2'))[0] >> 4, 0)
        # Format-specific metadata may differ, native trace evidence must not.
        field = lambda text: dict(part.split('=', 1) for part in text.split() if '=' in part)
        a, b = field(ordinary.stderr), field(usb.stderr)
        self.assertEqual(b['format'], 'usb')
        self.assertEqual(int(b['packets']), len(packets))
        self.assertEqual(a['anchor_ms'], b['anchor_ms'])
        for key in ('frames', 'rate', 'events', 'clocks', 'starts', 'continues', 'stops', 'note_on', 'note_off', 'held', 'pcm', 'lanes', 'stop_at_end'):
            self.assertEqual(a[key], b[key])
        return packets

    def test_native_clock_notes_gates(self):
        packets = self.compare(PATTERN, 22050, '--lanes', '1', '--stop')
        self.assertEqual([(p['header'], p['status'], p['data1'], p['data2']) for p in packets[:2]],
                         [(15, 250, 0, 0), (15, 248, 0, 0)])
        self.assertEqual((packets[2]['header'], packets[2]['status'], packets[2]['data1']), (9,144,36))
        self.assertTrue(any(p['header'] == 8 for p in packets))
        self.assertEqual(packets[-1]['status'], 252)

    def test_pause_resume_lanes_and_clock_only(self):
        packets = self.compare('study D1', 32768, '--lanes', '4', '--pause', 4097, '--resume', 8193, '--stop')
        self.assertEqual([(p['frame'], p['status']) for p in packets if p['status'] in (250,251,252)],
                         [(0,250),(4097,252),(8193,251),(32768,252)])
        self.assertTrue(all(p['status'] >= 240 or p['status'] & 15 == 3 for p in packets))
        packets = self.compare(PATTERN, 176400, '--clock-only')
        self.assertTrue(all(p['cin'] == 15 for p in packets))
        self.assertEqual(len(packets), 770)

    def test_anchor_wrap_is_fixture_metadata_only(self):
        ordinary = self.compare(PATTERN, 22050, '--stop')
        for anchor in (8160, 4294967240):
            shifted = self.compare(PATTERN, 22050, '--stop', '--anchor-ms', anchor)
            self.assertEqual(len(ordinary), len(shifted))
            for a, b in zip(ordinary, shifted):
                self.assertEqual(b['due_ms'], (a['due_ms'] + anchor) & 0xffffffff)
                self.assertEqual({k: v for k, v in a.items() if k != 'due_ms'},
                                 {k: v for k, v in b.items() if k != 'due_ms'})

    def test_reject_duplicate_or_invalid_fixture_no_output(self):
        for args in [(PATTERN,100,'--usb-packets','--usb-packets'), ('help',100,'--usb-packets'),
                     (PATTERN,176401,'--usb-packets'), (PATTERN,100,'--usb-packets','--ble-packets'),
                     (PATTERN,100,'--ble-packets','--usb-packets')]:
            result = subprocess.run([BIN,*map(str,args)], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(result.stdout, '')


if __name__ == '__main__':
    unittest.main()
