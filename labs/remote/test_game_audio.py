"""Self-check without the game: a faint tone played by another process is captured, sent by WebRTC and received;
pairs of old and new sides keep their video. Usage: python test_game_audio.py"""
import array, asyncio, math, os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import game_audio as g

if sys.argv[1:] == ["tone"]:
    speaker, n, end = g.Speaker(), 0, time.monotonic() + 20
    while time.monotonic() < end:
        tone = array.array("h", (round(200 * math.sin(2 * math.pi * 500 * (n * 960 + i // 2) / 48000)) for i in range(1920)))
        speaker.play(tone.tobytes())
        n += 1
        time.sleep(.0195)
    raise SystemExit

from aiortc import RTCPeerConnection, RTCSessionDescription


async def main():
    other = subprocess.Popen([sys.executable, __file__, "tone"])
    g.find_process = lambda _name: other.pid
    source = g.GameAudio()
    source.start()
    host, client = RTCPeerConnection(), RTCPeerConnection()
    got = asyncio.get_running_loop().create_future()
    client.on("track", lambda track: got.set_result(track))
    try:
        client.addTransceiver("audio", direction="recvonly")
        await client.setLocalDescription(await client.createOffer())
        host.addTransceiver(g.GameAudioTrack(source), direction="sendonly")
        await host.setRemoteDescription(client.localDescription)
        await host.setLocalDescription(await host.createAnswer())
        await client.setRemoteDescription(host.localDescription)
        track, peaks, begin = await got, [], time.monotonic()
        for _ in range(300):
            frame = await asyncio.wait_for(track.recv(), 5)
            peaks.append(max(array.array("h", bytes(frame.planes[0])[:frame.samples * 4])))
        rate = 300 / (time.monotonic() - begin)
        loud = sum(p > 100 for p in peaks[100:])
        print(f"{rate:.1f} trames/s, crête {max(peaks)}, trames sonores {loud}/200, paquets {source.packets}")
        assert 45 < rate < 56 and 120 < max(peaks) < 400 and loud > 190
    finally:
        await host.close()
        await client.close()
        source.stop()
        other.kill()
    source.join(3)
    assert not source.is_alive() and not source.tracks


asyncio.run(main())
print("game audio chain ok")
