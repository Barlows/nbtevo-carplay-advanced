"""tools/layout_counts.sh: the plugin's detector (src/pbwpatch.h) run on a file, printing form + candidate counts.

No layout file is committed (they are BMW firmware): the lit case is a hex fragment wrapped in one field-1 state,
which is all the detector's byte scan needs.
"""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / 'tools' / 'layout_counts.sh'


def varint(v):
    out = bytearray()
    while v >= 0x80:
        out.append(v & 0x7f | 0x80)
        v >>= 7
    out.append(v)
    return bytes(out)


class LayoutCounts(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run(['sh', str(TOOL), *args], capture_output=True, text=True)

    def test_usage_without_files(self):
        r = self.run_tool()
        self.assertEqual(r.returncode, 2)
        self.assertIn('usage:', r.stderr)

    def test_empty_file_is_none(self):
        with tempfile.NamedTemporaryFile(suffix='.pbw') as f:
            f.flush()
            r = self.run_tool(f.name)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('none selects=0 slots=0 panels=0 mini=none', r.stdout)

    def test_oversize_file(self):
        with tempfile.NamedTemporaryFile(suffix='.pbw') as f:
            f.write(b'\0' * ((1 << 21) + 1))
            f.flush()
            r = self.run_tool(f.name)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('oversize', r.stdout)

    def test_literal_slot_and_panel(self):
        slot = bytes.fromhex('08151002100210021a0b12090a072a051d00006144'
                             '1a0a0a0408cd8701120220041a090a0308a02012022001')
        panel = bytes.fromhex('08151002100210021a0a0a0408b9940112022004'
                              '1a0b12090a072a051d000000001a0a0a0408ef860112022004')
        body = slot + panel
        with tempfile.NamedTemporaryFile(suffix='.pbw') as f:
            f.write(b'\x0a' + varint(len(body)) + body)
            f.flush()
            r = self.run_tool(f.name)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('lit selects=0 slots=1 panels=1 mini=none', r.stdout)

    def test_mini_patterns(self):
        # the MINI slot patterns from pbwpatch.h (kOld = 006, kOld1703 + kPanel1703 = 1703), wrapped in one state
        old = bytes.fromhex('1a0b12090a072a051d000053441a0a0a040886b401')
        old1703 = bytes.fromhex('08151002100210021a0b12090a072a051d000053441a100a0a120864656661756c744412022004'
                                '1a1b0a15121365506172616d5f57696467657448656967687412022001')
        panel = bytes.fromhex('08151002100210021a140a0e120c736d616c6c53637265656e5712022004'
                              '1a0b12090a072a051d00000000')
        for payload, want in ((old, 'mini=select'), (old1703 + panel, 'mini=fixed')):
            with tempfile.NamedTemporaryFile(suffix='.pbw') as f:
                f.write(b'\x0a' + varint(len(payload)) + payload)
                f.flush()
                r = self.run_tool(f.name)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn(want, r.stdout)
