# This test completely AI-written, btw
import hashlib
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib


CUBE = """\
0 sample cube-start
65 sample cube-turn
66 resize 800 500
80 sample cube-resized
115 key Escape down
"""

CONTROLS = """\
0 sample trench-start
4 mouse 0 50
18 sample trench-look
20 key F down
21 key F up
27 key W down
33 sample trench-accelerating
105 sample trench-walk
166 mouse 0 85
182 sample trench-contact
183 key W up
185 key V down
186 key V up
195 mouse 0 -85
199 sample step-first-leg
205 sample trench-vault
217 sample step-second-leg
222 sample trench-land
246 key C down
247 key C up
270 sample trench-crouch
271 key W down
299 sample trench-crouch-moving
300 key W up
314 key Z down
315 key Z up
347 sample trench-prone
348 key W down
396 sample trench-crawl
397 key W up
399 key Z down
400 key Z up
425 resize 800 450
433 sample trench-resized
435 key Escape down
"""

RUN = """\
0 key W down
0 key Left_Shift down
0 sample run-start
49 sample run-pace
50 key W up
50 key Left_Shift up
76 sample run-rest
78 quit
"""

# Route timings include the project's 4 m/s sprint, including
# the run-up before obstacles. Post-vault sample spacings stay fixed.
JUNCTION = """\
0 key W down
141 key W up
144 key V down
145 key V up
194 key Left_Shift down
194 key W down
299 key W up
299 key Left_Shift up
"""

EAST = JUNCTION + """\
320 sample junction
321 mouse 524 0
344 sample east-branch
345 key W down
345 key Left_Shift down
496 key F3 down
498 key F3 up
516 sample ramp-rig
517 key F3 down
519 key F3 up
604 key W up
604 key Left_Shift up
679 sample open-ground
680 mouse -524 75
701 key W down
701 key Left_Shift down
849 key W up
849 key Left_Shift up
849 mouse 524 0
869 sample crater-edge
871 mouse -1048 0
890 key W down
890 key Left_Shift down
1080 key W up
1080 key Left_Shift up
1111 sample above-trench
1112 mouse -524 0
1134 key W down
1134 key Left_Shift down
1264 key W up
1264 key Left_Shift up
1279 sample falling
1319 sample landed
1321 quit
"""

WEST = JUNCTION + """\
320 mouse -524 0
343 sample west-branch
344 key W down
514 sample bunker-door
553 sample bunker-moving
554 key W up
580 sample bunker-interior
582 quit
"""


COMPARISON = """\
0 resize 960 540
6 sample trench-daylight
7 mouse 0 94
32 sample materials-close
34 mouse 160 -94
50 key W down
50 key Left_Shift down
104 sample angled-contact
121 sample angled-later
122 key W up
122 key Left_Shift up
124 quit
"""

TALL = JUNCTION + """\
320 mouse -524 65
344 key W down
344 key Left_Shift down
477 sample tall-approach
535 sample tall-blocked
536 key W up
536 key Left_Shift up
541 key V down
542 key V up
548 sample tall-transfer
552 sample tall-approaching-plant
557 sample tall-plant
561 sample tall-loaded
565 sample tall-crossing
569 sample tall-vault
577 sample tall-release
579 sample tall-lowering
595 sample tall-landing
618 sample tall-far-side
620 quit
"""

TALL_RUN = JUNCTION + """\
320 mouse -524 65
344 key W down
344 key Left_Shift down
504 sample tall-run-approach
505 key V down
506 key V up
516 sample tall-run-load
522 sample tall-run-transfer
528 sample tall-run-crossing
529 sample tall-run-peak
542 sample tall-run-descent
553 sample tall-run-landing
559 sample tall-run-exit
566 key W up
566 key Left_Shift up
572 quit
"""

