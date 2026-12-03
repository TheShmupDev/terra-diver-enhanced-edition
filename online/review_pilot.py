"""Release a reserved legacy pilot to its reviewed owner using one recovery code."""
import argparse
from contextlib import closing
import os
from pathlib import Path
import secrets
import time

import pilots
import service


def grant(db, name, reviewed_ids, reason, destination):
    db.execute("BEGIN IMMEDIATE")
    p = db.execute("SELECT * FROM pilots WHERE name=?", (name,)).fetchone()
    if not p or p["credential"] or p["recovery"]:
        raise ValueError("Choose an unclaimed, reserved pilot.")
    rows = [r[0] for r in db.execute("SELECT id FROM runs WHERE pilot_id=? ORDER BY id", (p["id"],))]
    if not rows or rows != sorted(reviewed_ids) or not reason.strip():
        raise ValueError("Review every replay assigned to this legacy name and record the ownership evidence.")
    code = secrets.token_hex(16)
    with os.fdopen(os.open(destination, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as out:
        out.write(code + "\n")
    db.execute("UPDATE pilots SET recovery=? WHERE id=?", (pilots.digest(code), p["id"]))
    db.execute("INSERT INTO pilot_reviews VALUES(?,?,?,?)", (p["id"], int(time.time()), " ".join(rows), reason))


def move_reviewed_runs(db, old_name, new_name, reviewed_ids, reason):
    """Correct misattributed legacy runs without transferring other players' scores."""
    db.execute("BEGIN IMMEDIATE")
    source = db.execute("SELECT * FROM pilots WHERE name=?", (old_name,)).fetchone()
    target = db.execute("SELECT id,name FROM pilots WHERE name=?", (new_name,)).fetchone()
    if not source or source["credential"] or source["recovery"] or not target or source["id"] == target["id"]:
        raise ValueError("Choose an unclaimed source and a different existing destination pilot.")
    if not reason.strip() or not reviewed_ids or len(set(reviewed_ids)) != len(reviewed_ids):
        raise ValueError("Supply the reviewed replay IDs and the ownership evidence.")
    for key in reviewed_ids:
        changed = db.execute("UPDATE runs SET pilot_id=?,pilot=? WHERE id=? AND pilot_id=?",
                             (target["id"], target["name"], key, source["id"])).rowcount
        if changed != 1:
            raise ValueError("A reviewed replay does not belong to the source pilot.")
        db.execute("DELETE FROM score_placements WHERE run_id=?", (key,))
    db.execute("INSERT INTO pilot_reviews VALUES(?,?,?,?)",
               (target["id"], int(time.time()), " ".join(reviewed_ids), f"Moved from {source['id']}: {reason}"))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("name")
    cli.add_argument("--reviewed-run", action="append")
    cli.add_argument("--reason")
    cli.add_argument("--code-file", type=Path)
    cli.add_argument("--move-to", help="Correct the listed legacy runs to this existing pilot")
    args = cli.parse_args()
    with closing(service.connect()) as db, db:
        if args.move_to:
            if not args.reviewed_run or not args.reason or args.code_file:
                cli.error("--move-to requires reviewed runs and a reason.")
            move_reviewed_runs(db, args.name, args.move_to, args.reviewed_run, args.reason)
        elif args.reviewed_run and args.reason and args.code_file:
            grant(db, args.name, args.reviewed_run, args.reason, args.code_file)
        elif any((args.reviewed_run, args.reason, args.code_file)):
            cli.error("Supply the reviewed runs, reason and new code-file path together.")
        else:
            for row in db.execute("SELECT runs.id,score,status FROM runs JOIN pilots ON pilots.id=runs.pilot_id WHERE pilots.name=?", (args.name,)):
                print(*row)
