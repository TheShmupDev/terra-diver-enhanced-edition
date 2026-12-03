from contextlib import redirect_stdout
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from stv_award_writes import awards, compare_awards, main


class ScoreWritesTest(unittest.TestCase):
    log = ('progress at VBlank 1\nprogress at VBlank 2\n'
           'store32 060BDA30 = 0000000A in STV:test (VBlank 2)\n'
           'store8 260BDA33 = 14 in STV:test (VBlank 2)\n'
           'progress at VBlank 3\nprogress at VBlank 4\n'
           'store32 060BDA30 = 000003E8 in STV:attract (VBlank 4)\nprogress at VBlank 5\n')
    trace = ('1 0a00 0 0 0 0\n2 0602 0 0 0 0200\n3 0602 14 0 1 0200\n'
             '4 0b00 14 0 1 0200\n5 0c02 3e8 0 1 0200\n')

    def test_multiple_awards_before_one_field_end(self):
        self.assertEqual(list(awards(io.StringIO(self.log), io.StringIO(self.trace))),
                         [(3, 10, 10), (3, 10, 20)])

    def test_equal_field_total_does_not_hide_a_missing_award(self):
        original = [(3, 10, 10), (3, 10, 20)]
        report = compare_awards(original, [(3, 20, 20)])
        self.assertEqual(report['consecutive_exact'], 0)
        self.assertEqual(report['first_difference']['award'], 1)
        self.assertEqual(compare_awards(original, original)['consecutive_exact'], 2)

    def test_regression_prefix_checks_every_award_on_its_refresh(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / 'log').write_text(self.log)
            (folder / 'trace').write_text(self.trace)
            (folder / 'reference.csv').write_text('refresh,delta,score\n3,10,10\n4,10,20\n')
            args = [str(folder / name) for name in ('log', 'trace', 'output.csv')]
            args.extend(['--reference', str(folder / 'reference.csv')])
            with redirect_stdout(io.StringIO()) as output:
                self.assertEqual(main(args + ['--require-exact-prefix', '1']), 0)
            self.assertEqual(json.loads(output.getvalue())['first_difference']['award'], 2)
            with redirect_stdout(io.StringIO()):
                self.assertEqual(main(args + ['--require-exact-prefix', '2']), 1)
                self.assertEqual(main(args), 1)

    def test_missing_store_fails_reconciliation(self):
        with self.assertRaisesRegex(ValueError, 'expected 20'):
            list(awards(io.StringIO(self.log.replace('store8', 'other')), io.StringIO(self.trace)))

    def test_missing_progress_marker_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'out-of-order'):
            list(awards(io.StringIO(self.log.replace('progress at VBlank 3', '')), io.StringIO(self.trace)))


if __name__ == '__main__':
    unittest.main()
