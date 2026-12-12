"""Exercise the articulated hitbox and stance lock through SDL input."""
import argparse
from pathlib import Path

from gameplay import check, height, run, state
from traversal import sequence, video


AIRBORNE = """\
0 resize 800 450
0 mouse 524 0
18 key W down
18 key Left_Shift down
22 key Space down
23 key Space up
25 sample jumped
26 key Z down
27 key Z up
39 sample after-z
43 key C down
44 key C up
53 sample after-c
74 key W up
74 key Left_Shift up
78 key S down
131 key S up
145 sample escaped
146 quit
"""


def crawl_case(name, toward, away):
    return f"""\
0 resize 800 450
7 sample initial
12 key Z down
13 key Z up
69 sample prone-start
70 key {toward} down
171 sample contact
174 mouse 85 22
179 sample turning
182 mouse -85 -22
211 sample held
212 key {toward} up
215 key {away} down
292 key {away} up
307 sample escaped
309 key C down
310 key C up
361 sample manual-crouch
362 quit
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--video", action="store_true")
    args = parser.parse_args()
    for directory in ("logs", "replays", "screenshots"):
        (args.evidence / directory).mkdir(parents=True, exist_ok=True)
    rig = ("--debug-rig", "bodies,colliders,contacts")

    log, frames = run(args.app.resolve(), args.evidence, "airborne-stance",
                      sequence(AIRBORNE, "airborne" if args.video else None, 73),
                      "--start", "2.3,-2.1,-10.5", *rig)
    if not args.baseline:
        airborne = [state(frames, name) for name in ("jumped", "after-z", "after-c")]
        check(all(p["support"] == "airborne" for p in airborne) and
              log.count("Stance input ignored without contact") == 2 and
              "Posture clearance target" not in log,
              "Airborne prone and crouch input leave the stance alone")
        escaped = state(frames, "escaped")
        check(escaped["state"] == "standing" and escaped["support"] == "feet" and
              escaped["feet"][0] < airborne[-1]["feet"][0] - 1.0,
              "The wall impact resolves to a landing and leaves movement available")
    if args.video:
        video(args.evidence, "airborne", 73)

    for name, start, toward, away, sign in (
        ("head", "0,-1.82,7.42", "W", "S", 1),
        ("legs", "0,-1.75,3.66", "S", "W", -1),
    ):
        replay = sequence(crawl_case(name, toward, away),
                          name if args.video else None, 181)
        log, frames = run(args.app.resolve(), args.evidence, name, replay,
                          "--scene", "trench", "--start", start, *rig)
        if not args.baseline:
            near = state(frames, "held")
            escaped = state(frames, "escaped")
            contact = state(frames, "contact")
            turning = state(frames, "turning")
            minimum_look_yaw = .14 if name == "head" else .055
            check(all(state(frames, tag)["state"] == "prone" for tag in
                      ("prone-start", "contact", "turning", "held", "escaped")) and
                  "Body contact" in log and near["speed"] < .1 and
                  abs(turning["yaw"] - contact["yaw"]) >
                      minimum_look_yaw and
                  (name != "head" or
                   abs(turning["pitch"] - contact["pitch"]) > .03),
                  f"The prone core stops at the wall and can turn at the {name}")
            if name == "legs":
                check(contact["speed"] > .5 and
                      contact["feet"][2] -
                          state(frames, "prone-start")["feet"][2] > .9,
                      "Limb contact does not block root movement before the core")
            check((escaped["feet"][2] - near["feet"][2]) * sign > .7 and
                  escaped["support"] == "feet" and
                  state(frames, "manual-crouch")["state"] == "crouching" and
                  height(state(frames, "manual-crouch")) > height(escaped) + .3 and
                  "Restoring player" not in log and "[state-invalid]" not in log,
                  f"The player clears {name} contact and crouches only after input")
        if args.video:
            video(args.evidence, name, 181)


if __name__ == "__main__":
    main()
