"""TwinPort LAN proof of concept. No game, desktop capture or hardware codec."""
import argparse
import asyncio
from collections import defaultdict, deque
from dataclasses import dataclass, field
from functools import partial
from ipaddress import IPv4Address, IPv4Network
import json
import logging
import os
from pathlib import Path
import re
import secrets
import ssl
import time

from aiohttp import WSCloseCode, WSMsgType, web
from aiortc import RTCConfiguration, RTCPeerConnection, RTCRtpSender, RTCSessionDescription
import aioice.ice

from game_audio import GameAudioTrack
from game_video import GameVideo
from video import SeatVideo

ROOT = Path(__file__).resolve().parent
ZERO = {"axes": [0.0] * 4, "buttons": [0.0] * 17}
STALE_SECONDS = 0.250
# Commands drive P2 only while P2's pictures flow: sent by this host and shown by the client this recently.
# Without them only START and BACK pass: P2 has no view before joining, and must still be able to join.
VIDEO_STALE_SECONDS = 1.0
MENU_BUTTONS = (8, 9)  # BACK, START in the standard gamepad order
RESERVE_SECONDS = 10
MAX_SEQUENCE = 2 ** 32 - 1
SUBNETS = tuple(map(IPv4Network, ("127.0.0.0/8", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))
LOG = logging.getLogger("twinport")


def time_now():
    return time.monotonic()


def pad_state(message):
    axes, buttons = message.get("axes"), message.get("buttons")
    if not isinstance(axes, list) or not isinstance(buttons, list):
        return None
    if len(axes) != 4 or len(buttons) != 17:
        return None
    if any(type(x) not in (int, float) or not -1 <= x <= 1 for x in axes):
        return None
    if any(type(x) not in (int, float) or not 0 <= x <= 1 for x in buttons):
        return None
    return {"axes": axes, "buttons": buttons}


@dataclass
class Seat:
    number: int
    generation: int = 0
    token: str = ""
    ws: web.WebSocketResponse | None = None
    peer: RTCPeerConnection | None = None
    video: SeatVideo | None = None
    audio: object = None
    reserve_until: float = 0.0
    sequence: int = -1
    lease: int = 0
    last_input: float = 0.0
    pad: dict = field(default_factory=lambda: ZERO)
    active: bool = False
    count: int = 0

    def video_fresh(self, now):
        """A picture of this seat left for its client within VIDEO_STALE_SECONDS (the tracks stamp sent_at)."""
        return self.video is not None and now - getattr(self.video, "sent_at", -1e9) < VIDEO_STALE_SECONDS

    def neutral(self, reason):
        if self.active:
            LOG.info("P%s neutralisé, %s, %s états acceptés", self.number, reason, self.count)
            self.lease += 1
        self.active = False
        self.pad = ZERO

    def release(self):
        self.neutral("détachement")
        self.ws = None
        self.token = ""
        self.reserve_until = 0.0

    async def close_media(self):
        peer, self.peer = self.peer, None
        video, self.video = self.video, None
        audio, self.audio = self.audio, None
        for track in (video, audio):
            if track:
                track.stop()
        if peer:
            try:
                # Measured in game: closing a live peer at host stop waited ~60 s (aiohttp's shutdown limit).
                async with asyncio.timeout(2):
                    await peer.close()
            except TimeoutError:
                LOG.warning("P%s : fermeture WebRTC abandonnée après 2 s", self.number)


class Host:
    # TwinPort Labs Remote: seat 2 gets the second player's real view and drives the plugin's remote pad.
    game_video = None
    remote_pad = None
    remote_hud = None
    game_audio = None

    def __init__(self, code, name, port, network):
        self.code = code
        self.origin = f"https://{name}:{port}"
        self.host = f"{name}:{port}"
        self.network = network
        self.seats = [Seat(n) for n in (2, 3, 4)]
        self.failures = defaultdict(deque)
        self.connections = set()

    @web.middleware
    async def guard(self, request, handler):
        try:
            local_client = IPv4Address(request.remote) in self.network
        except (ValueError, TypeError):
            local_client = False
        if not local_client or request.host != self.host:
            raise web.HTTPForbidden()
        if request.path == "/connect" and request.headers.get("Origin") != self.origin:
            raise web.HTTPForbidden()
        response = await handler(request)
        if not isinstance(response, web.WebSocketResponse):
            response.headers["Cache-Control"] = "no-store"
            response.headers["X-Content-Type-Options"] = "nosniff"
            response.headers["Content-Security-Policy"] = (
                "default-src 'none'; script-src 'self'; style-src 'self'; "
                f"connect-src 'self' {self.origin.replace('https:', 'wss:')}; "
                "base-uri 'none'; frame-ancestors 'none'; form-action 'none'"
            )
        return response

    def app(self):
        app = web.Application(middlewares=[self.guard], client_max_size=16_384)
        for url, file, content_type in (
            ("/", "index.html", "text/html"),
            ("/ui.css", "ui.css", "text/css"),
            ("/ui.js", "ui.js", "text/javascript"),
        ):
            app.router.add_get(url, partial(self.serve, file, content_type))
        app.router.add_get("/connect", self.connect)
        app.cleanup_ctx.append(self.lifecycle)
        app.on_shutdown.append(self.close_connections)
        return app

    async def serve(self, file, content_type, _request):
        return web.Response(text=(ROOT / file).read_text(encoding="utf-8"), content_type=content_type)

    async def lifecycle(self, _app):
        worker = asyncio.create_task(self.watch_connections())
        yield
        worker.cancel()
        await asyncio.gather(worker, return_exceptions=True)
        for seat in self.seats:
            await seat.close_media()

    async def close_connections(self, _app):
        # on_shutdown, before aiohttp waits for its handlers: an open WebSocket held the host's stop for ~3 s.
        await asyncio.gather(*(ws.close(code=WSCloseCode.GOING_AWAY, message=b"host stopping")
                               for ws in list(self.connections)), return_exceptions=True)

    async def watch_connections(self):
        while True:
            now = time_now()
            for seat in self.seats:
                if seat.pad is not ZERO and now - seat.last_input >= STALE_SECONDS:  # a blind START held, too
                    seat.neutral("silence ≥250 ms")
                elif seat.active and not seat.video_fresh(now):
                    seat.neutral("vidéo périmée")
                self.pad_out(seat)
                if not seat.ws and seat.token and now >= seat.reserve_until:
                    LOG.info("P%s, réservation expirée", seat.number)
                    seat.release()
            for ip, attempts in tuple(self.failures.items()):
                while attempts and now - attempts[0] > 60:
                    attempts.popleft()
                if not attempts:
                    del self.failures[ip]
            await asyncio.sleep(.025)

    def allocate(self, message, ip):
        now = time_now()
        token = message.get("resume")
        if isinstance(token, str) and token.isascii() and 0 < len(token) <= 64:
            for seat in self.seats:
                if seat.token and secrets.compare_digest(seat.token, token):
                    if seat.ws or now < seat.reserve_until:
                        return seat, None
            return None, "reprise_expirée"
        attempts = self.failures.get(ip)
        if attempts and len(attempts) >= 5:
            return None, "réessayez_dans_une_minute"
        code = message.get("code")
        if not isinstance(code, str) or not (len(code) == 6 and code.isascii() and code.isdigit()
                                               and secrets.compare_digest(code, self.code)):
            self.failures[ip].append(now)
            return None, "code_incorrect"
        requested = message.get("seat", 0)
        if type(requested) is not int or requested not in (0, 2, 3, 4):
            return None, "slot_invalide"
        for seat in self.seats:
            if requested in (0, seat.number) and not seat.ws and (not seat.token or now >= seat.reserve_until):
                return seat, None
        return None, "slot_indisponible"

    async def connect(self, request):
        if len(self.connections) >= 12:
            raise web.HTTPServiceUnavailable()
        ws = web.WebSocketResponse(max_msg_size=16_384, heartbeat=5)
        self.connections.add(ws)
        seat = None
        hud = None
        try:
            await ws.prepare(request)
            msg = await ws.receive(timeout=5)
            data = self.parse(msg)
            if data.get("type") != "join":
                return ws
            seat, error = self.allocate(data, request.remote)
            if error:
                await ws.send_json({"type": "error", "reason": error})
                return ws
            old = seat.ws
            seat.neutral("changement de connexion")
            seat.generation += 1
            g = seat.generation
            seat.token = secrets.token_urlsafe(24)
            seat.ws = ws
            seat.sequence = -1
            seat.lease = 0
            seat.count = 0
            seat.last_input = 0.0
            await seat.close_media()
            if old:
                await old.close(code=4001, message=b"seat resumed")
            if seat.ws is not ws:
                return ws
            await ws.send_json({"type": "joined", "seat": seat.number, "generation": g, "lease": seat.lease,
                                "resume": seat.token, "audio": bool(self.game_audio and seat.number == 2)})
            LOG.info("P%s appairé, génération %s", seat.number, g)
            if self.remote_hud and seat.number == 2:
                hud = asyncio.create_task(self.push_hud(ws, g))
            await self.read_commands(ws, seat, g)
        except (asyncio.TimeoutError, ConnectionError):
            pass
        finally:
            if hud:
                hud.cancel()
                await asyncio.gather(hud, return_exceptions=True)
            self.connections.discard(ws)
            if seat and seat.ws is ws:
                seat.neutral("connexion terminée")
                if self.remote_pad and seat.number == 2:
                    self.remote_pad.write(ZERO)  # at rest now, not the last held stick until the plugin's 250 ms timeout
                seat.ws = None
                seat.reserve_until = time_now() + RESERVE_SECONDS
                await seat.close_media()
                LOG.info("P%s déconnecté, réservation %s s", seat.number, RESERVE_SECONDS)
            await ws.close()
        return ws

    async def push_hud(self, ws, generation):
        """P2's HUD from the plugin to its client, when it changes (its frames leave before the overlay)."""
        last = ""
        while not ws.closed:
            text = self.remote_hud.read()
            if text is not None and text != last:
                await ws.send_json({"type": "hud", "generation": generation, "text": text})
                last = text
            await asyncio.sleep(1 / 30)

    @staticmethod
    def parse(msg):
        if msg.type == WSMsgType.TEXT:
            try:
                value = json.loads(msg.data)
                if isinstance(value, dict):
                    return value
            except (ValueError, RecursionError):
                pass
        return {}

    async def read_commands(self, ws, seat, generation):
        last_ack = 0.0
        job = None
        try:
            async for message in ws:
                if seat.ws is not ws:
                    break
                msg = self.parse(message)
                kind = msg.get("type")
                if type(msg.get("generation")) is not int or msg["generation"] != generation:
                    continue
                if kind == "leave":
                    seat.neutral("départ")
                    if self.remote_pad and seat.number == 2:
                        self.remote_pad.write(ZERO)  # before release() drops the seat's connection
                    seat.release()
                    await seat.close_media()
                    LOG.info("P%s libéré", seat.number)
                    break
                if kind == "neutral":
                    if msg.get("lease") == seat.lease and self.next_sequence(seat, msg):
                        seat.neutral("manette absente ou page masquée")
                        await self.ack(ws, seat)
                elif kind == "input":
                    state = pad_state(msg)
                    now = time_now()
                    shown = msg.get("video")  # ms since the client showed its last picture
                    if (state is None or type(msg.get("lease")) is not int or msg["lease"] != seat.lease
                            or now - seat.last_input < .008 or not self.next_sequence(seat, msg)):
                        continue
                    if type(shown) is not int or shown > VIDEO_STALE_SECONDS * 1000 or not seat.video_fresh(now):
                        # The lease ends with the pictures: P2 is never driven blind, nor by an old stick.
                        if seat.active:
                            seat.neutral("vidéo périmée")
                            await self.ack(ws, seat)
                        buttons = [v if i in MENU_BUTTONS else 0.0 for i, v in enumerate(state["buttons"])]
                        seat.pad = {"axes": [0.0] * 4, "buttons": buttons} if any(buttons) else ZERO
                        seat.last_input = now
                        self.pad_out(seat)
                        if now - last_ack >= .08:
                            await self.ack(ws, seat)
                            last_ack = now
                        continue
                    seat.pad, seat.last_input = state, now
                    self.pad_out(seat)
                    if not seat.active:
                        LOG.info("P%s reçoit les états de manette", seat.number)
                    seat.active = True
                    seat.count += 1
                    if now - last_ack >= .08:
                        await self.ack(ws, seat)
                        last_ack = now
                elif kind == "status":
                    now = time_now()
                    if now - last_ack >= .08:
                        await self.ack(ws, seat)
                        last_ack = now
                elif kind == "offer" and (job is None or job.done()) and seat.peer is None:
                    job = asyncio.create_task(self.negotiate(ws, seat, msg))
        finally:
            if job:
                job.cancel()
                await asyncio.gather(job, return_exceptions=True)

    async def negotiate(self, ws, seat, msg):
        try:
            async with asyncio.timeout(6):
                await self.answer(ws, seat, msg)
        except (ValueError, TypeError, AttributeError, IndexError, ConnectionError, asyncio.TimeoutError):
            if seat.ws is ws:
                await seat.close_media()
                await ws.send_json({"type": "video_error"})

    def pad_out(self, seat):
        # A connected seat keeps its controller slot in the game, at rest when it is neutral.
        if self.remote_pad and seat.number == 2 and seat.ws:
            # Stamped with the state's own reception: the plugin's 250 ms limit counts from there.
            self.remote_pad.write(seat.pad, time_now() - seat.last_input if seat.active else 0.0)

    @staticmethod
    def next_sequence(seat, msg):
        seq = msg.get("seq")
        if type(seq) is not int or not seat.sequence < seq <= MAX_SEQUENCE:
            return False
        seat.sequence = seq
        return True

    async def ack(self, ws, seat):
        motors = self.remote_pad.motors() if self.remote_pad and seat.number == 2 and seat.active else None
        await ws.send_json({"type": "echo", "seq": seat.sequence, "count": seat.count, "active": seat.active,
                            "lease": seat.lease, "video": seat.video_fresh(time_now()), "motors": motors or [0, 0],
                            **seat.pad})

    async def answer(self, ws, seat, msg):
        if seat.ws is not ws:
            return
        sdp = msg.get("sdp")
        real = seat.number == 2 and self.game_video is not None
        sections = sorted(re.findall(r"\nm=(\w+) ", sdp)) if isinstance(sdp, str) and len(sdp) <= 12_000 else None
        sound = sections == ["audio", "video"] and real and self.game_audio is not None
        if sections != ["video"] and not sound:
            raise ValueError("one video section required, and the sound only where the host announced it")
        peer = RTCPeerConnection(RTCConfiguration(iceServers=[]))
        video = GameVideo(self.game_video) if real else SeatVideo(seat.number)
        mime = "video/h264" if real else "video/vp8"
        seat.peer, seat.video = peer, video
        # aiortc picks the codecs when the offer is set: the transceiver and its preference come first,
        # or the answer keeps VP8 and the H.264 packets go out through the VP8 packetiser.
        codecs = [c for c in RTCRtpSender.getCapabilities("video").codecs if c.mimeType.lower() == mime]
        transceiver = peer.addTransceiver(video, direction="sendonly")
        transceiver.setCodecPreferences(codecs)
        if sound:
            seat.audio = GameAudioTrack(self.game_audio)
            peer.addTransceiver(seat.audio, direction="sendonly")
        if real:
            # aiortc answers PLI/FIR only for frames it encodes itself; ours are already H.264.
            asked, picture_lost = [0.0], transceiver.sender._send_keyframe

            def key_on_loss():
                picture_lost()
                if time_now() - asked[0] > .5:
                    asked[0] = time_now()
                    self.game_video.key_frame()
            transceiver.sender._send_keyframe = key_on_loss

        @peer.on("connectionstatechange")
        async def media_state():
            # The pictures are gone while the commands may still pass: P2 is not driven blind.
            if peer.connectionState == "failed" and seat.peer is peer and seat.ws is ws:
                LOG.info("P%s, liaison vidéo perdue", seat.number)
                seat.neutral("vidéo perdue")
                await ws.close(code=4002, message=b"media failed")
        await peer.setRemoteDescription(RTCSessionDescription(type="offer", sdp=sdp))
        await peer.setLocalDescription(await peer.createAnswer())
        if seat.ws is ws and seat.peer is peer:
            await ws.send_json({"type": "answer", "sdp": peer.localDescription.sdp})
            rtpmap = next((line for line in peer.localDescription.sdp.splitlines() if line.startswith("a=rtpmap:")), "?")
            LOG.info("P%s, %s, réponse %s", seat.number,
                     "vue réelle H.264 (NVENC) préparée" if real else "flux synthétique VP8 préparé", rtpmap)


def setup_ice(bind):
    # aioice 0.15.1 has no public interface allowlist. Limit its address
    # enumeration in this standalone process, before any peer is created.
    aioice.ice.get_host_addresses = lambda use_ipv4, use_ipv6: [bind] if use_ipv4 else []


def server_tls(cert, key):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(cert, key)
    return ctx


async def serve_host(host, args, tls):
    runner = web.AppRunner(host.app(), access_log=None)
    await runner.setup()
    try:
        # Only publish the new invitation after the socket has been acquired.
        await web.TCPSite(runner, host=args.bind, port=args.port, ssl_context=tls).start()
        (args.state_dir / "pair-code.txt").write_text(host.code + "\n", encoding="ascii")
        (args.state_dir / "host.pid").write_text(str(os.getpid()) + "\n", encoding="ascii")
        request_stop = args.state_dir / "stop-host"
        request_stop.unlink(missing_ok=True)
        LOG.info("TwinPort Host, %s, accès %s. Code dans le dossier local.", host.origin, host.network)
        while not request_stop.exists():
            await asyncio.sleep(.5)
        request_stop.unlink(missing_ok=True)
    finally:
        await runner.cleanup()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--prefix", type=int, default=24)
    parser.add_argument("--name", help="Nom HTTPS si différent de l'IP de bind")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--state-dir", type=Path, default=ROOT / ".local")
    parser.add_argument("--cert", type=Path)
    parser.add_argument("--key", type=Path)
    args = parser.parse_args()
    address = IPv4Address(args.bind)
    network = IPv4Network((address, args.prefix if not address.is_loopback else 8), strict=False)
    if not any(network.subnet_of(subnet) for subnet in SUBNETS) or address in (network.network_address, network.broadcast_address):
        parser.error("adresse privée IPv4 ou loopback et préfixe correspondant requis")
    if not 1024 <= args.port <= 65535:
        parser.error("port dans 1024..65535 requis")
    name = args.name or args.bind
    if not name or not name.isascii() or any(not (c.isalnum() or c in ".-") for c in name):
        parser.error("nom HTTPS ASCII invalide")
    args.state_dir.mkdir(parents=True, exist_ok=True)
    tls = server_tls(args.cert or args.state_dir / "host.pem", args.key or args.state_dir / "host-key.pem")
    code = f"{secrets.randbelow(1_000_000):06}"
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s %(message)s")
    logging.getLogger("aioice").setLevel(logging.WARNING)
    setup_ice(args.bind)
    host = Host(code, name, args.port, network)
    try:
        asyncio.run(serve_host(host, args, tls))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
