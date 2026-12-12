"""Exercise Gameplay Foundation 1 through SDL input and retain video evidence."""
import argparse
import math
from collections import defaultdict
import os
import shutil
from pathlib import Path
import subprocess
import tempfile

from gameplay import check, sample


def fields(log, label, name):
    line = next(line for line in log.splitlines() if line.startswith(f"[{label}] {name} "))
    return dict(entry.split("=") for entry in line.split()[2:])


def run(app, root, case, actions, end, *, args=(), clip=0, extent=(800, 450)):
    folder = root / case
    folder.mkdir(parents=True, exist_ok=True)
    replay = folder / "input.replay"
    timeline = defaultdict(list)
    width, height = extent
    timeline[0].append(f"resize {width} {height}")
    samples = set()
    for line in actions.strip().splitlines():
        if not line.strip():
            continue
        frame, event = line.split(maxsplit=1)
        if event.startswith("sample "):
            samples.add(int(frame))
        timeline[int(frame)].append(event)
    if clip:
        for number, frame in enumerate(range(0, end, clip)):
            if frame not in samples:
                timeline[frame].append(f"sample movie-{number:04d}")
    timeline[end].append("quit")
    replay.write_text("".join(f"{frame} {event}\n" for frame in sorted(timeline)
                              for event in timeline[frame]), encoding="utf-8")
    en = os.environ.copy()
    en.setdefault("SDL_VIDEO_DRIVER", "offscreen")
    en.setdefault("EGL_PLATFORM", "surfaceless")
    en.setdefault("LP_NUM_THREADS", "8")
    logpath = folder / "input.log"
    with tempfile.TemporaryDirectory(prefix="bitfront-foundation-") as temporary:
        frames = Path(temporary)
        with logpath.open("w", encoding="utf-8") as output:
            result = subprocess.run([str(app), "--scene", "battlefield", *args,
                                     "--replay", str(replay), "--capture-dir", str(frames)],
                                    env=en, stdout=output, stderr=subprocess.STDOUT, timeout=210)
        log = logpath.read_text()
        check(result.returncode == 0 and "[error]" not in log and
              "Resources released status=0" in log, f"{case} exits cleanly")
        for png in frames.glob("*.png"):
            if not png.name.startswith("movie-"):
                shutil.move(png, folder / png.name)
        if clip:
            for number, frame in enumerate(range(0, end, clip)):
                if frame in samples:
                    named = next(e[7:] for e in timeline[frame] if e.startswith("sample "))
                    (frames / f"movie-{number:04d}.png").symlink_to(folder / f"{named}.png")
            video = folder / "playback.mp4"
            subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", str(60/clip),
                            "-i", str(frames / "movie-%04d.png"), "-an", "-c:v", "libx264",
                            "-threads", "2", "-preset", "fast", "-crf", "22", "-pix_fmt",
                            "yuv420p", "-movflags", "+faststart", str(video)], check=True)
            subprocess.run(["ffmpeg", "-loglevel", "error", "-i", str(video),
                            "-f", "null", "-"], check=True)
    check("[state-invalid]" not in log, f"{case} preserves the locomotion state invariants")
    return log


ROUTE = """
1 sample south-floor
3 key W down
3 key Left_Shift down
155 sample south-ramp
370 sample field-route
1045 sample depot-arrival
1140 sample depot-courtyard
2000 sample north-approach
2241 sample north-ramp
2259 sample north-trench
2260 key W up
2260 key Left_Shift up
2267 mouse 527 6
2291 sample north-trench-lining
"""

CONTROLS = """
4 sample rest
10 key Left_Alt down
10 mouse 450 40
31 sample first-free
32 key W down
32 key Left_Shift down
87 sample forward
88 key W up
88 key S down
93 sample reversing
142 sample backward-shift
143 key Left_Shift up
158 sample backward-walk
159 key A down
190 sample backward-left
191 key A up
191 key D down
191 key Left_Shift down
225 sample backward-right-shift
226 key S up
253 sample right-strafe
254 key D up
254 key A down
280 sample left-strafe
281 key A up
281 key Left_Shift up
281 key Left_Alt up
322 sample recentered
323 key Right_Alt down
323 mouse -360 60
346 sample right-alt
347 focus lost
348 mouse -400 30
348 key Left_Alt down
375 sample focus-reset
376 focus gained
377 mouse 90 -25
401 sample normal-mouse
402 key Left_Alt down
402 mouse 90 0
402 key Left_Alt up
402 mouse -35 0
429 sample rapid
432 mouse -55 0
444 key W down
444 key Left_Shift down
501 sample before-turn
502 mouse 1047 0
503 sample turned
521 key W up
521 key Left_Shift up
"""

