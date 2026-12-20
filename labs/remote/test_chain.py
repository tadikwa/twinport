"""Self-check without the game: pairing, picture, sound section and motors between a host and a client of this folder.
Usage: python test_chain.py IPv4 [folder of another host version, e.g. 0.8.0-beta6]"""
import asyncio, mmap, os, struct, subprocess, sys, tempfile, time
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from aiohttp import ClientSession
from client_core import acquire, connection, pair, play_session, restrict_ice
from lan import Endpoint, split_invite

ADDRESS, HOST = sys.argv[1], Path(sys.argv[2]) if len(sys.argv) > 2 else HERE
PAD = {"axes": [.5, 0, 0, 0], "buttons": [0] * 17}


async def session(endpoint, trust, old_client):
    kinds, pictures, motors, done = set(), [], set(), asyncio.Event()
    page = mmap.mmap(-1, 32, tagname="Local\\TwinPortRemotePad")
    tasks = []

    async def drain(track):
        while True:
            frame = await track.recv()
            if track.kind == "video":
                pictures.append(time.monotonic())

    def on_track(track):
        kinds.add(track.kind)
        tasks.append(asyncio.create_task(drain(track)))

    def on_state(message):
        motors.add(tuple(message.get("motors", ())))

    async with ClientSession() as http, connection(http, endpoint, trust) as ws:
        joined = await acquire(ws, trust)
        announced = joined.get("audio")
        if old_client:
            joined.pop("audio", None)
        play = asyncio.create_task(play_session(ws, joined, lambda: PAD, on_state, on_track, lambda: not done.is_set(), None,
                                                lambda: time.monotonic() - pictures[-1] if pictures else None))
        for n in range(60):
            await asyncio.sleep(.1)
            if n > 30:
                struct.pack_into("<I", page, 28, 200 | 40 << 8 | (int(time.monotonic() * 1000) & 0xFFFF) << 16)
        done.set()
        await asyncio.wait_for(play, 5)
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
    page.close()
    return announced, kinds, len(pictures), motors


async def main():
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as state:
        view = subprocess.Popen([sys.executable, str(HERE / "fake_view.py"), "1280x720", "40"])
        host = subprocess.Popen([sys.executable, str(HOST / "native_host.py"), "--bind", ADDRESS, "--port", "8786",
                                 "--pair-port", "8787", "--state", state], stderr=open(os.devnull, "w"))
        try:
            invitation = Path(state) / "invitation.txt"
            for _ in range(100):
                if invitation.exists():
                    break
                await asyncio.sleep(.1)
            await asyncio.sleep(1)
            text = invitation.read_text(encoding="ascii").strip()
            endpoint = Endpoint(split_invite(text)[0], "test", ADDRESS, 8786, 8787)
            restrict_ice(ADDRESS)
            trust = await pair(endpoint, text)
            for old_client in (False, True):
                announced, kinds, pictures, motors = await session(endpoint, trust, old_client)
                print(f"client {'ancien' if old_client else 'nouveau'} : son annoncé {announced}, pistes {sorted(kinds)}, "
                      f"{pictures} images, moteurs {sorted(motors)}", flush=True)
                assert pictures > 60
                assert ("audio" in kinds) == bool(announced and not old_client)
                if announced:
                    assert (200, 40) in motors and (0, 0) in motors
                await asyncio.sleep(1)
        finally:
            host.terminate()
            view.terminate()


asyncio.run(main())
print("remote chain ok")
