"""Check JUET credit outcomes and the first divergence in a score recording."""
import io
import json
import unittest
from argparse import Namespace
from contextlib import nullcontext, redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

from stv_player_score import Award, Credit, Pilot, Sample, StageClear, cartridge_credit, compare, credit_report, native_credit, update_report


def play_stages(count):
    credit = Credit()
    credit.observe(Sample(1, 0x0a00, 0, 0, 0, 0))
    for index in range(count):
        credit.observe(Sample(index + 2, 0x0602, index * 100, index, 1, 0x0300))
    return credit


class NativeFieldTraceTest(unittest.TestCase):
    def test_trace_must_include_every_refresh_through_the_tape_end(self):
        rows = ['1 0a00 00000000 00000000 00000000 0000',
                '2 0602 00000000 00000000 00000001 0100',
                '3 0602 00000000 00000000 00000001 0100',
                '4 0602 0000000a 00000000 00000002 0100']
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)

            def playback(args, **kwargs):
                self.assertIn('field-end,0608DA80:2', args[args.index('--progress-keep') + 1])
                (folder / 'shot-4.png').touch()
                (folder / 'credit.trace').write_text('\n'.join(trace) + '\n')
                return Namespace(returncode=0)

            with patch('stv_player_score.subprocess.run', side_effect=playback):
                trace = rows
                credit = native_credit('game', 'cartridge', 'replay', 4, folder)
                self.assertEqual(credit.awards, [Award(4, 1, 2, 10)])
                for trace in (rows[:2] + rows[3:], rows[:-1]):
                    with self.subTest(trace=trace), self.assertRaisesRegex(ValueError, 'field-end trace'):
                        native_credit('game', 'cartridge', 'replay', 4, folder)


class CreditEndingTest(unittest.TestCase):
    def test_credits_exit_gate_requires_both_completed_rolls_and_an_exact_credit(self):
        scenes = [0x0a00]
        stages = [0]
        for stage in range(6):
            scenes.extend((0x0602, 0x0604 if stage == 5 else 0x0601))
            stages.extend((stage, stage + 1))
        scenes.extend((0x0500, 0x0501, 0x0502, 0x0b00))
        stages.extend((6, 6, 6, 6))
        scores = [stage * 100 for stage in stages]
        cabinet = Mock(pads=[set(), set()])
        cabinet.read.side_effect = [v.to_bytes(2, 'big') for scene in scenes for v in (scene, 0x0100)]
        cabinet.read32.side_effect = [v for stage, score in zip(stages, scores) for v in (stage, score, 0)]
        tape_length = len(scenes) + 1
        data = b'TDRP\x01\x01' + tape_length.to_bytes(4, 'little') + bytes(4)
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            with patch('stv_player_score.original_cabinet', return_value=nullcontext(cabinet)):
                original = cartridge_credit(None, None, None, data, tape_length, folder, through_credits=True)
            self.assertEqual((original.ending_refresh, original.credits_exit_refresh), (14, 17))
            native = Credit()
            for field, (scene, stage, score) in enumerate(zip(scenes[:-1], stages, scores), 1):
                native.observe(Sample(field, scene, score, stage, 0, 0x0100))
            tape = folder / 'credit.tdr'
            tape.write_bytes(data)
            args = Namespace(replay=tape, binary=None, cartridge=None, core=None, bios=None, rom=None,
                             output=None, max_credits_exit_drift=1)
            with patch('stv_player_score.native_credit', return_value=native), \
                 patch('stv_player_score.cartridge_credit', return_value=original), redirect_stdout(io.StringIO()):
                self.assertFalse(compare(args))
                native.observe(Sample(18, 0x0b00, 0, 6, 0, 0))
                self.assertTrue(compare(args))
                args.max_credits_exit_drift = 0
                self.assertFalse(compare(args))
                native.credits_exit_refresh = original.credits_exit_refresh
                native.score -= 10
                self.assertFalse(compare(args))

    def test_all_six_exit_scores_and_the_ending_are_required(self):
        def play(delay):
            credit = Credit()
            credit.observe(Sample(1, 0x0a00, 0, 0, 0, 0))
            for stage in range(6):
                credit.observe(Sample(2 + stage * 10 + delay, 0x0602, stage * 100, stage, 1, 0x0100))
                credit.observe(Sample(9 + stage * 10 + delay, 0x0604 if stage == 5 else 0x0601,
                                      (stage + 1) * 100, stage + 1, 9, 0x0100))
            return credit

        original, native = play(0), play(3)
        original.observe(Sample(60, 0x0500, 650, 6, 0, 0x0100))

        def result():
            return credit_report(AwardComparisonTest.tape_header, original, native)

        self.assertFalse(result()['six_stage_scores_matched'])
        lost = play(3)
        lost.observe(Sample(63, 0x0b00, 650, 6, 0, 0x0100))
        self.assertFalse(credit_report(AwardComparisonTest.tape_header, original, lost)['six_stage_scores_matched'])
        native.observe(Sample(63, 0x0500, 650, 6, 0, 0x0100))
        self.assertTrue(result()['six_stage_scores_matched'])
        self.assertFalse(result()['exact'])
        native.ship = 2
        self.assertFalse(result()['six_stage_scores_matched'])
        native.ship = original.ship
        native.score -= 10
        self.assertFalse(result()['six_stage_scores_matched'])
        native.score = original.score
        native.stage_exits[3] = native.stage_exits[3]._replace(score=280)
        self.assertEqual(result()['stage_exit_scores_matched_through'], 2)
        self.assertFalse(result()['six_stage_scores_matched'])

    def test_ending_after_stage_index_advances(self):
        credit = play_stages(6)
        credit.observe(Sample(108507, 0x0604, 4290670, 6, 0, 0x0300))
        credit.observe(Sample(108508, 0x0500, 4290670, 6, 0, 0x0300))
        self.assertEqual(credit.outcome, 'stage 6 cleared')
        self.assertEqual(credit.stage_exits[6], StageClear(6, 108507, 4290670))
        self.assertEqual(credit.clears[-1], StageClear(6, 108508, 4290670))
        self.assertEqual(credit.awards[-1].stage, 6)

    def test_equal_stage_exit_can_precede_a_late_next_stage(self):
        original, native = play_stages(4), play_stages(4)
        for credit, entry in ((original, 58906), (native, 58907)):
            for refresh in (58824, 58825):
                credit.observe(Sample(refresh, 0x0601, 1668950, 4, 13879, 0x0300))
            credit.observe(Sample(entry, 0x0602, 1668950, 4, 0, 0x0300))
        self.assertEqual(original.stage_exits, {4: StageClear(4, 58824, 1668950)})
        self.assertEqual(original.stage_exits, native.stage_exits)
        self.assertEqual(native.clears[-1].refresh - original.clears[-1].refresh, 1)

    def test_points_on_ending_refresh_belong_to_stage_six(self):
        credit = play_stages(6)
        credit.observe(Sample(20, 0x0500, 1500, 6, 100, 0x0300))
        self.assertEqual(credit.awards[-1], Award(20, 6, 100, 1500))

    def test_lost_credit_and_incomplete_campaign(self):
        for count, scene, index in ((6, 0x0b00, 5), (5, 0x0500, 6)):
            with self.subTest(count=count, scene=scene):
                credit = play_stages(count)
                credit.observe(Sample(20, scene, 1500, index, 100, 0x0300))
                self.assertEqual(credit.outcome, 'credit ended')
                self.assertEqual(len(credit.clears), count - 1)


