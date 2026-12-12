"""Replay the G2 trench coordinates through SDL and inspect the contact transitions."""
import math
import os
from pathlib import Path
import subprocess
import sys

from gameplay import check, run, state


def sequence(events, prefix=None, frames=0):
    lines = list(events.strip().splitlines())
    if prefix:
        lines.extend(f"{2*i} sample {prefix}-{i:03d}" for i in range(frames))
    return "\n".join(sorted(lines, key=lambda line: int(line.split()[0]))) + "\n"


def video(directory, prefix, frames):
    folder = directory / "videos"
    folder.mkdir(exist_ok=True)
    output = folder / f"{prefix}.mp4"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", "30", "-i",
                    str(directory / "screenshots" / f"{prefix}-%03d.png"),
                    "-frames:v", str(frames), "-c:v", "libx264", "-threads", "2",
                    "-crf", "19", "-pix_fmt", "yuv420p", str(output)], check=True, timeout=60)
    subprocess.run(["ffmpeg", "-v", "error", "-i", str(output), "-f", "null", "-"],
                   check=True, timeout=30)


def main(app, directory):
    for child in ("screenshots", "logs", "replays"):
        (directory / child).mkdir(parents=True, exist_ok=True)
    rig = ("--debug-rig", "bodies,contacts,com")
    raised = sequence("""
0 mouse -462 0
11 sample raised-start
15 key V down
16 key V up
61 sample on-rim
91 sample top-stable
92 key S down
136 key S up
151 sample left-rim
152 quit
""", "raised", 76)
    log, shots = run(app, directory, "raised", raised, "--start", "-.672,-1.823,-.558", *rig)
    start = state(shots, "raised-start")
    top = state(shots, "top-stable")
    check("Landing=obstacle-top" in log and top["support"] == "feet" and
          top["feet"][1] - start["feet"][1] > .9 and top["feet"][0] < -1.4,
          "The reported near-completion failure lands on the rim and keeps its progress")
    path = [state(shots, f"raised-{i:03d}")["feet"] for i in range(46)]
    check(max(math.dist(a,b) for a,b in zip(path,path[1:])) < .19 and
          max(b[0]-a[0] for a,b in zip(path,path[1:])) < .015 and
          state(shots, "left-rim")["feet"][0] > top["feet"][0] + .65,
          "The rig crosses continuously, stays on top and walks out under input")
    video(directory, "raised", 76)

    ledge = sequence("""
0 mouse 5 0
12 sample tread-start
15 key V down
16 key V up
42 sample tread-lift
100 sample tread-rest
103 key D down
126 key D up
142 sample tread-walk
144 quit
""")
    log, shots = run(app, directory, "platform-step", ledge, "--scene", "weathered",
                     "--start", "-1.042,-.038,.702", *rig)
    top = state(shots, "tread-rest")
    check("landing=raised" in log and "style=step-over" in log and
          "Landing=obstacle-top" in log and top["support"] == "feet" and
          abs(top["feet"][1]-.28) < .015 and -.40 < top["feet"][2] < .30 and
          abs(state(shots, "tread-walk")["feet"][0]-top["feet"][0]) > .40,
          "V takes one short step onto the near tread and restores control on the deck")
    walk = "0 key W down\n47 key W up\n95 sample walked-on\n97 quit\n"
    log, shots = run(app,directory,"platform-walk",walk,"--scene","weathered",
                     "--start","-1.042,-.038,1.1")
    check("style=step-over" in log and "Take-off" not in log and
          state(shots,"walked-on")["support"] == "feet" and
          abs(state(shots,"walked-on")["feet"][1]-.28)<.015,
          "Walking into the low deck mounts it without a jump or a run-up")

    approach = sequence("""
0 mouse -500 0
10 key V down
11 key V up
18 key S down
21 key S up
30 sample declined
31 key W down
35 key V down
36 key V up
37 sample reposition
70 sample crossing
100 key W up
124 sample far-side
125 quit
""")
    log, shots = run(app, directory, "sandbags", approach, "--start", "-10.336,-1.901,-1.638", *rig)
    check("Approach cancelled" in log and "Approach needed" in log and
          state(shots, "declined")["feet"][0] > -10.37 and
          log.count("Accepted rise") == 1 and "Landing=far-side" in log and
          state(shots, "far-side")["feet"][0] < -12,
          "The tall sandbag needs a player-driven approach and a reachable crossing")

    recovery = sequence("""
0 mouse 524 0
16 key W down
16 key Left_Shift down
30 key V down
31 key V up
36 key W up
36 key Left_Shift up
49 sample bracing
95 sample regained
98 key C down
99 key C up
105 sample crouched-again
110 key C down
111 key C up
130 key Space down
131 key Space up
139 sample jumped-again
180 key A down
215 sample moving-again
216 quit
""")
    log, shots = run(app, directory, "recovery", recovery, *rig)
    check(state(shots, "bracing")["state"] == "recovering" and
          "Supported release" in log and state(shots, "regained")["state"] == "standing" and
          state(shots, "crouched-again")["state"] == "crouching" and
          state(shots, "jumped-again")["state"] in ("jumping","airborne") and
          state(shots, "moving-again")["speed"] > 1.2,
          "A grounded brace releases stance, jump and movement input")

    roof = sequence("""
0 resize 800 450
0 mouse -524 0
11 sample bank
15 key W down
49 sample apron
85 sample roof
133 sample far-apron
155 key W up
159 sample far-bank
163 key S down
307 key S up
329 sample returned
330 quit
""", "roof", 165)
    log, shots = run(app, directory, "bunker-roof", roof,
                     "--start", "4.98,-.10,-15.81", *rig)
    path = [state(shots, f"roof-{i:03d}") for i in range(165)]
    check(all(shot["support"] == "feet" for shot in path) and
          state(shots, "roof")["feet"][0] < 3 and
          state(shots, "far-bank")["feet"][0] < .40 and
          state(shots, "returned")["feet"][0] > 4.8 and
          "[state-invalid]" not in log and "Restoring player" not in log,
          "The player walks across both southern roof panels and returns without getting wedged")
    check(max(math.dist(a["feet"], b["feet"]) for a, b in zip(path, path[1:])) < .16,
          "The roof-to-bank joins preserve continuous tracking")
    video(directory, "roof", 165)


if __name__ == "__main__":
    os.environ.setdefault("LP_NUM_THREADS", "8")
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
