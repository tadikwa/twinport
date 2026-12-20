"""Shared native protocol reference, independent of Tk and gamepad drivers."""
import asyncio
import time
from dataclasses import dataclass
import ipaddress
import hmac
import socket
import ssl

from aiohttp import ClientSession, ClientTimeout, WSMsgType
from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription
import aioice.ice

from lan import ca_pin, split_invite, tls_name, unb64
from texts import T


@dataclass(frozen=True)
class Trust:
    ca: str
    device: str


class PairError(Exception):
    pass


class SeatError(Exception):
    pass


async def pair(endpoint, invitation, device_name="TwinPort Client"):
    try:
        identity, pin, token = split_invite(invitation)
    except ValueError as error:
        raise PairError(T("Collez l’invitation TwinPort copiée sur l’hôte.")) from error
    if identity != endpoint.id:
        raise PairError(T("Cette invitation identifie un autre hôte."))
    async with ClientSession(timeout=ClientTimeout(total=5), trust_env=False) as client:
        async with client.get(f"http://{endpoint.address}:{endpoint.pair_port}/identity",
                              allow_redirects=False) as response:
            if response.status != 200:
                raise PairError(T("L’identité publique de cet hôte est indisponible."))
            raw = bytearray()
            async for chunk in response.content.iter_chunked(1024):
                raw.extend(chunk)
                if len(raw) > 4096:
                    break
            if len(raw) > 4096 or not response.content.at_eof():
                raise PairError(T("Réponse d’identité trop volumineuse."))
        try:
            ca = raw.decode("ascii")
            if not hmac.compare_digest(ca_pin(ca), pin):
                raise ValueError("root mismatch")
            context = tls_context(Trust(ca, ""))
        except (ValueError, ssl.SSLError) as error:
            raise PairError(T("L’empreinte de l’hôte ne correspond pas à l’invitation.")) from error
        async with client.post(endpoint.origin + "/pair/claim",
                               json={"invitation": token, "device": device_name}, allow_redirects=False,
                               ssl=context, server_hostname=tls_name(endpoint.id)) as response:
            if response.status != 200:
                raise PairError(T("Invitation utilisée, expirée ou refusée. Copiez une invitation récente."))
            verified = await response.json()
        try:
            if verified["host"] != endpoint.id or len(unb64(verified["device"], 60)) != 32:
                raise ValueError("wrong identity")
            return Trust(ca, verified["device"])
        except (ValueError, KeyError, TypeError) as error:
            raise PairError(T("Impossible de confirmer l’inscription de ce client.")) from error


def tls_context(trust):
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    # Deliberately only the host CA authenticated by the pairing proof.
    # PROTOCOL_TLS_CLIENT enables both CERT_REQUIRED and hostname verification.
    context.load_verify_locations(cadata=trust.ca)
    return context


def connection(client, endpoint, trust):
    return client.ws_connect(
        endpoint.origin + "/connect", origin=endpoint.origin, heartbeat=2,
        ssl=tls_context(trust), server_hostname=tls_name(endpoint.id), max_msg_size=131_072,  # P2's HUD lines
    )


async def acquire(ws, trust, resume=None):
    await ws.send_json({"type": "join", "device": trust.device, "resume": resume})
    response = await asyncio.wait_for(ws.receive_json(), 4)  # receive(timeout=) is restarted by each pong
    if response["type"] != "joined":
        raise SeatError(response.get("reason", "join_failed"))
    return response


def restrict_ice(address):
    # The route lookup does not send anything. It confines ICE host binding
    # to the IPv4 from which this client actually reaches the selected host.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.connect((str(ipaddress.IPv4Address(address)), 9))
        source = probe.getsockname()[0]
    aioice.ice.get_host_addresses = lambda use_ipv4, use_ipv6: [source] if use_ipv4 else []


VIDEO_DEAD = 5.0  # seconds


