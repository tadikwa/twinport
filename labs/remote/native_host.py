"""TwinPort native LAN host. Reuses the Browser render and seat service."""
import argparse
import asyncio
from hashlib import sha256
from ipaddress import IPv4Address, IPv4Network
import json
import logging
from pathlib import Path
import secrets
import socket
import sys
import time

from aiohttp import web
from zeroconf import IPVersion, Zeroconf

from game_audio import GameAudio
from game_video import SecondViewEncoder
from host import ZERO, Host, server_tls, setup_ice
from identity import issue, save
from lan import Endpoint, advertisement, auto_bind, invite_text, private
from remote_hud import RemoteHud
from remote_pad import RemotePad

ROOT = Path(__file__).resolve().parent
LOG = logging.getLogger("twinport.native")
PAIR_SECONDS = 180
MAX_ATTEMPTS = 5


class NativeHost(Host):
    def __init__(self, state, endpoint, network, ca):
        super().__init__(f"{secrets.randbelow(1_000_000):06}", endpoint.address, endpoint.port, network)
        self.endpoint, self.ca = endpoint, ca
        self.state = state
        self.device_path = state / "devices.json"
        self.devices = json.loads(self.device_path.read_text(encoding="utf-8")) if self.device_path.exists() else {}
        self.owner = {}
        self.invite = None
        self.pair_until = 0.0
        self.attempts = 0

    def begin_window(self):
        self.invite = secrets.token_urlsafe(16)
        self.pair_until = time.monotonic() + PAIR_SECONDS
        self.attempts = 0
        save(self.state / "invitation.txt", (invite_text(self.endpoint.id, self.ca, self.invite) + "\n").encode("ascii"))
        LOG.info("Appairage disponible pendant %s s. Invitation dans invitation.txt.", PAIR_SECONDS)

    def allocate(self, message, ip):
        token = message.get("device")
        if not isinstance(token, str) or len(token) != 43 or not token.isascii():
            return None, "device_rejected"
        key = sha256(token.encode("ascii")).hexdigest()
        if key not in self.devices:
            return None, "device_rejected"
        resume = message.get("resume")
        if resume:
            if not any(self.owner.get(s.number) == key and s.token == resume for s in self.seats):
                return None, "reprise_expirée"
            return super().allocate({"resume": resume}, ip)
        for seat in self.seats:
            if self.owner.get(seat.number) == key and seat.ws:
                return None, "device_already_playing"
            if self.owner.get(seat.number) == key and seat.token and time.monotonic() < seat.reserve_until:
                # The durable credential also proves ownership when the prior
                # join response was lost before the resume token arrived.
                return super().allocate({"resume": seat.token}, ip)
        seat, error = super().allocate({"code": self.code, "seat": 0}, ip)
        if seat:
            self.owner[seat.number] = key
        return seat, error

    def secure_app(self):
        app = web.Application(middlewares=[self.guard], client_max_size=16_384)
        app.router.add_get("/connect", self.connect)
        app.router.add_post("/pair/claim", self.claim)
        app.cleanup_ctx.append(self.lifecycle)
        app.on_shutdown.append(self.close_connections)
        return app

    @web.middleware
    async def pair_guard(self, request, handler):
        try:
            local = IPv4Address(request.remote) in self.network
        except (ValueError, TypeError):
            local = False
        if not local or request.host != f"{self.endpoint.address}:{self.endpoint.pair_port}":
            raise web.HTTPForbidden()
        if "Origin" in request.headers:
            raise web.HTTPForbidden()
        return await handler(request)

    def pair_app(self):
        app = web.Application(middlewares=[self.pair_guard], client_max_size=1024)
        app.router.add_get("/identity", self.public_identity)
        return app

    async def public_identity(self, _request):
        return web.Response(text=self.ca, content_type="application/x-pem-file",
                            headers={"Cache-Control": "no-store"})

    async def claim(self, request):
        if request.content_type != "application/json" or "Origin" in request.headers or not request.secure:
            raise web.HTTPForbidden()
        if not self.invite or time.monotonic() >= self.pair_until or self.attempts >= MAX_ATTEMPTS:
            raise web.HTTPTooManyRequests(text="pairing_closed")
        self.attempts += 1
        try:
            data = await request.json()
            token, label = data["invitation"], data["device"]
            if (not self.invite or time.monotonic() >= self.pair_until or not isinstance(token, str)
                    or not token.isascii() or not secrets.compare_digest(token, self.invite)):
                raise ValueError("wrong invitation")
            if not isinstance(label, str) or not 1 <= len(label) <= 64 or not label.isprintable():
                raise ValueError("bad device")
        except (ValueError, KeyError, TypeError) as error:
            raise web.HTTPForbidden(text="pairing_refused") from error
        if len(self.devices) >= 16:
            raise web.HTTPServiceUnavailable(text="device_limit")
        credential = secrets.token_urlsafe(32)
        new_devices = {**self.devices, sha256(credential.encode("ascii")).hexdigest(): label}
        save(self.device_path, json.dumps(new_devices, ensure_ascii=True).encode("ascii"))
        self.devices = new_devices
        self.pair_until = 0
        self.invite = None
        LOG.info("Un client a été appairé. Appairage refermé.")
        return web.json_response({"host": self.endpoint.id, "device": credential},
                                 headers={"Cache-Control": "no-store"})


