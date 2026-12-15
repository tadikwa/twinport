"""TwinPort Labs: image stability of each view, measured on its own frames.

  python -I view_stability.py VIDEO [--timeline timeline.json] [--region NAME=x,y,w,h ...] [--out DIR]
                               [--size WxH] [--dup LEVELS] [--skip S] [--unit-times DUMP.txt]
  python -I view_stability.py --self-test

VIDEO is a window recording (showcase master.mkv) or a raw H.264 dump of the P2 stream. Each
region (fractions of the frame, default the whole frame) is decoded at --size (320x180) in grey.
Repeated captures of one game frame are dropped (mean difference under --dup, 0.1 levels), so
only the game's own frames count: check the kept fps against the runner's presents. On each clip of the timeline (or the whole video), for the kept frames:

- luma: mean brightness, its spread and its largest jump between two frames (exposure pumping);
- mad: mean absolute difference between successive frames (all changes, motion included);
- instability (still camera): changed_pct, the share of pixels that move by 8 levels or more from
  one frame to the next, unstable_tiles_pct, the share of 10x10 tiles whose mean change is 2
  levels or more, and mad-<clip>-<region>.png, the mean change of each tile (white = the most).
  On a still scene with a still camera any change is the render itself: solo gives the floor;
- flashes: a 32x18 tile that jumps by 8 levels or more and comes back the next frame (A, B, A).
  A still scene's natural changes (people walking, leaves) rarely come back within one frame:
  this is the flicker. Reported per second, the share of frames with a flash, the large ones
  (16 levels or more), and the tiles where they gather.

--unit-times: VIDEO is a host dump (TWINPORT_HOST_DUMP, every unit one rendered P2 frame) and its
.txt gives each unit's time.monotonic(); clips are cut by those times and the timeline's
t0_monotonic. Use --dup 0 there: every frame is the game's own.

Writes stability.json (heat-<clip>-<region>.png, flash counts per tile, and the mad PNG) into --out.
Needs ffmpeg on PATH and Pillow.
"""
import json
import pathlib
import subprocess
import sys

from PIL import Image, ImageChops, ImageStat

W, H = 320, 180
TX, TY = 32, 18
DUP, FLASH, BIG = 0.1, 8, 16
MOVED, TILE_MOVED = 8, 2


def decode(video, region, start=None, end=None):
    """Grey 320x180 frames of a region (x, y, w, h fractions) of the video between start and end (s)."""
    x, y, w, h = region
    crop = f"crop=iw*{w}:ih*{h}:iw*{x}:ih*{y}," if region != (0, 0, 1, 1) else ""
    cmd = ["ffmpeg", "-v", "error"]
    if start is not None:
        cmd += ["-ss", f"{start:.3f}"]
    if end is not None:
        cmd += ["-to", f"{end:.3f}"]
    cmd += ["-i", str(video), "-fps_mode", "passthrough", "-vf", f"{crop}scale={W}:{H}:flags=area,format=gray",
            "-f", "rawvideo", "-"]
    raw = subprocess.run(cmd, check=True, capture_output=True).stdout
    size = W * H
    return [Image.frombytes("L", (W, H), raw[i:i + size]) for i in range(0, len(raw) - size + 1, size)]


def mean(im):
    return ImageStat.Stat(im).mean[0]


