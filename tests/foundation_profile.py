"""Profile new and reference scene variants on a single OpenGL driver."""
import argparse
import csv
import os
from pathlib import Path
import re
import subprocess


def value(line, key):
    return re.search(rf"(?:^| ){re.escape(key)}([0-9.]+)", line)[1]


def main(app, folder, backend):
    folder.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", EGL_PLATFORM="surfaceless")
    if backend == "software":
        env.update(LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="16")
    else:
        env.pop("LIBGL_ALWAYS_SOFTWARE", None)
    cases = {
        "benchmark": ("benchmark", "off", False),
        "weathered": ("weathered", "off", False),
        "battlefield": ("battlefield", "off", False),
        "first-person": ("battlefield", "on", False),
        "third-person": ("battlefield", "on", True),
    }
    headings = ("driver", "case", "resolution", "frames", "mean_ms", "p50_bound_ms",
                "p95_bound_ms", "p99_bound_ms", "misses", "simulation_ms", "submit_ms",
                "post_submit_ms", "gpu_scene_ms", "gpu_post_ms", "rss_kib", "draws")
    with (folder / "summary.csv").open("w", newline="") as summary:
        writer = csv.writer(summary)
        writer.writerow(headings)
        for width, height in ((960, 540), (1152, 648)):
            size = f"{width}x{height}"
            for case, (scene, character, third) in cases.items():
                replay = folder / f"{case}-{size}.replay"
                log = replay.with_suffix(".log")
                mode = "0 key F6 down\n1 key F6 up\n" if third else ""
                replay.write_text(f"0 resize {width} {height}\n" + mode +
                                  "60 mouse 40 30\n90 key W down\n"
                                  "148 key W up\n180 mouse -40 -30\n240 quit\n")
                start = ("--start", "-6,.22,9") if scene == "battlefield" else ()
                with log.open("w") as output:
                    subprocess.run([str(app), "--scene", scene, "--character", character,
                                    "--profile", "sync", *start, "--replay", str(replay)],
                                   env=env, stdout=output, stderr=subprocess.STDOUT, check=True,
                                   timeout=90)
                lines = log.read_text().splitlines()
                driver = next(line for line in lines if line.startswith("[renderer] OpenGL"))
                if ("llvmpipe" in driver) != (backend == "software"):
                    raise RuntimeError(f"Unexpected driver in {log}: {driver}")
                ordinary = next(line for line in lines if "Ordinary frames=" in line)
                percentiles = next(line for line in lines if "Throughput_fps=" in line)
                cpu = next(line for line in lines if "CPU submit_ms=" in line)
                gpu = next(line for line in lines if "GPU scene_ms=" in line)
                rss = next(line for line in lines if "Peak process RSS KiB=" in line)
                row = (driver.split(" | ")[2], case, size, value(ordinary, "frames="),
                       value(ordinary, "mean_ms="), value(percentiles, "p50_ms<="),
                       value(percentiles, "p95_ms<="), value(percentiles, "p99_ms<="),
                       value(ordinary, "over_16.67ms="), value(ordinary, "cpu_simulation_ms="),
                       value(cpu, "submit_ms="), value(cpu, "post_submit_ms="),
                       value(gpu, "scene_ms="), value(gpu, "post_ms="),
                       value(rss, "KiB="), value(cpu, "draws="))
                writer.writerow(row)
                summary.flush()
                print(*row, sep=" | ", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("backend", choices=("native", "software"))
    options = parser.parse_args()
    main(options.app.resolve(), options.evidence.resolve(), options.backend)
