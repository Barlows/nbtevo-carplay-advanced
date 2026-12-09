"""tools/fs_code.py: the display-state word derived from an HmiMain3D (never commit that file).

With CPA_HMI_1607 (the plain HmiMain3D of ID5_1607-490-1610T Build 153, sha256 0fa0e6e0...) the whole chain is
checked against the car's file; without it only the refusals are tested.
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / 'tools' / 'fs_code.py'


class FsCode(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run([sys.executable, str(TOOL), *args], capture_output=True, text=True)

    def test_not_an_elf(self):
        with tempfile.NamedTemporaryFile(suffix='.bin') as f:
            f.write(b'not an ELF\r\n')
            f.flush()
            r = self.run_tool(f.name)
        self.assertEqual(r.returncode, 3)
        self.assertIn('not a little-endian ELF32 file', r.stderr)

    @unittest.skipUnless(os.environ.get('CPA_HMI_1607'), 'CPA_HMI_1607: the plain HmiMain3D of ID5_1607-490-1610T Build 153')
    def test_1607(self):
        r = self.run_tool(os.environ['CPA_HMI_1607'])
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('0fa0e6e0de49235c02a8bcebca588dad18bd5eab512066ab44ed295a09ca3fbd', r.stdout)
        self.assertIn('vtable 0x029c3ef8  95 slots', r.stdout)
        self.assertIn('slot 18 -> 0x008b497c', r.stdout)
        self.assertIn('{ 0x8b4980, 0xe3a00001, 0xe3a00002 }', r.stdout)

    @unittest.skipUnless(os.environ.get('CPA_HMI_1607'), 'CPA_HMI_1607: the plain HmiMain3D of ID5_1607-490-1610T Build 153')
    def test_list_shows_slot_18(self):
        r = self.run_tool(os.environ['CPA_HMI_1607'], '--list')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('slot 18  0x008b497c  mov r0, #1', r.stdout)