class StageInspectionTest(unittest.TestCase):
    def test_first_refresh_and_pilot_state_for_each_update(self):
        pilot = Pilot(0xa1, 100, 200, 2, 0, 154, 321)
        original, native = play_stages(1), play_stages(1)
        for credit in (original, native):
            credit.inspect_stage = 1
            credit.observe(Sample(10, 0x0602, 50, 0, 2, 0x0300, pilot))
        original.observe(Sample(11, 0x0602, 50, 0, 2, 0x0300, pilot._replace(x=105)))
        original.observe(Sample(13, 0x0602, 50, 0, 3, 0x0300, pilot._replace(pad=0xa0)))
        native.observe(Sample(12, 0x0602, 50, 0, 3, 0x0300, pilot))
        native.observe(Sample(13, 0x0602, 60, 0, 4, 0x0300, pilot))
        diff = update_report(1, original, native)['first_differences']
        self.assertEqual(set(diff), {'refresh', 'pad', 'missing_update'})
        self.assertEqual(diff['pad'], dict(update=3, original=0xa0, native=0xa1,
                                           original_refresh=13, native_refresh=12))
        self.assertEqual(diff['missing_update'], dict(update=4, original=None, native=13))


class AwardComparisonTest(unittest.TestCase):
    tape_header = b'TDRP\x01\x01' + (32).to_bytes(4, 'little')

    def test_correct_points_on_the_original_refresh_with_a_different_update(self):
        awards = [Award(20, 1, 1, 10), Award(21, 1, 2, 30), Award(23, 1, 4, 50)]
        observed = [awards[0]._replace(update=2), awards[1], awards[2]._replace(refresh=24)]
        report = credit_report(self.tape_header, Credit(ship=1, awards=awards), Credit(ship=1, awards=observed))
        self.assertEqual(report['matching_awards_before_first_difference'], 0)
        self.assertEqual(report['matching_awards_on_original_refresh'], 2)
        self.assertEqual(report['first_different_score_refresh']['original'], awards[2]._asdict())
        self.assertEqual(report['matching_award_totals_before_first_difference'], 3)

    def test_timing_drift_before_the_first_changed_total(self):
        awards = [Award(20, 1, 1, 10), Award(21, 1, 2, 30), Award(23, 1, 4, 50)]
        observed = [awards[0], Award(22, 1, 2, 30), Award(24, 1, 5, 60)]
        report = credit_report(self.tape_header, Credit(ship=1, awards=awards), Credit(ship=1, awards=observed))
        self.assertEqual(report['matching_awards_before_first_difference'], 1)
        self.assertEqual(report['first_different_award']['native'], observed[1]._asdict())
        self.assertEqual(report['matching_award_totals_before_first_difference'], 2)
        self.assertEqual(report['first_different_award_total']['native'], observed[2]._asdict())
        self.assertFalse(report['exact'])

    def test_equal_totals_and_missing_awards(self):
        award = Award(20, 1, 1, 10)
        original = Credit(ship=1, awards=[award])
        for original_credit, native_credit in ((original, Credit(ship=1)), (Credit(ship=1), original)):
            report = credit_report(self.tape_header, original_credit, native_credit)
            self.assertEqual(report['matching_award_totals_before_first_difference'], 0)
            self.assertEqual(report['matching_awards_on_original_refresh'], 0)
            self.assertEqual(report['first_different_score_refresh'], report['first_different_award'])
            self.assertEqual(report['first_different_award_total'], report['first_different_award'])
        later = Credit(ship=1, awards=[award._replace(refresh=21)])
        report = credit_report(self.tape_header, original, later)
        self.assertEqual(report['matching_award_totals_before_first_difference'], 1)
        self.assertIsNone(report['first_different_award_total'])
        self.assertFalse(report['exact'])


