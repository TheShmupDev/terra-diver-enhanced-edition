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

    def add(key, pilot, points, version, flags=0, status="ranked"):
        # In stock v1 this 07 is the first event byte, not fixed-mode evidence.
        tape = b"TDRP" + bytes([version, flags]) + bytes(4) + b"\x07"
        db.execute("INSERT INTO runs VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                   (key, flags, pilot, pilot, 1, db.total_changes, status, points, points, 5 if not flags else 4, 2, tape))

    add("a-stock", "Pilot A", 1000, 1)
    add("a-stock-old", "Pilot A", 750, 1)
    add("b-stock", "Pilot B", 800, 1)
    add("a-fixed", "Pilot A", 3000, 4)
    add("b-fixed", "Pilot B", 2500, 4)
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
    combined = frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="on")
    assert [(row["id"], row["scoring_mask"], row["place"]) for row in combined] == [
        ("legacy-partial", 1, 1), ("enhanced", 7, 1)]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="on", arcade_mask=1)] == ["legacy-partial"]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, scoring_fixes="off")] == ["legacy-zero"]
    assert [row["id"] for row in frontend.score_rows(db, "arcade", "all", 20, settings="original",
                                                      scoring_fixes="off")] == ["legacy-zero"]
    for compact in (False, True):
        page = frontend.rankings(db, "edition=saturn&difficulty=all", top_ten=compact)
        assert 'aria-label="Scoring fixes"' in page and "a-stock" in page and "a-fixed" not in page
        assert '<summary>What are scoring fixes?</summary>' in page and "caps each bonus at 32,000" in page
        assert "Some older Arcade runs" not in page
        page = frontend.rankings(db, "edition=saturn&scoring_fixes=on&verification=verified", top_ten=compact)
        assert 'aria-current="page">On</a>' in page and "a-stock" not in page and "a-fixed" in page
        assert 'name="scoring_fixes" value="on"' in page
        page = frontend.rankings(db, "edition=stv", top_ten=compact)
        assert "legacy-zero" in page and "legacy-partial" not in page and ">Arcade (" in page
        page = frontend.rankings(db, "edition=enhanced", top_ten=compact)
        assert "legacy-zero" not in page and "legacy-partial" in page and "Scoring fixes on (partial): bonus step fix" in page
        assert "Some older Arcade runs" in page
    history = frontend.pilot_history(db, {"id":"Pilot A","name":"Pilot A"}, "")
    assert "Scoring fixes on" in history and "Scoring fixes off" in history and "1,000" in history
    print("Merged Arcade and Saturn groups, exact-mask positions, old launcher compatibility and new board filters passed.")


if __name__ == "__main__":
    main()
