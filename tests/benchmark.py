"""Profile the fixed Graphics 1 camera path in the reference and weathered scenes."""
import argparse
from itertools import product
import os
from pathlib import Path
import subprocess


def main(app, folder, sync, matrix=False):
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", EGL_PLATFORM="surfaceless")
    env.setdefault("LP_NUM_THREADS", "8")
    for width, height in ((960, 540), (1152, 648)):
        replay = folder / f"{width}x{height}.replay"
        replay.write_text(f"0 resize {width} {height}\n60 mouse 40 30\n120 key W down\n"
                          "139 key W up\n180 quit\n")
        cases = product(("benchmark", "weathered"), ("off", "on"),
                        ("off", "on") if matrix else (None,),
                        ("off", "on") if matrix else (None,))
        for scene, ao, indirect, optics in cases:
            variants = [] if not matrix else ["--indirect", indirect, "--camera-effects", optics]
            suffix = "" if not matrix else f"-indirect-{indirect}-camera-{optics}"
            log = folder / f"{scene}-{width}x{height}-{ao}{suffix}.log"
            with log.open("w") as output:
                subprocess.run([str(app), "--scene", scene, "--shadow-distance", "12",
                                "--profile", "sync" if sync else "on", "--ssao", ao,
                                *variants, "--replay", str(replay)],
                               env=env, stdout=output, stderr=subprocess.STDOUT,
                               check=True, timeout=60)
            lines = log.read_text().splitlines()
            for line in lines:
                if line.startswith(("[renderer] OpenGL", "[timing] Ordinary", "[timing] Throughput")):
                    print(log.stem, line, flush=True)
            if not any("Ordinary frames=176" in line for line in lines):
                raise AssertionError(f"Incomplete benchmark in {log}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--sync", action="store_true")
    parser.add_argument("--matrix", action="store_true")
    args = parser.parse_args()
    main(args.app.resolve(), args.folder.resolve(), args.sync, args.matrix)
