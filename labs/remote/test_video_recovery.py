"""Self-check without the game: NVENC failing three times falls back to libx264 and the video flows.
Usage: python test_video_recovery.py (runs fake_view.py for the picture)."""
import os, sys, threading, time, subprocess, asyncio
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import game_video as g
fake = subprocess.Popen([sys.executable, os.path.join(HERE, "fake_view.py"), "640x360", "20"], cwd=HERE)
enc = g.SecondViewEncoder(size=(640, 360), bitrate=2_000_000)
real = enc.open_codec
def flaky():
    if enc.encoder == "h264_nvenc":
        raise RuntimeError("NVENC simulé en panne")
    return real()
enc.open_codec = flaky
async def main():
    entry = enc.subscribe()
    enc.start()
    got = 0
    end = time.monotonic() + 12
    while time.monotonic() < end and got < 10:
        try:
            await asyncio.wait_for(entry[1].get(), 1)
            got += 1
        except asyncio.TimeoutError:
            pass
    enc.stop(); enc.join(3)
    return got
got = asyncio.run(main())
fake.kill()
assert enc.encoder == "libx264", enc.encoder
assert got >= 10, got
assert not enc.is_alive()
print("nvenc fallback ok", got, enc.failures)