def measure(images, seconds):
    """Stability figures of one region's frames over `seconds`."""
    kept = images[:1]
    for im in images[1:]:
        if mean(ImageChops.difference(im, kept[-1])) >= DUP:
            kept.append(im)
    n = len(kept)
    if n < 3:
        return {"frames": n}
    luma = [mean(im) for im in kept]
    jumps = [abs(b - a) for a, b in zip(luma, luma[1:])]
    diffs = [ImageChops.difference(b, a) for a, b in zip(kept, kept[1:])]
    mads = sorted(mean(d) for d in diffs)
    changed = [sum(d.histogram()[MOVED:]) / (W * H) for d in diffs]
    tile_w, tile_h = max(1, W // 10), max(1, H // 10)
    small = [d.resize((tile_w, tile_h), Image.BOX) for d in diffs]
    unstable = [sum(small_d.histogram()[TILE_MOVED:]) / (tile_w * tile_h) for small_d in small]
    acc = [0] * (tile_w * tile_h)
    for d in small:
        for t, v in enumerate(d.tobytes()):
            acc[t] += v
    mad_tiles = (tile_w, tile_h, [v / len(small) for v in acc])
    tiles = [im.resize((TX, TY), Image.BOX).tobytes() for im in kept]
    heat = [0] * (TX * TY)
    flashes = big = frames_with = 0
    for i in range(1, n - 1):
        a, b, c = tiles[i - 1], tiles[i], tiles[i + 1]
        hit = False
        for t in range(TX * TY):
            d = b[t] - a[t]
            if abs(d) >= FLASH and abs(c[t] - a[t]) * 3 <= abs(d):
                flashes += 1
                big += abs(d) >= BIG
                heat[t] += 1
                hit = True
        frames_with += hit
    avg = sum(luma) / n
    return {
        "frames": n, "fps": round(n / seconds, 1),
        "luma_mean": round(avg, 2), "luma_sd": round((sum((v - avg) ** 2 for v in luma) / n) ** .5, 3),
        "luma_jump_mean": round(sum(jumps) / len(jumps), 3), "luma_jump_max": round(max(jumps), 2),
        "mad_mean": round(sum(mads) / len(mads), 3), "mad_p99": round(mads[int(.99 * (len(mads) - 1))], 3),
        "flashes_per_s": round(flashes / seconds, 2), "big_flashes_per_s": round(big / seconds, 2),
        "frames_with_flash_pct": round(100 * frames_with / (n - 2), 2),
        "changed_pct": round(100 * sum(changed) / len(changed), 3),
        "unstable_tiles_pct": round(100 * sum(unstable) / len(unstable), 3), "heat": heat, "mad_tiles": mad_tiles,
    }


def heat_png(heat, path):
    top = max(heat) or 1
    im = Image.frombytes("L", (TX, TY), bytes(min(255, 255 * v // top) for v in heat))
    im.resize((TX * 10, TY * 10), Image.NEAREST).save(path)


def mad_png(mad_tiles, path):
    w, h, vals = mad_tiles
    top = max(vals) or 1
    im = Image.frombytes("L", (w, h), bytes(min(255, int(255 * v / top)) for v in vals))
    im.resize((w * 8, h * 8), Image.NEAREST).save(path)


def parse_region(text):
    name, _, box = text.partition("=")
    x, y, w, h = (float(v) for v in box.split(","))
    return name, (x, y, w, h)


def main(argv):
    video = pathlib.Path(argv[0])
    global W, H, DUP
    opts = {"--timeline": None, "--out": None, "--size": "320x180", "--dup": str(DUP), "--skip": "3"}
    regions = {}
    i = 1
    while i < len(argv):
        if argv[i] == "--region":
            name, box = parse_region(argv[i + 1])
            regions[name] = box
        else:
            opts[argv[i]] = argv[i + 1]
        i += 2
    W, H = (int(v) for v in opts["--size"].split("x"))
    DUP = float(opts["--dup"])
    regions = regions or {"all": (0, 0, 1, 1)}
    out = pathlib.Path(opts["--out"] or video.parent)
    clips = {"whole": {"start": None, "end": None}}
    if opts["--timeline"]:
        clips = {k: v for k, v in json.loads(pathlib.Path(opts["--timeline"]).read_text(encoding="utf-8"))
                 ["clips"].items() if "end" in v}
    report = {}
    tl = json.loads(pathlib.Path(opts["--timeline"]).read_text(encoding="utf-8")) if opts["--timeline"] else {}
    if opts.get("--unit-times"):
        times = [float(line.split()[3]) for line in pathlib.Path(opts["--unit-times"]).read_text().splitlines()]
        every = {name: decode(video, box) for name, box in regions.items()}
    for clip, c in clips.items():
        # skip the first seconds of a clip (the scene settles after the step that opens it)
        start = c["start"] + float(opts["--skip"]) if c["start"] is not None else None
        for name, box in regions.items():
            if opts.get("--unit-times"):
                lo, hi = tl["t0_monotonic"] + start, tl["t0_monotonic"] + c["end"]
                images = [im for im, t in zip(every[name], times) if lo <= t <= hi]
            else:
                images = decode(video, box, start, c["end"])
            seconds = (c["end"] - start) if start is not None else max(1, len(images)) / 60
            r = measure(images, seconds)
            if "heat" in r:
                heat_png(r.pop("heat"), out / f"heat-{clip}-{name}.png")
                mad_png(r.pop("mad_tiles"), out / f"mad-{clip}-{name}.png")
            report.setdefault(clip, {})[name] = r
            print(f"{clip:12} {name:6} " + " ".join(f"{k}={v}" for k, v in r.items()), flush=True)
    (out / "stability.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


def self_test():
    import random
    rnd = random.Random(1)
    base = Image.frombytes("L", (W, H), bytes(rnd.randrange(60, 200) for _ in range(W * H)))
    still = [base] * 3 + [base.copy() for _ in range(45)]
    r = measure(still, 2)
    assert r["frames"] == 1, r  # repeated captures only
    # 48 distinct frames, slight noise (moving but steady scene): no flash
    noisy = [Image.eval(base, lambda v, k=k: min(255, v + (k % 2))) for k in range(48)]
    r = measure(noisy, 2)
    assert r["flashes_per_s"] == 0, r
    # one frame in 6 has a bright patch that goes away the next frame: flashes in that tile only
    frames = []
    for k in range(48):
        im = Image.eval(base, lambda v, k=k: min(255, v + (k % 2)))
        if k % 6 == 3:
            im.paste(255, (100, 50, 110, 60))
        frames.append(im)
    r = measure(frames, 2)
    assert r["flashes_per_s"] > 0 and r["big_flashes_per_s"] > 0, r
    hot = [t for t, v in enumerate(r["heat"]) if v]
    assert hot == [5 * TX + 10], hot
    # a lasting change (a door opening) is not a flash
    step = [base] + [Image.eval(base, lambda v, k=k: min(255, v + 40 + (k % 2))) for k in range(30)]
    r = measure(step, 2)
    assert r["flashes_per_s"] == 0, r
    # a still frame with one shimmering patch (a new value every frame): changed pixels and unstable tiles there
    shimmer = []
    for k in range(40):
        im = base.copy()
        im.paste(40 + 60 * (k % 3), (0, 0, 20, 20))
        shimmer.append(im)
    r = measure(shimmer, 2)
    assert abs(r["changed_pct"] - 100 * 400 / (W * H)) < 0.01, r
    assert abs(r["unstable_tiles_pct"] - 100 * 4 / (32 * 18)) < 0.01, r  # 2x2 of the 32x18 tiles of 10x10 pixels
    w, h, vals = r["mad_tiles"]
    assert [t for t, v in enumerate(vals) if v] == [0, 1, w, w + 1], vals[:3]
    print("self-test ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    elif len(sys.argv) > 1:
        main(sys.argv[1:])
    else:
        print(__doc__)
