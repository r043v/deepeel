import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from saturn_native import merge


class NativeProfile(unittest.TestCase):
    def test_prefix_union(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            work = root / 'native'
            work.mkdir()
            (root / 'found').mkdir()
            header = 'deepeel-saturn-sh2-v1\n'
            (root / 'coverage.sh2').write_text(header + '0009\n')
            (work / 'seen.code').write_text(header + 'ffff\n0009\n')
            key = '06000000' + '0009' * 8
            blocks = 'saturn-blocks-v1\n'
            for count in (3, 5, 2):
                (work / 'seen.blocks').write_text(blocks + f'{count:08x}{key}\n')
                merge(root, work)
                (work / 'seen.code').write_text(header + '000b\n')
            self.assertEqual((root / 'found/native.sh2').read_text(), header + '0009\n000b\nffff\n')
            self.assertEqual((work / 'hot.blocks').read_text(), blocks + '00000005' + key + '\n')
            (work / 'seen.code').write_text(header + 'oops\n')
            with self.assertRaises(ValueError):
                merge(root, work)


if __name__ == '__main__':
    unittest.main()
