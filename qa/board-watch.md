# In-game replay watch

The pause menu's existing Online leaderboard accepts Up/Down and a mouse
wheel to focus a row. Enter/A or a row click opens a confirmation only for a
row with a replay, showing the
specific pilot, score and immutable ID. Before confirming, save a point if
you want to return to the current run. Esc/B or Back leaves the live credit
untouched, including while curl is in flight. Only the current engine's edition
can be played from this session. The other edition remains browseable. The
original game-over board's hold-Tab/R3 preview stays read-only.

The opt-in /api/leaderboard parameter replay_ids=1 adds one field before the
pilot name in TDC6; pending rows carry "-". It is generated from the same
canonical score query and preserves every original filter. The old TDC5
response and browser stay functional during either release order. A client
talking to an old server simply has no verified replay IDs to open.

Playback starts only after the selected immutable ID returns a bounded
verified HTTPS resource, its portable header/checksum/options match the
selected row and the running edition has its required media/packs. It cold
boots with the existing --play-replay route. Settings/presentation paths are
retained; state-resume, debugger, input scripts, live saves and score upload
flags are excluded. An abandoned partial credit is not newly queued on exit;
already completed/submitted credits are not revoked. Only this specific
confirmation action can abandon the credit.

On POSIX the executable replaces itself after releasing the previous engine.
On Windows the existing supervisor accepts one new typed action, consuming a
fixed file from its own isolated session folder once. It never accepts a
download-supplied executable, argv or path. Tested cold replacement is macOS on the 0.4.33 base, including a cancelled
valid response while downloading;
a real Windows supervisor/native input pass remains a release gate. Linux was
not exercised. Proof covers the ordinary and synthetic format paths, not an
exhaustive matrix of legacy converted Ōbu packs or broken user media races.

Tests:
- `python qa/board_replay_identity.py` (from a venv with online requirements)
- `python qa/saturn_bomb_leaderboard.py` (stock and fixes regressions)
- Make a QA-only native engine build substituting
  `qa/board_replay_curl_fixture.cpp` for `setup/system_curl.cpp`, then run
  `python qa/board_watch_native.py ENGINE OWNED_MEDIA arcade` (or `saturn`).
  It uses dummy SDL, isolated HOME and synthetic local tapes, never the public
  service. Do not package the test transport.
