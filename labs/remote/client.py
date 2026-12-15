"""Portable Windows TwinPort Client, with a CPU-only proof mode."""
import argparse
import asyncio
import os
from pathlib import Path
import queue
import socket
import ssl
import threading
import time
import tkinter as tk
from tkinter import ttk

from aiohttp import ClientError, ClientSession, ClientTimeout
from aiortc.mediastreams import MediaStreamError

from client_core import PairError, SeatError, acquire, connection, pair, play_session, restrict_ice
from lan import Discovery
from windows_io import Credentials, XInput

APP = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "TwinPort Labs"


def render_ppm(frame):
    rgb = frame.reformat(format="rgb24")
    plane = rgb.planes[0]
    raw = bytes(plane)
    row = rgb.width * 3
    pixels = b"".join(raw[y:y + row] for y in range(0, rgb.height * plane.line_size, plane.line_size))
    return f"P6\n{rgb.width} {rgb.height}\n255\n".encode("ascii") + pixels


class Window:
    def __init__(self, root, profile):
        self.root, self.profile = root, profile
        self.discovery = None
        self.frames = queue.Queue(maxsize=1)
        self.events = queue.SimpleQueue()
        self.stopped = threading.Event()
        self.focused = threading.Event()
        self.focused.set()
        self.worker = None
        self.fullscreen = False
        self.hosts = ()
        root.title("TwinPort Client")
        root.geometry("860x580")
        root.minsize(580, 400)
        root.configure(bg="#101416")
        root.protocol("WM_DELETE_WINDOW", self.exit)
        root.bind("<Escape>", lambda _event: self.exit_fullscreen())
        root.bind("<F11>", lambda _event: self.toggle_fullscreen())
        root.bind("<FocusIn>", lambda _event: self.focused.set())
        root.bind("<FocusOut>", lambda _event: self.focused.clear())
        theme = ttk.Style(root)
        theme.theme_use("clam")
        theme.configure(".", background="#142022", foreground="#edf4f2", fieldbackground="#142022")
        theme.configure("TButton", padding=8)
        self.top = ttk.Frame(root, padding=16)
        self.top.pack(fill="x")
        ttk.Label(self.top, text="TwinPort", font=("Segoe UI", 26, "bold"), foreground="#7affc9").pack(anchor="w")
        self.pick = ttk.Combobox(self.top, state="readonly")
        self.pick.pack(fill="x", pady=(8, 8))
        self.pick.bind("<<ComboboxSelected>>", self.show_pair)
        self.actions = ttk.Frame(self.top)
        self.actions.pack(fill="x")
        self.code = ttk.Entry(self.actions, width=35, show="•")
        self.code.pack(side="left", padx=(0, 7))
        self.code.bind("<Return>", lambda _event: self.go())
        ttk.Label(self.actions, text="Invitation").pack(side="left", padx=(0, 7))
        self.join = ttk.Button(self.actions, text="Jouer", command=self.go, state="disabled")
        self.join.pack(side="left")
        self.disconnect = ttk.Button(self.actions, text="Quitter", command=self.stop, state="disabled")
        self.disconnect.pack(side="left", padx=8)
        ttk.Button(self.actions, text="Plein écran (F11)", command=self.toggle_fullscreen).pack(side="right")
        self.hint = ttk.Label(self.top, text="Recherche des hôtes TwinPort sur le LAN…")
        self.hint.pack(anchor="w", pady=(8, 0))
        self.picture = tk.Label(root, text="En attente du flux", bg="#080d0e", fg="#a7bdb7")
        self.picture.pack(expand=True, fill="both")
        self.status = tk.Label(root, bg="#142022", fg="#7affc9", padx=8, anchor="w", text="Manette XInput en attente")
        self.status.pack(fill="x")
        threading.Thread(target=self.discover, daemon=True).start()
        root.after(100, self.tick)

    def discover(self):
        try:
            self.discovery = Discovery()
        except OSError:
            self.events.put(("hint", "Aucun réseau IPv4 privé disponible."))

    def show_pair(self, _event=None):
        idx = self.pick.current()
        if idx < 0:
            return
        try:
            paired = Credentials(self.profile).get(self.hosts[idx].id) is not None
        except (ValueError, OSError):
            self.hint.configure(text="Stockage local illisible. Consultez le mode d’emploi pour réappairer.")
            self.join.configure(state="disabled")
            return
        self.code.configure(state="disabled" if paired else "normal")
        self.hint.configure(text="Hôte appairé. Cliquez sur Jouer." if paired else "Premier appairage · collez l’invitation copiée sur l’hôte.")
        self.join.configure(state="normal")

    def go(self):
        idx = self.pick.current()
        if idx < 0 or self.worker and self.worker.is_alive():
            return
        self.stopped.clear()
        endpoint = self.hosts[idx]
        self.pick.configure(state="disabled")
        self.join.configure(state="disabled")
        self.disconnect.configure(state="normal")
        self.worker = threading.Thread(target=self.run, args=(endpoint, self.code.get()), daemon=True)
        if str(self.code.cget("state")) != "disabled":
            self.code.delete(0, "end")
        self.worker.start()

    def run(self, endpoint, pin):
        try:
            asyncio.run(self.join_game(endpoint, pin))
        except (ClientError, OSError, PairError, SeatError, ValueError, TimeoutError) as error:
            self.events.put(("hint", str(error)))
        finally:
            self.events.put(("ready", ""))

    async def join_game(self, endpoint, pin):
        store = Credentials(self.profile)
        trust = store.get(endpoint.id)
        needs_save = trust is None
        if needs_save:
            self.events.put(("hint", "Appairage…"))
            trust = await pair(endpoint, pin.strip(), socket.gethostname()[:64] or "Windows")
        xinput = XInput()
        resume = None
        connected_once = False
        while not self.stopped.is_set():
            endpoint = next((e for e in self.discovery.snapshot() if e.id == endpoint.id), endpoint)
            restrict_ice(endpoint.address)
            try:
                async with ClientSession(timeout=ClientTimeout(total=10), trust_env=False) as client:
                    async with connection(client, endpoint, trust) as ws:
                        if needs_save:
                            store.put(endpoint.id, trust)
                            needs_save = False
                        joined = await acquire(ws, trust, resume)
                        resume = joined["resume"]
                        connected_once = True
                        self.events.put(("hint", f"P{joined['seat']} · connecté"))
                        consumer = None
                        got_video = False

                        async def frames(track):
                            nonlocal got_video
                            try:
                                while not self.stopped.is_set():
                                    frame = await track.recv()
                                    ppm = render_ppm(frame)
                                    if self.frames.full():
                                        try:
                                            self.frames.get_nowait()
                                        except queue.Empty:
                                            pass
                                    self.frames.put_nowait(ppm)
                                    if not got_video:
                                        got_video = True
                                        self.events.put(("video", ""))
                            except MediaStreamError:
                                pass

                        def track_started(track):
                            nonlocal consumer
                            consumer = asyncio.create_task(frames(track))

                        def echoed(message):
                            if message.get("video_error"):
                                self.events.put(("hint", "Impossible de négocier le flux. Vérifiez le réseau local."))
                            elif message.get("active"):
                                self.events.put(("status", f"P{joined['seat']} · manette reçue · {message['count']} états"))
                            else:
                                self.events.put(("status", "Commandes au repos · branchez une manette XInput"))

                        try:
                            await play_session(ws, joined, lambda: xinput.read() if self.focused.is_set() else None,
                                               echoed, track_started, lambda: not self.stopped.is_set())
                        finally:
                            if consumer:
                                consumer.cancel()
                                await asyncio.gather(consumer, return_exceptions=True)
            except SeatError as error:
                if str(error) == "reprise_expirée" and resume:
                    resume = None
                    continue
                names = {"device_rejected": "Cet appareil a été révoqué. Réappairez-le sur l’hôte.",
                         "device_already_playing": "Cet appareil est déjà connecté.",
                         "slot_indisponible": "Les trois places sont occupées."}
                raise SeatError(names.get(str(error), str(error))) from error
            except (ssl.SSLError,) as error:
                raise PairError("Identité TLS de l’hôte refusée.") from error
            except (ClientError, OSError, TimeoutError, TypeError):
                if not connected_once:
                    raise PairError("Hôte inaccessible ou identité TLS refusée.")
            if not self.stopped.is_set():
                self.events.put(("hint", "Reconnexion automatique…"))
                self.events.put(("status", "Commandes au repos"))
                await asyncio.sleep(.8)

    def tick(self):
        current = self.discovery.snapshot() if self.discovery else ()
        if not (self.worker and self.worker.is_alive()) and current != self.hosts:
            idx = self.pick.current()
            previous = self.hosts[idx].id if 0 <= idx < len(self.hosts) else None
            self.hosts = current
            self.pick["values"] = [f"{h.label} · {h.id[:6]}" for h in current]
            if current:
                self.pick.current(next((i for i, h in enumerate(current) if h.id == previous), 0))
                self.show_pair()
            else:
                self.pick.set("")
                self.join.configure(state="disabled")
                self.hint.configure(text="Recherche des hôtes TwinPort sur le LAN…")
        while not self.events.empty():
            kind, text = self.events.get()
            if kind == "hint":
                self.hint.configure(text=text)
            elif kind == "status":
                self.status.configure(text=text)
            elif kind == "ready":
                self.disconnect.configure(state="disabled")
                self.pick.configure(state="readonly")
                if self.pick.current() >= 0:
                    self.join.configure(state="normal")
                self.exit_fullscreen()
            elif kind == "video":
                self.enter_fullscreen()
        if not self.frames.empty():
            ppm = self.frames.get_nowait()
            image = tk.PhotoImage(data=ppm, format="PPM")
            factor = min(self.picture.winfo_width() // image.width(), self.picture.winfo_height() // image.height())
            if factor > 1:
                image = image.zoom(factor)
            self.picture.configure(image=image, text="")
            self.picture.image = image
        self.root.after(70, self.tick)

    def enter_fullscreen(self):
        if not self.fullscreen:
            self.fullscreen = True
            self.top.pack_forget()
            self.root.attributes("-fullscreen", True)

    def exit_fullscreen(self):
        if self.fullscreen:
            self.fullscreen = False
            self.root.attributes("-fullscreen", False)
            self.top.pack(fill="x", before=self.picture)

    def toggle_fullscreen(self):
        self.exit_fullscreen() if self.fullscreen else self.enter_fullscreen()

    def stop(self):
        self.stopped.set()
        self.exit_fullscreen()

    def exit(self):
        self.stop()
        if self.worker and self.worker.is_alive():
            self.root.after(150, self.exit)
            return
        if self.discovery:
            self.discovery.close()
        self.root.destroy()


async def probe(code_path, result_path):
    """Real discovery, invitation, TLS, controls and decoder without opening Tk."""
    discovery = await asyncio.to_thread(Discovery)
    try:
        until = time.monotonic() + 8
        endpoints = ()
        while time.monotonic() < until:
            endpoints = discovery.snapshot()
            if endpoints:
                break
            await asyncio.sleep(.1)
        if len(endpoints) != 1:
            raise OSError("Un seul hôte TwinPort doit être visible pour la preuve.")
        endpoint = endpoints[0]
        trust = await pair(endpoint, code_path.read_text(encoding="ascii").strip(), "Banc portable")
        restrict_ice(endpoint.address)
        tracked = asyncio.get_running_loop().create_future()
        echoed = asyncio.Event()
        async with ClientSession(timeout=ClientTimeout(total=10), trust_env=False) as client:
            async with connection(client, endpoint, trust) as ws:
                joined = await acquire(ws, trust)
                def receive_echo(message):
                    if message.get("axes", [0])[0] == .5 and message.get("active"):
                        echoed.set()
                async def collect(track):
                    frame = await track.recv()
                    y = frame.planes[0]
                    pixel = bytes(y)[12 * y.line_size + 12]
                    tracked.set_result((frame.width, frame.height, pixel))
                task = None
                def use_track(track):
                    nonlocal task
                    task = asyncio.create_task(collect(track))
                finished = asyncio.Event()
                src = lambda: {"axes": [.5, 0, 0, 0], "buttons": [0] * 17}
                stream = asyncio.create_task(play_session(ws, joined, src, receive_echo, use_track,
                                                          lambda: not finished.is_set()))
                try:
                    async with asyncio.timeout(12):
                        await echoed.wait()
                        width, height, pixel = await tracked
                        assert (width, height) == (160, 90)
                        assert abs(pixel - {2: 78, 3: 133, 4: 196}[joined["seat"]]) <= 4
                finally:
                    finished.set()
                    stream.cancel()
                    await asyncio.gather(stream, return_exceptions=True)
                    if task:
                        task.cancel()
                        await asyncio.gather(task, return_exceptions=True)
        result_path.write_text(f"mDNS, invitation, TLS, WSS, echo, VP8: P{joined['seat']}, {width}x{height}, Y={pixel}\n",
                               encoding="ascii")
    finally:
        discovery.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", nargs=2, type=Path, metavar=("INVITATION_FILE", "RESULT_FILE"))
    parser.add_argument("--profile", type=Path, default=APP / "hosts.json")
    args = parser.parse_args()
    if args.probe:
        try:
            asyncio.run(probe(*args.probe))
        except Exception as error:
            args.probe[1].write_text(f"Échec du banc: {type(error).__name__}: {error}\n", encoding="utf-8")
            raise SystemExit(1) from error
        return
    root = tk.Tk()
    Window(root, args.profile)
    root.mainloop()


if __name__ == "__main__":
    main()
