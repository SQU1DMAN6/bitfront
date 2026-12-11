"""Profile the fixed Graphics 1 camera path in the reference and weathered scenes."""
import os
from pathlib import Path
import subprocess
import sys


def main(app, folder, sync):
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", EGL_PLATFORM="surfaceless")
    env.setdefault("LP_NUM_THREADS", "8")
    for width, height in ((960, 540), (1152, 648)):
        replay = folder / f"{width}x{height}.replay"
        replay.write_text(f"0 resize {width} {height}\n60 mouse 40 30\n120 key W down\n"
                          "139 key W up\n180 quit\n")
        for scene in ("benchmark", "weathered"):
            for ao in ("off", "on"):
                log = folder / f"{scene}-{width}x{height}-{ao}.log"
                with log.open("w") as output:
                    subprocess.run([str(app), "--scene", scene, "--shadow-distance", "12",
                                    "--profile", "sync" if sync else "on", "--ssao", ao, "--replay", str(replay)],
                                   env=env, stdout=output, stderr=subprocess.STDOUT,
                                   check=True, timeout=60)
                lines = log.read_text().splitlines()
                for line in lines:
                    if line.startswith(("[renderer] OpenGL", "[timing] Ordinary", "[timing] Throughput")):
                        print(log.stem, line, flush=True)
                if not any("Ordinary frames=176" in line for line in lines):
                    raise AssertionError(f"Incomplete benchmark in {log}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), "--sync" in sys.argv[3:])
