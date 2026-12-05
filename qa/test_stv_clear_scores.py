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

    def test_player_drift_fails_even_when_every_score_matches(self):
        path = stv_clear_scores.FIXTURES / 'game.gz'
        with gzip.open(path, 'rt') as stream:
            header, *rows = stream.read().splitlines()
        with gzip.open(path, 'wt') as stream:
            stream.write(header + ',pad,x,y,lives,bombs,rank,rng,player_flags,live_players,difficulty\n')
            for row in rows:
                stream.write(row + ',1,2,3,4,5,6,7,8,9,10\n')
        trace = ''.join(row + ' 01 02 03 04 05 06 07 08 09 0a\n' for row in self.trace.splitlines())
        def compare(value):
            return stv_clear_scores.compare_refreshes(StringIO(value), self.case, player_state=True)

        self.assertEqual(compare(trace)['differing_refreshes'], 0)
        drift = trace.replace('0100 01 02 03 04 05 06 07', '0100 01 02 03 04 05 06 0f', 1)
        self.assertEqual(compare(drift)['first_difference'],
                         dict(refresh=2, fields=dict(rng=dict(original=7, desktop=15))))
        with self.assertRaises(ValueError):
            compare(self.trace)

    def test_requires_complete_trace_on_the_same_refresh(self):
        for trace in (''.join(self.trace.splitlines(keepends=True)[:-1]), self.trace.replace('\n3 ', '\n2 '),
                      self.trace + '5 0000 0000 0000 0000 0000\n'):
            with self.subTest(trace=trace), self.assertRaises(ValueError):
                stv_clear_scores.compare_refreshes(StringIO(trace), self.case)

    def test_known_rng_sample_only_accepts_the_recorded_difference_or_a_fix(self):
        sample = dict(refresh=2, original=7, desktop=15)
        rng = dict(original=7, desktop=15)

        def compare(count, refresh, fields, baseline=sample):
            return stv_clear_scores.meets_state_baseline(
                dict(differing_refreshes=count, first_difference=dict(refresh=refresh, fields=fields)), baseline)

        self.assertTrue(compare(0, None, {}))
        self.assertTrue(compare(1, 2, dict(rng=rng)))
        self.assertFalse(compare(1, 2, dict(rng=rng), None))
        self.assertFalse(compare(2, 2, dict(rng=rng)))
        self.assertFalse(compare(1, 3, dict(rng=rng)))
        self.assertFalse(compare(1, 2, dict(rng=dict(original=7, desktop=8))))
        self.assertFalse(compare(1, 2, dict(rng=rng, tick=dict(original=49, desktop=50))))
