import gzip
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stv_clear_scores


class RefreshTimingTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        path = Path(folder.name)
        fixtures = patch.object(stv_clear_scores, 'FIXTURES', path)
        fixtures.start()
        self.addCleanup(fixtures.stop)
        with gzip.open(path / 'game.gz', 'wt') as stream:
            stream.write('refresh,scene,score,stage,tick,ships\n'
                         '1,0,0,0,0,0\n2,1538,10,5,49,256\n3,1280,20,6,50,256\n')
        with gzip.open(path / 'credits.gz', 'wt') as stream:
            stream.write('refresh,scene,score\n4,2816,20\n')
        self.case = dict(first_play=2, ending_refresh=3, reference_credits_exit_refresh=4,
                         picture_ledgers=('game.gz', 'credits.gz'))
        self.trace = ('1 0000 0000 0000 0000 0000\n2 0602 000a 0005 0031 0100\n'
                      '3 0500 0014 0006 0032 0100\n4 0b00 0014 0000 0000 0000\n')

    def test_temporary_tick_drift_with_identical_ending(self):
        drift = self.trace.replace('0031', '0032')
        result = stv_clear_scores.compare_refreshes(StringIO(drift), self.case)
        self.assertEqual(result['compared'], 3)
        self.assertEqual(result['differing_refreshes'], 1)
        self.assertEqual(result['first_difference'],
                         dict(refresh=2, fields=dict(tick=dict(original=49, desktop=50))))

    def test_credits_have_scene_and_score_only(self):
        result = stv_clear_scores.compare_refreshes(StringIO(self.trace), self.case)
        self.assertEqual(result, dict(compared=3, differing_refreshes=0, first_difference=None))

    def test_requires_complete_trace_on_the_same_refresh(self):
        for trace in (''.join(self.trace.splitlines(keepends=True)[:-1]), self.trace.replace('\n3 ', '\n2 '),
                      self.trace + '5 0000 0000 0000 0000 0000\n'):
            with self.subTest(trace=trace), self.assertRaises(ValueError):
                stv_clear_scores.compare_refreshes(StringIO(trace), self.case)
