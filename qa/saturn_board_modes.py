"""Verify independent Saturn placements and compatible board filters without live scores."""
from pathlib import Path
import sqlite3
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "online"))
import frontend


def main():
    db = sqlite3.connect(":memory:")
    db.row_factory = sqlite3.Row
    db.executescript("""CREATE TABLE runs(id TEXT, flags INTEGER, pilot TEXT, pilot_id TEXT,
        ship INTEGER, created INTEGER, status TEXT, score INTEGER, reported_score INTEGER,
        difficulty INTEGER, stage_reached INTEGER, tape BLOB)""")

    def add(key, pilot, points, version, flags=0, status="ranked", ship=1):
        # In stock v1 this 07 is the first event byte, not fixed-mode evidence.
        tape = b"TDRP" + bytes([version, flags]) + bytes(4) + b"\x07"
        db.execute("INSERT INTO runs VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                   (key, flags, pilot, pilot, ship, db.total_changes, status, points, points, 5 if not flags else 4, 2, tape))

    add("a-stock", "Pilot A", 1000, 1)
    add("a-stock-old", "Pilot A", 750, 1, ship=4)
    add("b-stock", "Pilot B", 800, 1)
    add("a-fixed", "Pilot A", 3000, 4)
    add("b-fixed", "Pilot B", 2500, 4)
    add("a-fixed-old", "Pilot A", 2900, 4, ship=3)
    add("a-fixed-pending", "Pilot A", 4000, 4, status="queued")
    add("arcade", "Pilot C", 5000, 3, 1)
    add("enhanced", "Pilot D", 6000, 2, 65)

    def rows(fixes="all", pending=False):
        return [(r["id"], r["place"], r["saturn_fixed"]) for r in frontend.score_rows(
            db, "saturn", "all", 20, include_pending=pending, scoring_fixes=fixes)]

    assert rows() == [("a-fixed", 1, 1), ("b-fixed", 2, 1), ("a-stock", 1, 0), ("b-stock", 2, 0)]
    assert rows("off") == [("a-stock", 1, 0), ("b-stock", 2, 0)]
    assert rows("on") == [("a-fixed", 1, 1), ("b-fixed", 2, 1)]
    assert rows(pending=True)[0] == ("a-fixed-pending", 1, 1)
    assert rows(pending=True)[2:] == rows("off")
    for edition in ("stv", "enhanced"):
        assert len(frontend.score_rows(db, edition, "all", 20)) == 1
    try:
        rows("invalid")
    except ValueError:
        pass
    else:
        raise AssertionError("Invalid selector did not fail")

    launcher = frontend.launcher_rankings(db, "format=single-credit&edition=saturn")
    assert "a-stock" in launcher and "a-fixed" not in launcher and "Scoring fixes" not in launcher
    launcher = frontend.launcher_rankings(db, "format=single-credit&edition=saturn&scoring_fixes=all")
    assert "a-stock" in launcher and "a-fixed" in launcher and "Scoring fixes on" in launcher and "Scoring fixes off" in launcher
    add("legacy-zero", "Pilot C", 5200, 2, 65)
    db.execute("UPDATE runs SET tape=? WHERE id='legacy-zero'", (b"TDRP\x02\x41"+bytes(4)+b"\x18",))
    add("legacy-partial", "Pilot C", 9000, 2, 65)
    db.execute("UPDATE runs SET tape=? WHERE id='legacy-partial'", (b"TDRP\x02\x41"+bytes(4)+b"\x19",))
    add("p2-on-best", "Pilot A", 7100, 2, 65, ship=4)
    add("p2-off-best", "Pilot A", 6200, 1, 1, ship=2)
    add("p2-on-old", "Pilot A", 6100, 2, 65, ship=2)
    add("p2-off-old", "Pilot A", 6100, 1, 1, ship=1)
    combined = frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="on")
    assert [(row["id"], row["scoring_mask"], row["place"]) for row in combined] == [
        ("legacy-partial", 1, 1), ("p2-on-best", 7, 2), ("enhanced", 7, 3)]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="on", arcade_mask=1)] == ["legacy-partial"]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="off")] == ["p2-off-best", "legacy-zero"]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, settings="original",
                                                      scoring_fixes="off")] == ["p2-off-best", "legacy-zero"]
    winners = {r["id"] for ed in ("arcade", "saturn") for r in frontend.score_rows(db, ed, "all", 50)
               if r["pilot"] == "Pilot A"}
    assert winners == {"a-stock", "a-fixed", "p2-on-best", "p2-off-best"}
    assert not frontend.score_rows(db, "saturn", "oubu", 20, scoring_fixes="off")
    pilot_a = frontend.pilot_history(db, {"id": "Pilot A", "name":"Pilot A"}, "")
    assert pilot_a.count("Category best") == 4
    for replay in (*winners, "a-stock-old", "a-fixed-old", "p2-on-old", "p2-off-old"):
        assert f"/r/{replay}" in pilot_a
    for compact in (False, True):
        page = frontend.rankings(db, "edition=saturn&difficulty=all", top_ten=compact)
        assert 'aria-label="Scoring fixes"' in page and "a-stock" in page and "a-fixed" not in page
        assert '<summary>What are scoring fixes?</summary>' in page and "caps each bonus at 32,000" in page
        assert "Some older Arcade runs" not in page
        page = frontend.rankings(db, "edition=saturn&scoring_fixes=on&verification=verified", top_ten=compact)
        assert 'aria-current="page">On</a>' in page and "a-stock" not in page and "a-fixed" in page
        assert 'name="scoring_fixes" value="on"' in page
        page = frontend.rankings(db, "edition=arcade&scoring_fixes=on&ship=oubu&difficulty=4&verification=verified&settings=bonus-step", top_ten=compact)
        assert 'edition=saturn&amp;scoring_fixes=on&amp;verification=verified&amp;ship=oubu&amp;difficulty=4#rankings' in page
        assert 'edition=arcade&amp;scoring_fixes=off&amp;verification=verified&amp;ship=oubu&amp;difficulty=4#rankings' in page
        assert 'board-active-filters' in page and 'Verified only' in page
        assert 'leaderboard.js?v=5' in page and 'board-status' in page
        page = frontend.rankings(db, "edition=stv", top_ten=compact)
        assert "legacy-zero" in page and "legacy-partial" not in page and ">Arcade (" in page
        page = frontend.rankings(db, "edition=enhanced", top_ten=compact)
        assert "legacy-zero" not in page and "legacy-partial" in page and "Scoring fixes on (partial): bonus step fix" in page
        assert "Some older Arcade runs" not in page
        for edition, arcade, saturn in (("arcade", 5, 4), ("saturn", 5, 4)):
            for mode in ("off", "on"):
                for filters in ("", "&ship=oubu&verification=verified&difficulty=7"):
                    board = frontend.rankings(db, f"edition={edition}&scoring_fixes={mode}{filters}", top_ten=compact)
                    assert f">Arcade ({arcade})</a>" in board
                    assert f">Saturn ({saturn})</a>" in board
    history = frontend.pilot_history(db, {"id":"Pilot A","name":"Pilot A"}, "")
    assert "Scoring fixes on" in history and "Scoring fixes off" in history and "1,000" in history
    print("Merged Arcade and Saturn groups, exact-mask positions, old launcher compatibility and new board filters passed.")


if __name__ == "__main__":
    main()
