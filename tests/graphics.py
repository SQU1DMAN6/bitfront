"""Exercise the OpenGL material pipeline through deterministic SDL replay."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import zlib

from gameplay import check, run


VIEWS = """\
0 resize 960 540
6 mouse 0 41
20 sample final
21 key F4 down
22 key F4 up
24 sample albedo
25 key F4 down
26 key F4 up
28 sample normals
29 key F4 down
30 key F4 up
32 sample roughness
33 key F4 down
34 key F4 up
36 sample metallic
37 key F4 down
38 key F4 up
40 sample depth
41 key F4 down
42 key F4 up
44 sample shadow
45 key F4 down
46 key F4 up
48 sample ao
49 key F4 down
50 key F4 up
51 key F5 down
52 key F5 up
54 sample final-ao
55 quit
"""


def texture(path):
    def chunk(name, data):
        return (struct.pack(">I", len(data)) + name + data +
                struct.pack(">I", zlib.crc32(name + data)))

    rows = (b"\0" + bytes((171, 102, 224, 255)) * 16) * 16
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">2I5B", 16, 16, 8, 6, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def main(app, evidence):
    for name in ("logs", "screenshots", "replays", "fixtures"):
        (evidence / name).mkdir(parents=True, exist_ok=True)
    (evidence / "replays" / "views.replay").write_text(VIEWS)
    environment = os.environ
    environment.setdefault("SDL_VIDEO_DRIVER", "offscreen")
    if environment["SDL_VIDEO_DRIVER"] == "offscreen":
        environment.setdefault("EGL_PLATFORM", "surfaceless")

    options = ("--scene", "benchmark", "--shadow-distance", "12", "--profile", "on")
    log, views = run(app, evidence, "benchmark-views", VIEWS, *options)
    check(len({image[1] for image in views.values()}) == len(views),
          "Every diagnostic view and the SSAO toggle change the image")
    check(all(f"View={mode}" in log for mode in ("albedo", "normals", "roughness",
                                                 "metallic", "depth", "shadow", "ao")) and
          "SSAO=on" in log and "HDR=RGBA16F" in log and "p99_ms" in log and
          "Peak process RSS" in log,
          "Renderer diagnostics report all modes, HDR allocation, pacing and memory")
    fixtures = evidence / "fixtures"
    png = fixtures / "surface.png"
    texture(png)
    jpg = fixtures / "surface.jpg"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(png), "-frames:v", "1",
                    "-threads", "1", str(jpg)], timeout=15, check=True)
    invalid = fixtures / "invalid.jpg"
    invalid.write_bytes(b"\xff\xd8 invalid JPEG")
    maps = ("--map-albedo", str(png), "--map-normal", str(png),
            "--map-roughness", str(jpg), "--map-metallic", str(jpg),
            "--map-height", str(invalid), "--map-ao", str(fixtures / "missing.png"))
    shorter = "\n".join(VIEWS.splitlines()[:3]) + "\n"
    # Compare the same frame and view across runs.
    mapped_replay = shorter.replace("sample final", "sample mapped") + "24 quit\n"
    (evidence / "replays" / "maps.replay").write_text(mapped_replay)
    mapped_log, mapped = run(app, evidence, "benchmark-maps", mapped_replay,
                             *options, *maps)
    check("encoding=sRGB" in mapped_log and "encoding=linear" in mapped_log and
          "Loaded " + str(jpg) in mapped_log and "Cache hit " + str(jpg) in mapped_log and
          mapped_log.count("using material default") == 2,
          "PNG and JPEG maps use the right colour spaces, cache and fallbacks")
    check(mapped["mapped"][1] != views["final"][1],
          "Loading material maps changes the benchmark render")
    bright = shorter.replace("sample final", "sample exposed") + "24 quit\n"
    _, exposed = run(app, evidence, "benchmark-exposure", bright,
                     *options, "--exposure", "1.8")
    check(exposed["exposed"][1] != views["final"][1],
          "Exposure changes the tone-mapped output at identical camera position")

    # Keep the diagnostic camera and geometry identical across changes.
    snapshot = "0 resize 960 540\n6 mouse 0 41\n20 sample {name}\n21 quit\n"
    for name, switches in (("sun", ("--lighting", "sun")),
                           ("clear", ("--fog-density", "0")),
                           ("mist", ("--fog-density", ".075")),
                           ("clear-depth", ("--fog-density", "0", "--view", "depth")),
                           ("mist-depth", ("--fog-density", ".075", "--view", "depth"))):
        _, result = run(app, evidence, name, snapshot.format(name=name), *options, *switches)
        if name == "clear-depth":
            clear_depth = result[name][1]
        elif name != "mist-depth":
            check(result[name][1] != views["final"][1],
                  f"{name} changes the reference lighting or atmosphere")
        else:
            check(result[name][1] == clear_depth,
                  "Atmosphere preserves projected geometry and depth")
    _, improved = run(app, evidence, "weathered", snapshot.format(name="weathered"),
                      "--scene", "weathered", "--shadow-distance", "12")
    check(improved["weathered"][1] != views["final"][1],
          "The weathered benchmark renders the bank, casework and differentiated silhouettes")

    def channel(name, region, channel=0):
        raw = subprocess.check_output(["ffmpeg","-v","error","-i",
                  str(evidence/"screenshots"/(name+".png")),"-frames:v","1",
                  "-threads","1","-f","rawvideo","-pix_fmt","rgb24","-"], timeout=15)
        x0,y0,x1,y1=region
        return sorted(raw[3*(y*960+x)+channel] for y in range(y0,y1) for x in range(x0,x1))
    metal = channel("metallic",(467,267,554,317))
    soil = channel("roughness",(355,405,865,524))
    check(metal[len(metal)//10] < 60 and metal[-len(metal)//10] > 180,
          "The metal crate has both dielectric oxide and exposed conducting patches")
    check(soil[-len(soil)//10]-soil[len(soil)//10] > 35,
          "The mud exhibits local variation in surface roughness")


if __name__ == "__main__":
    try:
        main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
    except (AssertionError, OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"FAIL {exc}", file=sys.stderr)
        raise SystemExit(1)
