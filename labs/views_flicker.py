"""TwinPort Labs: how much each half of a recorded split screen changes, clip by clip.

  python -I views_flicker.py RUN_DIR [--gap 6] [--fps 60]

RUN_DIR is a showcase run (master.mkv, timeline.json). For each clip, frames are decoded at
320 px per half, in grey, and each half is compared with itself `gap` frames later (100 ms at
60 fps, about two frames of each view while they alternate at 40 fps in all). On a still scene
the mean absolute difference is the flicker: what changes with nothing moving. Also counted:
the share of pixels that change by more than 24 levels (visible pops), and how many captured
frames differ at all (each view's frame rate as the capture sees it).
"""
import json
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat

HALF_W, H = 320, 180


def frames(video, start, end, fps, width):
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(["ffmpeg", "-v", "error", "-ss", f"{start:.3f}", "-to", f"{end:.3f}", "-i", str(video),
                        "-vf", f"fps={fps},scale={width}:{H},format=gray", str(pathlib.Path(d, "f%05d.png"))],
                       check=True)
        return [Image.open(p).copy() for p in sorted(pathlib.Path(d).glob("f*.png"))]


def stats(images, gap):
    if len(images) <= gap:
        return None
    mean, pops, changed = [], [], 0
    for a, b in zip(images, images[gap:]):
        diff = ImageChops.difference(a, b)
        mean.append(ImageStat.Stat(diff).mean[0])
        hist = diff.histogram()
        pops.append(sum(hist[25:]) / (a.width * a.height))
    for a, b in zip(images, images[1:]):
        changed += ImageChops.difference(a, b).getbbox() is not None
    return {"mean_diff": sum(mean) / len(mean), "pops_pct": 100 * sum(pops) / len(pops),
            "changed_frames_per_s": changed / (len(images) / 60)}


def main():
    run = pathlib.Path(sys.argv[1])
    gap = int(sys.argv[sys.argv.index("--gap") + 1]) if "--gap" in sys.argv else 6
    timeline = json.loads((run / "timeline.json").read_text(encoding="utf-8"))
    out = {}
    for name, clip in timeline.get("clips", {}).items():
        if "end" not in clip:
            continue
        images = frames(run / "master.mkv", clip["start"] + 1, clip["end"], 60, 2 * HALF_W)
        halves = {side: [im.crop((x, 0, x + HALF_W, H)) for im in images] for side, x in (("left", 0), ("right", HALF_W))}
        out[name] = {side: stats(ims, gap) for side, ims in halves.items()}
        print(name, json.dumps(out[name]))
    (run / "flicker.json").write_text(json.dumps(out, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