VAULT_CLEARANCE = JUNCTION + """\
320 mouse -524 65
344 key W down
344 key Left_Shift down
546 key W up
546 key Left_Shift up
560 mouse -85 0
564 sample clearance-approach
565 key V down
566 key V up
568 mouse 710 -300
568 key D down
576 mouse -1610 600
576 key D up
576 key S down
587 mouse 900 -300
587 key S up
588 sample clearance-transfer
638 sample clearance-settled
661 sample clearance-recovering
662 key A down
692 sample clearance-walk-away
693 quit
"""


MOVING_VAULT = """\
0 key W down
0 key Left_Shift down
64 sample approach
65 key V down
66 key V up
72 sample vault-takeoff
77 sample vault-early
83 sample vault-middle
110 sample recovery
124 key W up
124 key Left_Shift up
133 quit
"""

TURN = """\
0 key W down
0 key Left_Shift down
35 sample turn-entry
36 mouse 524 0
38 sample turn-first
49 sample turn-arc
58 key W up
58 key Left_Shift up
87 sample turn-rest
89 quit
"""

# The 1.0 radian input limit at milestone entry produces a wider lean.
# Allow 0.8 seconds for its damped return before measuring the centre.
RIG = """\
0 resize 960 540
2 sample rig-start
4 key Q down
50 sample rig-left
51 key Q up
99 sample rig-neutral
100 key E down
142 sample rig-right
143 key E up
164 mouse 0 62
189 sample rig-look
193 key W down
230 sample rig-walk
231 key Left_Shift down
257 sample rig-run
258 key Left_Shift up
258 key W up
287 key C down
288 key C up
334 sample rig-crouch
335 key Z down
336 key Z up
392 sample rig-prone
393 key W down
438 sample rig-crawl
439 key W up
440 key F3 down
441 key F3 up
468 sample rig-first-person
471 quit
"""

LAYERS = """\
2 sample rig-colliders
3 key F3 down
4 key F3 up
7 sample rig-invisible
9 quit
"""


RECOVERY = """\
0 mouse 524 0
16 key W down
16 key Left_Shift down
29 sample before-strike
30 key V down
31 key V up
36 key W up
36 key Left_Shift up
49 sample stumble
62 sample on-ground
79 sample getting-up
118 sample recovered
119 key A down
148 sample moving-again
151 quit
"""

def jumping_replay(frame_count=104):
    events = {
        1: ["key Space down"],
        2: ["key Space up"],
        10: ["key Space down"],
        11: ["key Space up"],
        45: ["key W down"],
        56: ["key Space down"],
        57: ["key Space up", "key A down", "mouse 350 0"],
        80: ["key A up", "key W up", "mouse -350 0"],
        98: ["key W up"],
        frame_count: ["quit"],
    }
    lines = []
    for frame in range(frame_count):
        lines.extend(
            f"{frame} {event}" for event in events.get(frame, [])
        )
        lines.append(f"{frame} sample jump-frame-{frame:03d}")
    lines.extend(
        f"{frame_count} {event}"
        for event in events.get(frame_count, [])
    )
    return "\n".join(lines) + "\n"


def check(condition, description):
    if not condition:
        raise AssertionError(description)
    print(f"PASS {description}", flush=True)


def vector(text):
    return tuple(float(component) for component in text.split(","))


def sample(log, name):
    prefix = f"[sample] {name} "
    entries = [line.removeprefix(prefix) for line in log.splitlines() if line.startswith(prefix)]
    if len(entries) != 1:
        raise AssertionError(f"Expected a single sample for {name}, found {len(entries)}")
    fields = dict(field.split("=", 1) for field in entries[0].split())
    for name in ("feet", "eye", "sway", "velocity"):
        fields[name] = vector(fields[name])
    for name in ("speed", "yaw", "pitch", "roll", "t"):
        fields[name] = float(fields[name])
    return fields