async def play_session(ws, joined, read_pad, on_state, on_track, active, on_hud=None, video_age=lambda: None):
    """video_age(): seconds since the last picture shown, None before the first. Without a fresh picture the
    host keeps only START and BACK (P2 has no view before joining). The session ends for a new connection
    and a new stream when the host says it sends pictures that do not arrive (VIDEO_DEAD)."""
    generation = joined["generation"]
    lease = joined["lease"]
    seq = 0
    sent, rtts = {}, []  # input seq -> send time; host echo round trips in ms, logged every 150

    async def push_input():
        nonlocal seq
        previous = False
        cycle = 0
        while active():
            state = read_pad()
            age = video_age()
            if state is not None or previous:
                seq += 1
                msg = {"generation": generation, "lease": lease, "seq": seq}
                if state is None:
                    msg["type"] = "neutral"
                else:
                    msg.update(type="input", video=60_000 if age is None else round(min(age, 60) * 1000), **state)
                sent[seq] = time.perf_counter()
                await ws.send_json(msg)
            previous = state is not None
            if cycle % 10 == 0:
                await ws.send_json({"type": "status", "generation": generation})
            cycle += 1
            await asyncio.sleep(.033)

    inputs = asyncio.create_task(push_input())
    reading = None
    peer = RTCPeerConnection(RTCConfiguration(iceServers=[]))
    peer.on("track", on_track)
    try:
        peer.addTransceiver("video", direction="recvonly")
        if joined.get("audio"):  # a host before 0.9.0 refuses any section but the video
            peer.addTransceiver("audio", direction="recvonly")
        await peer.setLocalDescription(await peer.createOffer())
        await ws.send_json({"type": "offer", "generation": generation, "sdp": peer.localDescription.sdp})
        heard = time.monotonic()
        sending = None  # since when the host says P2's pictures leave it (None: no pictures there either)
        while active():
            age = video_age()
            if sending and time.monotonic() - sending > VIDEO_DEAD and (age is None or age > VIDEO_DEAD):
                raise ConnectionError("vidéo interrompue")
            # Not receive(timeout=…): each heartbeat pong restarts it, so a silent host would hold this loop
            # forever (no leave on Quit, no dead-video check). The same read is awaited again until it ends.
            if reading is None:
                reading = asyncio.ensure_future(ws.receive())
            done, _ = await asyncio.wait({reading}, timeout=.5)
            if not done:
                if time.monotonic() - heard > 3:
                    raise ConnectionError("hôte silencieux")
                continue
            frame, reading = reading.result(), None
            if frame.type != WSMsgType.TEXT:
                raise ConnectionError("connexion fermée")
            heard = time.monotonic()
            message = frame.json()
            if not isinstance(message, dict):
                continue
            if message.get("type") == "answer":
                await peer.setRemoteDescription(RTCSessionDescription(type="answer", sdp=message["sdp"]))
            elif message.get("type") == "echo":
                lease = message["lease"]
                sending = (sending or time.monotonic()) if message.get("video") else None
                if (start := sent.pop(message.get("seq"), None)) is not None:
                    rtts.append((time.perf_counter() - start) * 1000)
                    if len(rtts) == 150:
                        rtts.sort()
                        print(f"commandes: aller-retour hôte p50 {rtts[75]:.1f} ms, p95 {rtts[142]:.1f} ms, max {rtts[-1]:.1f} ms",
                              flush=True)
                        rtts.clear()
                    if len(sent) > 300:
                        sent.clear()
                on_state(message)
            elif message.get("type") == "video_error":
                on_state({"video_error": True})
                raise ConnectionError("flux refusé")
            elif message.get("type") == "hud" and on_hud:
                on_hud(str(message.get("text", "")))
    finally:
        for task in (inputs, reading):
            if task:
                task.cancel()
        await asyncio.gather(*(t for t in (inputs, reading) if t), return_exceptions=True)
        if not active() and not ws.closed:
            try:
                await ws.send_json({"type": "leave", "generation": generation})
            except ConnectionError:
                pass
        await peer.close()
