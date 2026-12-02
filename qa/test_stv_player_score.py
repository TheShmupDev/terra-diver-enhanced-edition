"""Check JUET credit outcomes at the transition out of playable Stage 6."""
import unittest

from stv_player_score import Award, Credit, Sample, StageClear


def play_stages(count):
    credit = Credit()
    credit.observe(Sample(1, 0x0a00, 0, 0, 0, 0))
    for index in range(count):
        credit.observe(Sample(index + 2, 0x0602, index * 100, index, 1, 0x0300))
    return credit


class CreditEndingTest(unittest.TestCase):
    def test_ending_after_stage_index_advances(self):
        credit = play_stages(6)
        credit.observe(Sample(108507, 0x0604, 4290670, 6, 0, 0x0300))
        credit.observe(Sample(108508, 0x0500, 4290670, 6, 0, 0x0300))
        self.assertEqual(credit.outcome, 'stage 6 cleared')
        self.assertEqual(credit.clears[-1], StageClear(6, 108508, 4290670))
        self.assertEqual(credit.awards[-1].stage, 6)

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


if __name__ == '__main__':
    unittest.main()
