import io
import unittest

from stv_award_writes import awards, compare_awards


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

    def test_missing_store_fails_reconciliation(self):
        with self.assertRaisesRegex(ValueError, 'expected 20'):
            list(awards(io.StringIO(self.log.replace('store8', 'other')), io.StringIO(self.trace)))

    def test_missing_progress_marker_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'out-of-order'):
            list(awards(io.StringIO(self.log.replace('progress at VBlank 3', '')), io.StringIO(self.trace)))


if __name__ == '__main__':
    unittest.main()