class CombinedScoreAndPictureTest(unittest.TestCase):
    def check(self, native_award, pictures, **limits):
        award = Award(21, 1, 2, 30)
        original = Credit(ship=1, awards=[award], picture_differences=pictures)
        native = Credit(ship=1, awards=[native_award])
        with TemporaryDirectory() as tmp:
            replay = Path(tmp) / 'inputs.tdr'
            replay.write_bytes(AwardComparisonTest.tape_header + bytes(4))
            args = Namespace(replay=replay, core=None, bios=None, rom=None, cartridge=None, binary=None,
                             output=None, picture_range=[(20, 21, 1)], **limits)
            with patch('stv_player_score.native_credit', return_value=native), \
                 patch('stv_player_score.cartridge_credit', return_value=original), redirect_stdout(io.StringIO()):
                return compare(args)

    def test_requested_picture_after_credit_keeps_its_own_score_sample(self):
        from PIL import Image

        # Choose the pilot, enter Stage 1, lose the credit, then show the ranking.
        scenes = (0x0a00, 0x0602, 0x0700, 0x0b00)
        cabinet = Mock(pads=[set(), set()])
        cabinet.read.side_effect = [v.to_bytes(2, 'big') for scene in scenes for v in (scene, 0x0100)]
        cabinet.read32.side_effect = lambda address: 40 if address == 0x060bda30 else 0

        data = b'TDRP\x01\x01' + (4).to_bytes(4, 'little') + bytes(4)
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            reference = Image.new('RGB', (4, 4))
            desktop = reference.copy()
            reference.putpixel((2, 3), (0, 0, 255))
            desktop.save(folder / 'shot-4.png')
            with patch('stv_player_score.original_cabinet', return_value=nullcontext(cabinet)), \
                 patch('stv_player_score.cartridge_frame', return_value=reference):
                original = cartridge_credit(None, None, None, data, 4, folder, picture_fields={4})
            self.assertEqual(original.ending_refresh, 3)
            self.assertEqual(original.picture_differences, {4: 1})
            sample, bounds = original.first_picture_difference
            self.assertEqual((sample.field, sample.scene, bounds), (4, 0x0b00, (2, 3, 3, 4)))
            native = Credit(ship=1, awards=original.awards, picture_samples={4: sample._replace(tick=8)})
            replay = folder / 'route.tdr'
            replay.write_bytes(data)
            args = Namespace(replay=replay, core=None, bios=None, rom=None, cartridge=None, binary=None,
                             output=folder / 'result.json', picture_range=[(4, 4, 1)], require_exact_awards=1)
            with patch('stv_player_score.native_credit', return_value=native), \
                 patch('stv_player_score.cartridge_credit', return_value=original), redirect_stdout(io.StringIO()):
                self.assertTrue(compare(args))
            first = json.loads(args.output.read_text())['pictures']['first_difference']
            self.assertEqual(first['bounds_inclusive'], dict(left=2, top=3, right=2, bottom=3))
            self.assertEqual(first['original'], dict(scene=0x0b00, score=40, stage=None, update=0))
            self.assertEqual(first['native']['update'], 8)

    def test_update_and_pixel_limits_apply_together(self):
        award = Award(21, 1, 2, 30)
        limits = dict(require_exact_awards=1, require_exact_pictures=1, max_differing_pixels=4)
        self.assertTrue(self.check(award, {20: 0, 21: 4}, **limits))
        self.assertFalse(self.check(award, {20: 0, 21: 5}, **limits))
        self.assertFalse(self.check(award, {20: 0}, require_exact_awards=1, max_differing_pixels=0))
        self.assertTrue(self.check(award, {20: 0, 21: 0}, require_exact_awards=1, max_differing_pixels=0))
        late = award._replace(update=3)
        self.assertFalse(self.check(late, {20: 0, 21: 4}, **limits))
        self.assertTrue(self.check(late, {20: 0, 21: 4}, require_awards_on_refresh=1, max_differing_pixels=4))


if __name__ == '__main__':
    unittest.main()