STANCE = """
8 sample idle
9 key W down
42 sample walking
43 key Left_Shift down
78 sample running
79 key W up
79 key Left_Shift up
98 key Q down
130 sample lean-left
131 key Q up
132 key E down
161 sample lean-right
162 key E up
176 key C down
177 key C up
204 sample crouching
205 key Z down
206 key Z up
243 sample prone
244 key Z down
245 key Z up
287 key Space down
288 key Space up
303 sample jumping
325 sample landing
353 sample settled
"""

RECOVERY = """
0 mouse 524 0
16 key W down
16 key Left_Shift down
29 sample approach
30 key V down
31 key V up
34 sample hand-off
36 key W up
36 key Left_Shift up
49 sample recovering
79 sample getting-up
118 sample recovered
"""


def walkthrough(app, root):
    route = run(app, root / "environment", "walkthrough", ROUTE, 2294, clip=8,
                args=("--character", "off"), extent=(640, 360))
    check("separation=150.00 m" in route and
          sample(route, "south-floor")["feet"][2] == 75 and
          abs(sample(route, "depot-courtyard")["feet"][2]) < 2 and
          sample(route, "north-trench")["feet"][2] < -75 and
          all(sample(route, name)["support"] == "feet" for name in
              ("south-ramp", "field-route", "depot-arrival", "depot-courtyard",
               "north-approach", "north-trench")),
          "Keyboard replay traverses both trench positions and the central courtyard")



def controls(app, root):
    control = run(app, root / "camera", "first-person", CONTROLS, 524,
                  args=("--start", "-6,.22,47"), clip=4)
    state = lambda name: sample(control, name)
    camera = lambda name: fields(control, "camera-sample", name)
    check(state("first-free")["yaw"] > 1.3 and camera("first-free")["alt"] == "1"
          and abs(float(camera("first-free")["character_yaw"])) < .001,
          "Left Alt turns the first-person camera independently")
    check(state("forward")["speed"] > 3.8 and state("forward")["velocity"][2] < -3.8
          and abs(state("forward")["velocity"][0]) < .01,
          "Forward sprint stays in the character direction during free-look")
    check(state("backward-shift")["velocity"][2] > 1 and
          abs(state("backward-shift")["speed"] - state("backward-walk")["speed"]) < .03
          and state("reversing")["state"] != "running",
          "Shift does not accelerate backpedalling, including reversal")
    check(state("backward-left")["velocity"][0] < -1 and
          state("backward-right-shift")["velocity"][0] > 1 and
          state("backward-right-shift")["velocity"][2] > 1 and
          state("backward-right-shift")["speed"] < 2.4 and
          state("right-strafe")["velocity"][0] > 1 and state("left-strafe")["velocity"][0] < -1,
          "Backward diagonals and both strafe directions stay at walking pace")
    check(abs(state("recentered")["yaw"]) < .01 and camera("right-alt")["alt"] == "1" and
          camera("focus-reset")["alt"] == "0" and abs(state("focus-reset")["yaw"]) < .01 and
          abs(state("normal-mouse")["yaw"] - .27) < .015 and
          abs(state("rapid")["yaw"] - .165) < .015,
          "Alt release, focus interruption, re-entry and same-frame modifier transitions")
    check(state("before-turn")["speed"] > 3.8 and state("turned")["speed"] <= 2.06 and
          abs(float(camera("turned")["character_yaw"]) - math.pi) < .012 and
          state("turned")["state"] != "running",
          "A 180-degree turn during sprint caps inherited backwards momentum")

    orbit = run(app, root / "camera", "third-person", """
0 key F6 down
1 key F6 up
8 sample orbit-rest
9 key Left_Alt down
9 mouse 250 -165
40 sample wall-orbit
41 mouse -790 200
69 sample reverse-orbit
70 key Left_Alt up
103 sample orbit-reset
""", 105, args=("--start", "-10,-1.61,73.7"), clip=3)
    check(fields(orbit, "camera-sample", "wall-orbit")["third"] == "1" and
          abs(float(fields(orbit, "camera-sample", "wall-orbit")["character_yaw"])) < .01 and
          sample(orbit, "wall-orbit")["yaw"] > .70 and
          float(fields(orbit, "camera-sample", "wall-orbit")["boom"]) < 2.3 and
          math.remainder(sample(orbit, "reverse-orbit")["yaw"], math.tau) < -1.4 and
          abs(math.remainder(sample(orbit, "orbit-reset")["yaw"], math.tau)) < .05,
          "Third-person Alt orbit reverses and collision shortens the boom in a trench")



