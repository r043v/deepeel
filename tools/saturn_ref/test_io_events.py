import tempfile
import unittest
from pathlib import Path

from io_events import convert


class SeekEvents(unittest.TestCase):
    def test_seek_offset_and_address(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            common = "poll f=12 v=1\nreport f=12 v=ffff\nsecdeliv f=12 fad=234\n"
            for name, lines in (
                ("ref", "refseek begin f=10 t=2 target=000101 CurSector=1\n"
                        "refseek begin f=10 t=3 target=800234 CurSector=1\n"
                        "refseek play f=11 CurSector=235 fad=000234 phase2=2\n"),
                ("port", "seekcmd f=10 fad=234\nseekplay f=11 fad=234\n"),
            ):
                log = root / "log"
                log.write_text(lines + common)
                convert(log, root / name, -8, 2, 4, seek=True)
                convert(log, root / "legacy", -8, 2, 4)
                self.assertNotIn("seek", (root / "legacy.ev").read_text())
            self.assertEqual((root / "ref.drp").read_bytes(), (root / "port.drp").read_bytes())
            self.assertIn("ev f=2 t=2 x=0 k=seekcmd", (root / "ref.ev").read_text())


if __name__ == "__main__":
    unittest.main()
