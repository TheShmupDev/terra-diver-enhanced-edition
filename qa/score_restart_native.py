"""Isolated ST-V restart and high-score regression on a built macOS Ninja tree.

Run with the ST-V build directory and cartridge path. Only the temporary copy
has the frame probe and local HTTP fixture. Never distribute that executable.
"""
import os
from pathlib import Path
import shlex
import subprocess
import sys
from tempfile import TemporaryDirectory


# Exercise the real settings, Restart action, HUD lookup, IPC reader and renderer.
# Use a synthetic total only in the isolated fixture. No replay is submitted.
PROBE = r'''
    {
        using namespace terra_hud_stock;
        static bool sent = false;
        if (!sent && hud_playing() && sat_vblanks() > 3350) {
            const auto level = terra_difficulty::score_level(true);
            if (level == 4 && online_best == score_digits(3895540)) {
                if (std::filesystem::exists("before")) throw std::runtime_error("Restart stayed at 4");
                std::ofstream("before") << sat_vblanks();
                choose(M_DIFFICULTY, 0);
                terra_scores::poll_personal_best();
                if (terra_difficulty::selected() != 1 || terra_difficulty::score_level(true) != 4 ||
                    online_best != score_digits(3895540)) throw std::runtime_error("Pending level applied early");
                sent = true;
                menu_activate(M_RESTART);
            } else if (level == 1 && std::filesystem::exists("queried-level1")) {
                if (!std::filesystem::exists("before") || online_best != ScoreDigits{})
                    throw std::runtime_error("Stale best after restart");
                const auto msg = setup::live_rank_notice(1121760,1,"Test Pilot",false,true,level,enhanced::scoring_mask());
                std::ofstream("score-toast-123.txt",std::ios::binary) << score_notice::encode(msg);
                sent = true;
            }
        }
        if (!g_notices.empty() && g_notice_until != Clock::time_point{}) {
            const auto& msg = g_notices.front();
            const auto card = score_notice::present(msg.icon,msg.text);
            if (card.heading != "NEW BEST!" || card.number != "1,121,760" || card.rank != "#1")
                throw std::runtime_error("Wrong native card");
            std::ofstream("rendered") << card.subtitle;
            menu_activate(M_QUIT);
        }
    }
'''


def fixture(build, work):
    commands = subprocess.check_output(['ninja', '-t', 'commands', 'TerraDiverSTV'],
                                       cwd=build, text=True).splitlines()
    link = shlex.split(commands[-1].removeprefix(': && ').removesuffix(' && :'))
    for suffix in ('setup/system_curl.cpp', 'host.cpp'):
        cmd, = [shlex.split(row) for row in commands if ' -MD ' in row and suffix in row]
        source = build / cmd[-1]
        target = work / source.name
        if suffix == 'host.cpp':
            text = source.read_text()
            marker = '    terra_scores::draw();'
            assert text.count(marker) == 1
            target.write_text(text.replace(marker, marker + PROBE))
        else:
            target.write_text(Path(__file__).with_name('board_replay_curl_fixture.cpp').read_text())
        obj = target.with_suffix('.o')
        subprocess.run([*cmd[:cmd.index('-MD')], '-iquote', source.parent, '-o', obj, '-c', target],
                       check=True, cwd=build)
        link[link.index(cmd[cmd.index('-o') + 1])] = str(obj)
    exe = work / 'fixture'
    link[link.index('-o') + 1] = str(exe)
    subprocess.run(link, check=True, cwd=build)
    return exe


def check(build, cartridge, work):
    exe = fixture(build, work)
    route = work / 'response'
    route.write_text(r'''#!/bin/sh
echo "$1" >> calls
case "$1" in
 *'edition=arcade&board=combined&settings=all&scoring_fixes=off&difficulty=4&verification=verified'*)
   printf 'TDS8\t0\n1\t1\t0\t1\t-\tTest Pilot\t3,895,540\tarcade\tDifficulty 4\n200';;
 *'edition=arcade&board=combined&settings=all&scoring_fixes=off&difficulty=1&verification=verified'*)
   touch queried-level1
   printf 'TDS8\t0\n200';;
 *) printf '503';;
esac
''')
    route.chmod(0o700)
    ini = work / 'settings.ini'
    ini.write_text('[display]\nvsync = off\ncrt_filter = off\n[game]\narcade_difficulty = 4\nscoring_fixes = false\n')
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy', SDL_RENDER_DRIVER='software',
               HOME=str(work), CFFIXED_USER_HOME=str(work), TERRA_QA_WATCH=str(route),
               TERRA_PILOT_NAME='Test Pilot', TERRA_SCORE_TOAST='score-toast-123.txt')
    subprocess.run([exe, '--unified-arcade', '--cartridge', cartridge, '--settings', ini, '--save', '-',
                    '--input', '1950:X,1960:,2050:START,2060:,2180:RIGHT,2190:,2300:A,2310:,2700:A,2800:',
                    '--clock', '1997-01-28T12:00:00', '--out', work, '--vblanks', '4050'],
                   env=env, cwd=work, check=True, timeout=220)
    calls = (work / 'calls').read_text().splitlines()
    assert [url.split('&difficulty=')[1].split('&')[0] for url in calls] == ['4', '1', '1'], calls
    assert (work / 'rendered').read_text() == 'ST-V Arcade · Difficulty 1 · Original scoring'
    print('PASS ST-V 4 to 1 restart, verified HI-SCORE scope and rendered first best.')


if __name__ == '__main__':
    with TemporaryDirectory() as directory:
        check(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]).resolve(strict=True), Path(directory))