def character(app, root):
    for mode, mode_keys in (("first-person", ""), ("third-person", "0 key F6 down\n1 key F6 up\n")):
        pose = run(app, root / "character", mode, mode_keys + STANCE, 355,
                   args=("--start", "-6,.22,18"), clip=3)
        expected = {"idle": "standing", "walking": "walking", "running": "running",
                    "crouching": "crouching", "prone": "prone"}
        for name, wanted in expected.items():
            check(sample(pose, name)["state"] == wanted, f"{mode} presents {wanted}")
        check(sample(pose, "lean-left")["roll"] > 0 and sample(pose, "lean-right")["roll"] < 0
              and sample(pose, "jumping")["state"] in ("jumping", "airborne")
              and sample(pose, "landing")["state"] == "landing",
              f"{mode} presents both leans, jump and landing")
        for name in (*expected, "lean-left", "lean-right", "jumping", "landing"):
            grip = fields(pose, "character-sample", name)
            check(max(float(grip[key]) for key in ("left_socket_error", "right_socket_error")) < .01
                  and grip["view"] == mode.split("-")[0], f"{mode} {name} grips are attached")

        vault = run(app, root / "movement", f"{mode}-vault", mode_keys + """
8 sample before
11 key W down
39 key V down
40 key V up
45 sample traversal
64 sample after-vault
72 key W up
90 sample on-feet
""", 94, args=("--start", "3.84,.22,11.65"), clip=2)
        check("-> vaulting" in vault and sample(vault, "on-feet")["support"] == "feet"
              and sample(vault, "on-feet")["feet"][2] < 9.95,
              f"{mode} vaults the loading yard block and returns to foot support")

        recovery = run(app, root / "movement", f"{mode}-recovery",
                       mode_keys + RECOVERY, 122,
                       args=("--scene", "trench", "--character", "on"), clip=2)
        check(sample(recovery, "recovering")["state"] == "recovering" and
              sample(recovery, "recovered")["state"] == "standing" and
              fields(recovery, "character-sample", "recovering")["view"] == mode.split("-")[0],
              f"{mode} presents the retained supported-release and recovery fixture")

    material = run(app, root / "character", "materials", """
8 sample viewmodel
9 key F6 down
10 key F6 up
11 key Left_Alt down
11 mouse 815 40
42 sample uniform-and-prop
43 key F4 down
44 key F4 up
51 sample albedo
52 key F4 down
53 key F4 up
61 sample deformed-normals
62 key F4 down
63 key F4 up
70 sample roughness
""", 72, args=("--start", "-6,.22,9"), extent=(1152,648))
    check("View=normals" in material and "View=roughness" in material,
          "The character shares the world material and normal diagnostics")



def structures(app, root):
    for name, start, turn, direction in (
            ("south-dugout", "5,-1.61,76", 1047, 1),
            ("north-dugout", "-5,-1.61,-75.7", 0, -1)):
        log = run(app, root / "environment", name, f"""
0 mouse {turn} 0
18 sample entrance
20 key W down
128 sample sheltered
129 key W up
130 mouse {510 * direction} 30
155 sample fittings
""", 157, args=("--start", start, "--character", "off"), clip=4)
        sheltered = sample(log, "sheltered")
        check(abs(sheltered["feet"][2]) > 79 and sheltered["support"] == "feet",
              f"{name} admits the player through its reinforced entrance")

    log = run(app, root / "environment", "depot-interior", """
10 sample loading-yard
11 key W down
310 sample inside
311 key W up
312 mouse 410 -80
346 sample roof-and-walls
347 mouse -410 80
354 key A down
484 key A up
500 key W down
824 sample north-exit
""", 826, args=("--start", "5.60,.22,12.8", "--character", "off"), clip=5)
    check(sample(log, "inside")["feet"][2] < 6.2 and
          sample(log, "inside")["feet"][1] > .34 and
          sample(log, "north-exit")["feet"][2] < -6.6,
          "The depot has a walkable interior and a continuous path between both exits")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("evidence", type=Path)
    sections = {test.__name__: test for test in (walkthrough, controls, character, structures)}
    parser.add_argument("--section", choices=sections)
    options = parser.parse_args()
    selected = (sections[options.section],) if options.section else sections.values()
    for test in selected:
        test(options.app.resolve(), options.evidence.resolve())