async def run(args):
    addr, prefix = (args.bind, args.prefix) if args.bind else auto_bind()
    if not private(addr):
        raise ValueError("Écoute LAN native limitée à l'IPv4 privée.")
    network = IPv4Network((addr, prefix), strict=False)
    setup_ice(addr)
    host_id, ca, cert, key = issue(args.state)
    endpoint = Endpoint(host_id, args.label, addr, args.port, args.pair_port)
    host = NativeHost(args.state, endpoint, network, ca)
    if not args.no_game:
        host.game_video = SecondViewEncoder(args.video_size, args.bitrate * 1_000_000)
        host.game_video.start()
        host.remote_pad = RemotePad()
        host.remote_hud = RemoteHud()
        host.game_audio = GameAudio()
        host.game_audio.start()
    secure = web.AppRunner(host.secure_app(), access_log=None, shutdown_timeout=3)  # TwinPort kills it at 4 s
    pair = web.AppRunner(host.pair_app(), access_log=None)
    await secure.setup()
    await pair.setup()
    zc = None
    service = None
    try:
        await web.TCPSite(secure, addr, endpoint.port, ssl_context=server_tls(cert, key)).start()
        await web.TCPSite(pair, addr, endpoint.pair_port).start()
        zc = Zeroconf(interfaces=[addr], ip_version=IPVersion.V4Only)
        service = advertisement(endpoint)
        await asyncio.to_thread(zc.register_service, service)
        stop = args.state / "stop-host"
        reopen = args.state / "open-pairing"
        stop.unlink(missing_ok=True)
        reopen.unlink(missing_ok=True)
        host.begin_window()
        LOG.info("TwinPort Host découvert sur %s, HTTPS %s, appairage %s.", network, endpoint.port, endpoint.pair_port)
        previous = None
        while not stop.exists():
            seats = [{"seat": s.number, "status": "connecté" if s.ws else "réservé" if s.token else "libre",
                      "device": host.devices.get(host.owner.get(s.number)) if s.ws or s.token else None}
                     for s in host.seats]
            if seats != previous:
                save(args.state / "seats.json", json.dumps(seats, ensure_ascii=False).encode("utf-8"))
                previous = seats
            await asyncio.sleep(.5)
            if reopen.exists():
                reopen.unlink(missing_ok=True)
                host.begin_window()
        stop.unlink(missing_ok=True)
    finally:
        # Most needed first: TwinPort ends the host 4 s after asking. A failing step (network gone, mDNS stuck)
        # never leaves P2's pad held or the ports taken.
        if host.remote_pad:
            host.remote_pad.write(ZERO, 60)  # at rest and already too old: the plugin gives the slot back at once
        await secure.cleanup()  # closes the clients' connections and their video
        await pair.cleanup()
        if host.remote_pad:
            host.remote_pad.write(ZERO, 60)  # again: the seats' watchdog may have written until cleanup stopped it
            host.remote_pad.close()
        (args.state / "seats.json").unlink(missing_ok=True)
        if host.game_audio:
            host.game_audio.stop()
        if host.game_video:
            host.game_video.stop()
        if zc:
            try:
                if service:
                    await asyncio.wait_for(asyncio.to_thread(zc.unregister_service, service), 2)
                zc.close()
            except Exception as error:
                LOG.warning("mDNS non retiré proprement : %s", error)
        if host.game_video:
            await asyncio.to_thread(host.game_video.join, 1)
        LOG.info("TwinPort Host arrêté.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind")
    parser.add_argument("--prefix", type=int, default=24)
    parser.add_argument("--port", type=int, default=8776)
    parser.add_argument("--pair-port", type=int, default=8777)
    parser.add_argument("--label", default=socket.gethostname()[:50])
    parser.add_argument("--state", type=Path, default=ROOT / ".local/host")
    parser.add_argument("--video-size", type=lambda v: tuple(map(int, v.split("x"))), default=(1280, 720),
                        help="taille envoyée au client (celle du runner, 1280x720)")
    parser.add_argument("--bitrate", type=int, default=12, help="Mbit/s")
    parser.add_argument("--no-game", action="store_true", help="sans jeu : mire synthétique, pas de manette")
    args = parser.parse_args()
    if (args.port == args.pair_port or not all(1024 <= p <= 65535 for p in (args.port, args.pair_port))
            or not 8 <= args.prefix <= 32 or not 1 <= len(args.label.encode("utf-8")) <= 63
            or not args.label.isprintable()):
        parser.error("Ports distincts, préfixe privé /16 à /32 et nom du serveur requis.")
    args.state.mkdir(parents=True, exist_ok=True)
    # Started hidden by TwinPort.exe (no console): the log goes next to the host's state.
    to_file = {"filename": args.state / "host.log", "encoding": "utf-8", "filemode": "w"} if getattr(sys, "frozen", False) else {}
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s %(message)s", **to_file)
    logging.getLogger("aioice").setLevel(logging.WARNING)
    try:
        asyncio.run(run(args))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
