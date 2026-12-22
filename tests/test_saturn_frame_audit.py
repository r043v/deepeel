import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from saturn_frame_audit import summarize


class FrameAudit(unittest.TestCase):
    def test_device_series(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "window.log"
            lines = []
            for frame in range(1, 5):
                start = frame * 30000000
                end = start + (20000000 if frame % 2 else 10000000)
                lines.append(f"frame_audit {frame} {start} {end} {end} {end} {end} {end} {end} 0 1 0\n")
                lines.append(f"device_audit {frame} ticks=3 slices=2 samples=1 timers=0 commands={frame} "
                             "lists=1 cpu_ns=10 slots_ns=3 dsp_ns=2 mix_ns=1 timer_ns=1 wait_ns=10 words=2 pcm=ab\n")
            path.write_text("".join(lines))
            pcm = {}
            stats = summarize(path, 1, 4, pcm)
            self.assertEqual(stats["long_commands"], 2)
            self.assertEqual(stats["short_commands"], 3)
            self.assertEqual(stats, summarize(path, 1, 4, pcm))
            path.write_text("".join(lines).replace("pcm=ab", "pcm=ba", 1))
            with self.assertRaisesRegex(ValueError, "PCM différent"):
                summarize(path, 1, 4, pcm)
            path.write_text("".join(lines[:-1]))
            with self.assertRaisesRegex(ValueError, "incomplète"):
                summarize(path, 1, 4)
            path.write_text("".join(lines[::2]))
            self.assertEqual(summarize(path, 1, 4)["swaps"], 4)
            with self.assertRaisesRegex(ValueError, "aucun échantillon"):
                summarize(path, 1, 4, pcm)


if __name__ == "__main__":
    unittest.main()
