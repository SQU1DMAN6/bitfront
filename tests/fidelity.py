"""Capture matched Graphics 2 and 3 positions using the normal SDL input path."""
import argparse
import os
from pathlib import Path

from gameplay import run
from traversal import sequence, video


# Feet spawn, relative mouse look in pixels, and scene.
POSITIONS = {
    "material": ("0.9,0,2.5", (-43, 89), "weathered"),
    "contact": ("0.2,0,2.0", (0, 166), "weathered"),
    "fabric-timber": ("-2.45,0,2.85", (0, 124), "weathered"),
    "terrain": ("6,0,2", (-110, 67), "weathered"),
    "sheltered": ("-8,-2.08,-2", (524, 22), "trench"),
    "composition": ("0,0,5", (0, 40), "weathered"),
    "distance": ("-10,0,10", (125, 4), "weathered"),
    "reference": ("0,0,5", (0, 41), "benchmark"),
    "earth-cut": ("2.3,-2.1,-10.5", (395, 68), "trench"),
    "earth-ramp": ("8,-1.25,-2", (481, 88), "trench"),
    "earth-gravel": ("9.2,-.90,-1.8", (470, 318), "trench"),
    "earth-verge": ("17.33681,0.19459,-2.00712", (-209, 124), "trench"),
}
VIEWS = ("albedo", "normals", "roughness", "metallic", "depth", "shadow", "ao")

WALKTHROUGH = """\
0 resize 800 450
4 mouse -12 54
9 key W down
58 key W up
65 mouse -153 17
78 mouse 86 -26
92 key W down
103 key V down
104 key V up
112 key W up
118 key D down
133 key D up
139 mouse 188 -43
159 key W down
182 key W up
191 key C down
192 key C up
196 mouse 85 39
219 key C down
220 key C up
226 mouse -256 -41
239 quit
"""

TRENCH_WALKTHROUGH = """\
0 resize 800 450
4 mouse 300 71
20 mouse -260 -44
29 key W down
90 key W up
95 mouse 410 33
121 mouse -734 21
145 key W down
169 key W up
176 mouse 172 -65
215 quit
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--views", action="store_true")
    parser.add_argument("--view", action="append", default=[])
    parser.add_argument("--position", action="append", choices=POSITIONS)
    parser.add_argument("--option", action="append", default=[])
    parser.add_argument("--walkthrough", action="store_true")
    parser.add_argument("--trench-walkthrough", action="store_true")
    args = parser.parse_args()
    os.environ.setdefault("SDL_VIDEO_DRIVER", "offscreen")
    os.environ.setdefault("EGL_PLATFORM", "surfaceless")
    os.environ.setdefault("LP_NUM_THREADS", "8")
    args.evidence.mkdir(parents=True, exist_ok=True)
    for subdir in ("screenshots", "replays", "logs"):
        (args.evidence / subdir).mkdir(exist_ok=True)
    if args.walkthrough or args.trench_walkthrough:
        if args.trench_walkthrough:
            name, frames, start, actions = "trench", 108, "2.3,-2.1,-10.5", TRENCH_WALKTHROUGH
        else:
            name, frames, start, actions = "weathered", 120, "-1.042,-.038,2.8", WALKTHROUGH
        run(args.app.resolve(), args.evidence, name, sequence(actions, name, frames),
            "--scene", name, "--start", start, "--ssao", "on", *args.option)
        video(args.evidence, name, frames)
        return
    for name in args.position or POSITIONS:
        start, (dx, dy), scene = POSITIONS[name]
        replay = f"0 resize 960 540\n1 mouse {dx} {dy}\n30 sample {{name}}\n31 quit\n"
        options = ("--scene", scene, "--start", start, "--ssao", "on", *args.option)
        run(args.app.resolve(), args.evidence, name, replay.format(name=name), *options)
        if name in ("contact", "reference", "sheltered") or name.startswith("earth-"):
            for view in (*(VIEWS if args.views else ()), *args.view):
                label = f"{name}-{view}"
                run(args.app.resolve(), args.evidence, label, replay.format(name=label),
                    *options, "--view", view)


if __name__ == "__main__":
    main()