def png(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise AssertionError(f"Invalid PNG signature for {path}")
    offset = 8
    size = None
    pixels = []
    ended = False
    while offset + 12 <= len(data):
        length, kind = struct.unpack_from(">I4s", data, offset)
        block = data[offset + 8:offset + 8 + length]
        crc, = struct.unpack_from(">I", data, offset + 8 + length)
        if zlib.crc32(kind + block) != crc:
            raise AssertionError(f"Invalid {kind!r} checksum in {path}")
        if kind == b"IHDR":
            size = struct.unpack_from(">II", block)
        if kind == b"IDAT":
            pixels.append(block)
        offset += length + 12
        if kind == b"IEND":
            ended = True
            break
    if not (ended and size and pixels and offset == len(data)):
        raise AssertionError(f"Incomplete PNG {path}")
    decoded = zlib.decompress(b"".join(pixels))
    if len(decoded) != size[1] * (size[0] * 4 + 1):
        raise AssertionError(f"Unexpected RGBA data size for {path}")
    return size, hashlib.sha256(decoded).digest()


def run(app, evidence, name, script, *arguments):
    if "--scene" not in arguments:
        arguments = ("--scene", "trench", *arguments)
    environment = os.environ.copy()
    environment.setdefault("SDL_VIDEO_DRIVER", "offscreen")
    if environment["SDL_VIDEO_DRIVER"] == "offscreen":
        environment.setdefault("EGL_PLATFORM", "surfaceless")
    screenshots = evidence / "screenshots"
    log_file = evidence / "logs" / f"{name}.log"
    replay_file = evidence / "replays" / f"{name}.replay"
    replay_file.parent.mkdir(parents=True, exist_ok=True)
    replay_file.write_text(script, encoding="utf-8")
    # Use a new replay file and a fresh log. Captures are validated after a successful run.
    with tempfile.TemporaryDirectory(prefix="bitfront-replay-") as directory:
        replay = Path(directory) / f"{name}.replay"
        replay.write_text(script, encoding="utf-8")
        with log_file.open("w", encoding="utf-8") as output:
            result = subprocess.run(
                [str(app), *arguments, "--replay", str(replay), "--capture-dir", str(screenshots)],
                env=environment, stdout=output, stderr=subprocess.STDOUT, timeout=60, check=False,
            )
    log = log_file.read_text(encoding="utf-8")
    check(result.returncode == 0 and "[shutdown] Resources released status=0" in log,
          f"{name} exits cleanly through SDL input")
    check("[error]" not in log and "[renderer] OpenGL" in log,
          f"{name} renders through a real OpenGL context without application errors")
    captures = {}
    for name in re.findall(r"^\d+ sample ([a-z0-9-]+)$", script, re.MULTILINE):
        size, digest = png(screenshots / f"{name}.png")
        state = sample(log, name)
        check("x".join(map(str, size)) == state["size"], f"{name} matches framebuffer dimensions")
        captures[name] = (state, digest)
    return log, captures


def verify_jump_video(evidence, log, captures):
    snapshots = [state(captures, f"jump-frame-{frame:03d}")
                 for frame in range(104)]
    start = snapshots[0]
    takeoff = snapshots[1]
    retry = snapshots[10]
    airborne = snapshots[24]
    flat_landing = snapshots[42]
    walking = snapshots[55]
    walking_takeoff = snapshots[56]
    walking_airborne = snapshots[72]
    walking_landing = snapshots[96]

    check(takeoff["state"] == "jumping" and
          abs(start["feet"][1] - flat_landing["feet"][1]) < .02 and
          retry["state"] in ("jumping", "airborne") and
          retry["feet"][1] > takeoff["feet"][1],
          "Space starts a grounded jump and an airborne press cannot restart it")
    check(airborne["feet"][1] - start["feet"][1] > .25 and
          abs(flat_landing["feet"][1] - start["feet"][1]) < .02 and
          flat_landing["state"] in ("landing", "standing"),
          "The modest jump rises and returns to level ground")
    check(walking["speed"] > .5 and
          walking_takeoff["state"] == "jumping" and
          walking_takeoff["speed"] > .5 and
          abs(walking_airborne["velocity"][0] - walking_takeoff["velocity"][0]) < .03 and
          abs(walking_airborne["velocity"][2] - walking_takeoff["velocity"][2]) < .03 and
          walking_airborne["feet"][1] - start["feet"][1] > .25 and
          abs(walking_landing["feet"][1] - start["feet"][1]) < .10 and
          walking_landing["state"] in ("landing", "standing"),
          "Opposing input and a mouse turn leave jump momentum unchanged")
    check(log.count("[jump] Take-off speed=") == 2 and
          "[jump] Ignored: grounded=0" in log and
          "[state-invalid]" not in log and "-> tumbled" not in log,
          "Jump diagnostics show two takeoffs, airborne gating, and no invalid state")

    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise AssertionError("ffmpeg is required to retain the jump replay video")
    videos = evidence / "videos"
    videos.mkdir(parents=True, exist_ok=True)
    video = videos / "jumping.mp4"
    result = subprocess.run(
        [
            ffmpeg, "-y", "-v", "error", "-framerate", "30",
            "-start_number", "0", "-i",
            str(evidence / "screenshots" / "jump-frame-%03d.png"),
            "-frames:v", "104", "-c:v", "libx264", "-preset", "medium",
            "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
            str(video),
        ],
        capture_output=True, text=True, timeout=60, check=False,
    )
    check(result.returncode == 0 and video.is_file() and video.stat().st_size > 1000,
          "Dense SDL screenshots encode into a retained H.264 jump video")
    decoded = subprocess.run(
        [ffmpeg, "-v", "error", "-i", str(video), "-f", "null", "-"],
        capture_output=True, text=True, timeout=60, check=False,
    )
    check(decoded.returncode == 0,
          "The saved jump video decodes without frame errors")


def state(captures, name):
    return captures[name][0]


def height(snapshot):
    return snapshot["eye"][1] - snapshot["feet"][1]


def rig_fields(log, group, name):
    prefix = f"[{group}] {name} "
    return [dict(field.split("=", 1) for field in line.removeprefix(prefix).split())
            for line in log.splitlines() if line.startswith(prefix)]


def upright_alignment(log, name, part):
    bodies = rig_fields(log, "rig-body", name)
    body = next(item for item in bodies if item["part"] == part)
    _, x, _, z = vector(body["quaternion"])
    return 1 - 2 * (x * x + z * z)


def controls(app, evidence):
    log, shots = run(app, evidence, "controls", CONTROLS)
    start = state(shots, "trench-start")
    look = state(shots, "trench-look")
    accelerated = state(shots, "trench-accelerating")
    walking = state(shots, "trench-walk")
    contact = state(shots, "trench-contact")
    vault = state(shots, "trench-vault")
    landing = state(shots, "trench-land")
    crouch = state(shots, "trench-crouch")
    moving_crouched = state(shots, "trench-crouch-moving")
    prone = state(shots, "trench-prone")
    crawl = state(shots, "trench-crawl")
    resized = state(shots, "trench-resized")

    check(start["state"] == "standing" and "scene=trench" in log, "default launch enters the trench")
    check(-.16 < look["pitch"] < -.14 and look["feet"] == start["feet"] and
          shots["trench-start"][1] != shots["trench-look"][1], "mouse pitch changes the rendered view")
    check("[interaction] Surface object=" in log, "interaction key hits visible world geometry")
    check(0 < accelerated["speed"] < walking["speed"] and 1.9 < walking["speed"] < 2.2 and
          start["feet"][2] - walking["feet"][2] > 2, "walking accelerates to its configured pace")
    check(math.hypot(*walking["sway"]) < .02 and abs(walking["roll"]) < .045 and
          1.53 < height(walking) < 1.65, "walking keeps head and attachment motion bounded")
    check(contact["blocked"] == "1" and contact["feet"][2] > 5.95 and
          contact["speed"] < .03 and "[collision] Body contact" in log,
          "the sandbag wall stops forward movement")
    step = rig_fields(log, "traversal", "trench-vault")[0]
    lead = int(step["lead"])
    rear = 1 - lead
    first_leg = rig_fields(log, "rig-foot", "step-first-leg")
    second_leg = rig_fields(log, "rig-foot", "step-second-leg")
    first_z = vector(first_leg[lead]["ankle"])[2]
    rear_z = vector(first_leg[rear]["ankle"])[2]
    check(step["style"] == "step-over" and first_leg[rear]["planted"] == "1" and
          first_z < rear_z - .28 and vector(first_leg[lead]["ankle"])[1] >
          vector(first_leg[rear]["ankle"])[1] + .31,
          "the lead leg clears first while the trailing leg remains planted")
    check(second_leg[lead]["planted"] == "1" and
          vector(second_leg[rear]["ankle"])[1] > vector(second_leg[lead]["ankle"])[1] + .36 and
          vector(second_leg[rear]["ankle"])[2] < rear_z - .32,
          "the leading leg takes support as the trailing leg follows")
    check(vault["state"] == "vaulting" and landing["state"] == "landing" and
          abs(vault["feet"][1] - contact["feet"][1]) < .10 and landing["feet"][2] < 5.2 and
          abs(vault["eye"][1] - contact["eye"][1]) < .12,
          "the step-over crosses without launching the pelvis and head")
    check(crouch["state"] == "crouching" and .98 < height(crouch) < 1.07 and
          moving_crouched["state"] == "crouching" and 1.2 < moving_crouched["speed"] < 1.4,
          "crouching lowers the camera and reduces movement speed")
    check(prone["state"] == "prone" and .31 < height(prone) < .43 and
          crawl["state"] == "prone" and prone["feet"][2] - crawl["feet"][2] > .45 and
          .6 < crawl["speed"] < .75, "prone posture supports low-speed crawling")
    check(resized["size"] == "800x450" and resized["state"] == "standing" and
          1.60 < height(resized) < 1.66, "resizing reallocates the render target and standing recovers")
    return walking["speed"]


def main():
    app = Path(sys.argv[1]).resolve(strict=True)
    evidence = Path(sys.argv[2]).resolve()
    for directory in ("logs", "screenshots", "test-results", "videos", "replays"):
        (evidence / directory).mkdir(parents=True, exist_ok=True)

    log, cube = run(app, evidence, "cube", CUBE, "--scene", "cube")
    check(cube["cube-start"][1] != cube["cube-turn"][1] and
          state(cube, "cube-start")["size"] == state(cube, "cube-turn")["size"],
          "the cube rotates before the window is resized")
    check("depth=24" in log and state(cube, "cube-resized")["size"] == "800x500",
          "cube diagnostic uses a depth framebuffer and handles resizing")

    walking_speed = controls(app, evidence)
    jump_log, jump = run(
        app, evidence, "jump-video", jumping_replay(),
        "--debug-rig", "bodies,joints,com,contacts",
    )
    verify_jump_video(evidence, jump_log, jump)
    _, sprint = run(app, evidence, "run", RUN)
    pace = state(sprint, "run-pace")
    rest = state(sprint, "run-rest")
    check(pace["state"] == "running" and pace["speed"] > walking_speed * 1.7 and
          state(sprint, "run-start")["feet"][2] - pace["feet"][2] > 2.8,
          "Shift runs faster than walking over the same initial corridor")
    check(rest["state"] == "standing" and rest["speed"] < .01 and
          math.hypot(*rest["sway"]) < .006,
          "releasing movement decelerates and settles the visual feedback")

    east_log, east = run(app, evidence, "east-route", EAST)
    junction = state(east, "junction")
    branch = state(east, "east-branch")
    open_ground = state(east, "open-ground")
    falling = state(east, "falling")
    landed = state(east, "landed")
    check(1.45 < branch["yaw"] < 1.72 and math.dist(junction["feet"], branch["feet"]) < .005 and
          east["junction"][1] != east["east-branch"][1], "mouse yaw turns towards another branch")
    check(open_ground["feet"][0] > 16 and open_ground["feet"][1] - junction["feet"][1] > 1.8,
          "the graded exit connects the trench to open ground")
    check(falling["state"] == "falling" and "falling -> landing" in east_log and
          landed["feet"][1] < falling["feet"][1] - .40,
          "walking off the upper bank falls and lands inside the trench")

    _, west = run(app, evidence, "west-route", WEST)
    inside = state(west, "bunker-interior")
    check(-1.59 < inside["yaw"] < -1.55 and -8 < inside["feet"][0] < -6.7 and
          1.60 < height(inside) < 1.67, "the west branch admits an upright player into the bunker")
    compare_log, comparison = run(app, evidence, "comparison", COMPARISON)
    touch = state(comparison, "angled-contact")
    passed = state(comparison, "angled-later")
    check("[collision] Body contact" in compare_log and touch["speed"] > 1.2 and
          touch["feet"][2] - passed["feet"][2] > .60 and passed["feet"][0] < 1.12,
          "the player runs along the bracing after oblique contact and stays inside the trench")
    check("Material textures 1024x1024" in compare_log and "Static sun shadows 2048x2048" in compare_log,
          "the trench renders with the mipmapped material atlas and the shadow framebuffer")

    tall_log, tall = run(app, evidence, "tall-vault", TALL)
    blocked = state(tall, "tall-blocked")
    lifted = state(tall, "tall-vault")
    landed = state(tall, "tall-landing")
    stable = state(tall, "tall-far-side")
    accepted = [float(value) for value in re.findall(r"Accepted rise=([0-9.]+)", tall_log)]
    phases = ("tall-transfer", "tall-approaching-plant", "tall-plant", "tall-loaded",
              "tall-crossing", "tall-vault", "tall-release", "tall-lowering")
    brace = [rig_fields(tall_log, "traversal", name)[0] for name in phases]
    check(blocked["blocked"] == "1" and blocked["speed"] < .03 and
          lifted["state"] == "vaulting" and any(1.20 < rise <= 1.50 for rise in accepted) and
          all(pose["style"] == "hand-supported" and pose["hand"] in ("0", "1") for pose in brace),
          "V selects a one-arm vault at the tall sandbag wall")
    check(any(pose["contact"] == "1" and float(pose["load"]) > 30 for pose in brace) and
          min(float(pose["chest_y"]) for pose in brace) < .58,
          "the wrist bears load on a real surface with the torso folded")
    check(max(state(tall, name)["eye"][1] - blocked["eye"][1] for name in phases) < .40,
          "the hand-supported vault keeps head rise modest through the transfer")
    check(max(abs(state(tall, name)["roll"]) for name in phases) < .30,
          "stabilisation bounds the view roll while the torso transfers weight")
    check(landed["state"] == "landing" and blocked["feet"][0] - stable["feet"][0] > 1.0 and
          stable["state"] == "standing" and abs(stable["feet"][1] - blocked["feet"][1]) < .1,
          "the tall vault lands securely on the far side")

    sprint_log, sprint_vault = run(app, evidence, "running-supported", TALL_RUN)
    sprint_entry = state(sprint_vault, "tall-run-approach")
    sprint_landing = state(sprint_vault, "tall-run-landing")
    sprint_exit = state(sprint_vault, "tall-run-exit")
    sprint_phases = ("tall-run-load", "tall-run-transfer", "tall-run-crossing",
                     "tall-run-peak", "tall-run-descent")
    check(sprint_entry["speed"] > 3.75 and sprint_landing["state"] == "landing" and
          sprint_landing["speed"] > .9 * sprint_entry["speed"] and
          sprint_exit["state"] == "running" and sprint_exit["speed"] > 3.7 and
          sprint_entry["feet"][0] - sprint_landing["feet"][0] > 2,
          "the hand-supported vault carries sprint momentum into the landing and exit")
    check(max(state(sprint_vault, name)["eye"][1] - sprint_entry["eye"][1]
              for name in sprint_phases) <= .40 and
          any(float(rig_fields(sprint_log, "traversal", name)[0]["load"]) > 30
              for name in sprint_phases),
          "the sprinting hand-supported vault loads the palm and keeps head rise within 40 cm")

    ramp = state(east, "ramp-rig")
    check(ramp["debug"] == "1" and ramp["feet"][0] > 8 and
          ramp["feet"][1] > junction["feet"][1] + .32,
          "the debug rig traverses the rising ramp")
    ramp_feet = rig_fields(east_log, "rig-foot", "ramp-rig")
    check(len(ramp_feet) == 2 and max(abs(vector(f["normal"])[0]) for f in ramp_feet) > .12 and
          any(vector(f["target"])[1] > ramp["feet"][1] for f in ramp_feet),
          "ramp replay records independent foot targets and sloped contact normals")

    vault_log, momentum = run(app, evidence, "moving-vault", MOVING_VAULT)
    approach = state(momentum, "approach")
    early = state(momentum, "vault-early")
    middle = state(momentum, "vault-middle")
    recovery = state(momentum, "recovery")
    check(approach["speed"] > 3.75 and early["state"] == middle["state"] == "vaulting" and
          min(early["speed"], middle["speed"]) > 2.7 and recovery["speed"] > 3.70 and
          recovery["state"] == "running" and "landing=far side" in vault_log,
          "running vault preserves movement through launch, crossing, landing and recovery")
    hurdle = rig_fields(vault_log, "traversal", "vault-early")[0]
    lifted_ankles = rig_fields(vault_log, "rig-foot", "vault-early")
    check(hurdle["style"] == "hurdle" and hurdle["hand"] == "-1" and
          all(vector(foot["ankle"])[1] > approach["feet"][1] + .45 for foot in lifted_ankles) and
          max(abs(shot["feet"][1] - approach["feet"][1]) for shot in (early, middle)) < .15,
          "the sprint hurdle raises the feet through the obstacle with little root lift")
    check(max(shot["eye"][1] - approach["eye"][1] for shot in (early, middle, recovery)) < .19 and
          max(abs(shot["pitch"]) for shot in (early, middle, recovery)) < .12,
          "the running hurdle keeps the head and look angle stable")

    _, turned = run(app, evidence, "running-turn", TURN)
    entry = state(turned, "turn-entry")
    first = state(turned, "turn-first")
    arc = state(turned, "turn-arc")
    check(entry["velocity"][2] < -3.7 and first["velocity"][2] < -2.8 and
          .10 < first["velocity"][0] < .9 and arc["velocity"][0] > first["velocity"][0] + .8 and arc["velocity"][2] > first["velocity"][2] + 1.1,
          "running direction changes carry velocity into a curved turn")
    check(state(turned, "turn-rest")["speed"] < .01,
          "the run decelerates into a stationary state after the turn")

    rig_log, pose = run(app, evidence, "articulated", RIG, "--debug-rig", "bodies,joints,com,contacts")
    standing = state(pose, "rig-start")
    left = state(pose, "rig-left")
    right = state(pose, "rig-right")
    neutral = state(pose, "rig-neutral")
    check(left["eye"][0] < -.085 and right["eye"][0] > .085 and abs(neutral["eye"][0]) < .018 and
          left["feet"] == right["feet"] == standing["feet"],
          "Q and E lean physically in both directions and release returns to centre")
    for name in ("rig-left", "rig-right", "rig-neutral"):
        bones = rig_fields(rig_log, "rig-body", name)
        feet = rig_fields(rig_log, "rig-foot", name)
        check(len(bones) == 14 and len(feet) == 2 and all(f["contact"] == "1" for f in feet) and
              abs(vector(bones[0]["position"])[0]) < .002,
              f"{name} keeps fourteen connected segments and supported feet")
    run_pose = state(pose, "rig-run")
    walking = state(pose, "rig-walk")
    check(walking["state"] == "walking" and run_pose["state"] == "running" and
          float(rig_fields(rig_log, "rig", "rig-walk")[0]["run"]) < .10 and
          float(rig_fields(rig_log, "rig", "rig-run")[0]["run"]) > .90,
          "the walking controller physically transitions to the running gait")
    check(abs(state(pose, "rig-look")["pitch"] + .186) < .035 and
          height(state(pose, "rig-prone")) < height(state(pose, "rig-crouch")) - .4 and
          state(pose, "rig-crawl")["speed"] > .6 and state(pose, "rig-first-person")["debug"] == "0",
          "mouse head aim, crouch, crawl and debug-to-first-person switching work")
    for name in ("rig-walk", "rig-run", "rig-crouch", "rig-prone", "rig-crawl"):
        data = rig_fields(rig_log, "rig", name)[0]
        shot = state(pose, name)
        check(float(data["joint_error"]) < .00002 and math.dist(vector(data["head"]), shot["eye"]) < .10,
              f"{name} preserves joint anchors and head-to-camera tracking")
    check("[physics] dt_ms=8.333" in rig_log, "the rig records its fixed timestep and update cost")

    layer_log, layer = run(app, evidence, "rig-layers", LAYERS, "--debug-rig", "axes,colliders")
    check("layers=0xc" in layer_log and layer["rig-colliders"][1] != layer["rig-invisible"][1],
          "collision and orientation overlays can be enabled independently")
    recovery_log, recovered = run(app, evidence, "vault-recovery", RECOVERY,
                                  "--debug-rig", "bodies,joints,contacts")
    hit = state(recovered, "before-strike")
    up = state(recovered, "recovered")
    check(hit["speed"] > 3 and "Obstacle exceeds" in recovery_log and
          "[collision] Body contact" in recovery_log and
          "Bracing after impact" in recovery_log and
          "-> tumbled" not in recovery_log,
          "a rejected sprint vault braces instead of tumbling after impact")
    check(state(recovered, "stumble")["state"] == "recovering" and
          upright_alignment(recovery_log, "stumble", "pelvis") > .65 and
          upright_alignment(recovery_log, "stumble", "upper-torso") > .55 and
          state(recovered, "on-ground")["state"] in ("recovering", "standing") and
          state(recovered, "getting-up")["state"] in ("recovering", "standing") and
          up["state"] == "standing" and height(up) > 1.55 and
          state(recovered, "moving-again")["speed"] > 1,
          "the rig stays upright through recovery and resumes movement")

    crawl_bodies = {part["part"]: part for part in rig_fields(rig_log, "rig-body", "rig-crawl")}
    knees = [vector(crawl_bodies[f"{side}-shin"]["joint"]) for side in ("left", "right")]
    hips = [vector(crawl_bodies[f"{side}-thigh"]["joint"]) for side in ("left", "right")]
    check(abs(knees[0][0] - knees[1][0]) > abs(hips[0][0] - hips[1][0]) + .15 and
          vector(crawl_bodies["pelvis"]["position"])[1] - state(pose, "rig-crawl")["feet"][1] < .26,
          "the crawling pelvis stays low with the knees splayed to the sides")

    clearance_log, clearance = run(app, evidence, "vault-clearance", VAULT_CLEARANCE)
    outside = state(clearance, "clearance-approach")
    turning = state(clearance, "clearance-transfer")
    settled = state(clearance, "clearance-settled")
    recovering = state(clearance, "clearance-recovering")
    walking = state(clearance, "clearance-walk-away")
    check(turning["state"] == "vaulting" and abs(turning["yaw"] - outside["yaw"]) > .8 and
          ("Landing=far-side" in clearance_log or
           ("Traversal lost support" in clearance_log and "Cancelled traversal" in clearance_log)),
          "rapid aim and direction changes resolve to a local landing or recovery")
    check(settled["state"] in ("recovering", "standing") and
          recovering["state"] in ("recovering", "standing") and
          "-> tumbled" not in clearance_log and
          abs(settled["feet"][1] - outside["feet"][1]) < .12 and
          walking["state"] == "walking" and walking["speed"] > 1.2 and
          math.dist(walking["feet"], recovering["feet"]) > .40 and
          "Restoring player to spawn" not in clearance_log,
          "a failed edge vault keeps the player above ground and lets them walk away")
    print("All input-driven scenarios passed.", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, OSError, ValueError, subprocess.TimeoutExpired) as exc:
        print(f"FAIL {exc}", file=sys.stderr, flush=True)
        sys.exit(1)
