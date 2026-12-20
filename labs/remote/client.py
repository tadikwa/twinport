"""Portable Windows TwinPort Client, with a CPU-only proof mode."""
import argparse
import asyncio
import ctypes
from ctypes import wintypes
from ipaddress import IPv4Address
import json
import os
from pathlib import Path
import queue
import socket
import ssl
import sys
import threading
import traceback
import time
import tkinter as tk
from tkinter import font as tkfont, ttk

from aiohttp import ClientError, ClientSession, ClientTimeout
from aiortc.mediastreams import MediaStreamError

from hud_draw import Painter, parse as parse_hud
from client_core import PairError, SeatError, acquire, connection, pair, play_session, restrict_ice
from game_audio import Speaker, play_track
from lan import Discovery, Endpoint, split_invite
from texts import T
from windows_io import Credentials, XInput

APP = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "TwinPort Labs"
RETRY_SECONDS = 120  # without the game for that long, the client stops retrying and says so


class BitmapHeader(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("width", wintypes.LONG), ("height", wintypes.LONG),
                ("planes", wintypes.WORD), ("bits", wintypes.WORD), ("compression", wintypes.DWORD),
                ("image_size", wintypes.DWORD), ("xppm", wintypes.LONG), ("yppm", wintypes.LONG),
                ("used", wintypes.DWORD), ("important", wintypes.DWORD)]


user32, gdi32 = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")
user32.GetDC.argtypes, user32.GetDC.restype = (wintypes.HWND,), wintypes.HDC
user32.ReleaseDC.argtypes = (wintypes.HWND, wintypes.HDC)
user32.GetClientRect.argtypes = (wintypes.HWND, ctypes.POINTER(wintypes.RECT))
gdi32.SetStretchBltMode.argtypes = (wintypes.HDC, ctypes.c_int)
gdi32.StretchDIBits.argtypes = (wintypes.HDC,) + (ctypes.c_int,) * 8 + (
    ctypes.c_char_p, ctypes.POINTER(BitmapHeader), wintypes.UINT, wintypes.DWORD)


def draw(hwnd, frame, hud=None, painter=None):
    """Decoded frame into the window with GDI, letterboxed, with P2's HUD items on top when given."""
    bgra = frame.reformat(format="bgra")
    plane = bgra.planes[0]
    header = BitmapHeader(ctypes.sizeof(BitmapHeader), plane.line_size // 4, -bgra.height, 1, 32)
    rect = wintypes.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(rect))
    scale = min(rect.right / bgra.width, rect.bottom / bgra.height)
    w, h = int(bgra.width * scale), int(bgra.height * scale)
    dc = user32.GetDC(hwnd)
    try:
        pixels = bytes(plane)

        def stretch(target, x, y):
            gdi32.SetStretchBltMode(target, 3)  # COLORONCOLOR: fast, enough for a prototype
            gdi32.StretchDIBits(target, x, y, w, h, 0, 0, bgra.width, bgra.height,
                                pixels, ctypes.byref(header), 0, 0x00CC0020)

        if hud and painter:
            painter.present(dc, (rect.right - w) // 2, (rect.bottom - h) // 2, w, h, stretch, hud)
        else:
            stretch(dc, (rect.right - w) // 2, (rect.bottom - h) // 2)
    finally:
        user32.ReleaseDC(hwnd, dc)


# TwinPort look: black, Matrix green, one monospace face for the brand and Segoe icons for the buttons.
BG, PANEL, LINE, GREEN, DIM, TEXT, MUTED = "#030604", "#08110c", "#123a22", "#00ff6a", "#0f7a3d", "#d8ffe7", "#6d927c"
ICONS = "Segoe MDL2 Assets"
BRAND = ("Cascadia Mono", "Consolas")


class Button(tk.Label):
    """Flat icon button of the top bar and the pages; the window's focus ring (pad, arrows) highlights it."""

    def __init__(self, parent, icon, text, command, big=False):
        self.base = PANEL if big else BG
        super().__init__(parent, text=f"{icon}  {text}" if text else icon, cursor="hand2", bg=self.base, fg=GREEN,
                         padx=26 if big else 12, pady=12 if big else 6, bd=0, highlightthickness=1,
                         highlightbackground=LINE if big else BG,
                         font=("Segoe UI Semibold", 18 if big else 11) if text else (ICONS, 15))
        self.command, self.enabled, self.focused, self.hover = command, True, False, False
        self.bind("<Button-1>", lambda _e: self.enabled and self.command())
        self.bind("<Enter>", lambda _e: self.paint(True))
        self.bind("<Leave>", lambda _e: self.paint(False))

    def set(self, enabled):
        self.enabled = enabled
        self.paint()

    def paint(self, hover=None):
        if hover is not None:
            self.hover = hover
        lit = self.enabled and (self.hover or self.focused)
        self.configure(fg=BG if lit else GREEN if self.enabled else DIM, bg=GREEN if lit else self.base,
                       cursor="hand2" if self.enabled else "arrow")


class Window:
    def __init__(self, root, profile, options):
        self.root, self.profile, self.options = root, profile, options
        self.remembered_path = profile.with_name("hosts-remembered.json")
        self.remembered = self.load_remembered()
        self.discovery = None
        self.events = queue.SimpleQueue()
        self.stopped = threading.Event()
        self.focused = threading.Event()
        self.focused.set()
        self.worker = None
        self.fullscreen = False
        self.playing = False
        self.hosts = ()
        self.page = None
        self.ring, self.ring_at = [], 0
        self.pad, self.pad_prev, self.pad_seen = XInput(options.pad), {}, None
        self.idle_at = time.monotonic()
        self.speaker = Speaker()
        self.stats = {"vidéo": "—", "état": "—"}
        root.title("TwinPort Client")
        root.geometry(options.geometry or "1100x660")
        if options.topmost:
            root.attributes("-topmost", True)
        root.minsize(720, 440)
        root.configure(bg=BG)
        root.protocol("WM_DELETE_WINDOW", self.exit)
        root.bind("<Escape>", lambda _e: self.back())
        root.bind("<F11>", lambda _e: self.toggle_fullscreen())
        for key in ("m", "M"):
            root.bind(key, lambda e: None if isinstance(e.widget, tk.Entry) else self.toggle_sound())
        root.bind("<FocusIn>", lambda _e: self.focused.set())
        root.bind("<FocusOut>", lambda _e: self.focused.clear())
        root.bind("<Motion>", lambda _e: self.wake())
        for key, step in (("<Left>", -1), ("<Up>", -1), ("<Right>", 1), ("<Down>", 1)):
            root.bind(key, lambda e, s=step: None if isinstance(e.widget, tk.Entry) else self.move(s))
        root.bind("<Return>", lambda e: self.go() if isinstance(e.widget, tk.Entry) else self.press())
        family = next((f for f in BRAND if f in tkfont.families(root)), "Consolas")

        # top bar: brand, then the actions; hidden while playing until the mouse moves
        self.bar = tk.Frame(root, bg=BG, highlightthickness=1, highlightbackground=LINE)
        self.bar.pack(fill="x")
        logo = tk.Canvas(self.bar, width=30, height=22, bg=BG, highlightthickness=0)
        logo.create_rectangle(2, 4, 14, 18, outline=GREEN, width=2)
        logo.create_rectangle(16, 4, 28, 18, outline=GREEN, width=2, fill=DIM)
        logo.pack(side="left", padx=(14, 6), pady=8)
        tk.Label(self.bar, text="TWINPORT", bg=BG, fg=GREEN, font=(family, 14, "bold")).pack(side="left")
        self.b_full = Button(self.bar, "", "", self.toggle_fullscreen)
        self.b_settings = Button(self.bar, "", "", lambda: self.show("settings"))
        self.b_leave = Button(self.bar, "", T("Déconnexion"), self.stop)
        self.b_join = Button(self.bar, "", T("Rejoindre"), lambda: self.show("join"))
        self.b_play = Button(self.bar, "", T("Jouer"), self.go)
        self.b_sound = Button(self.bar, "\uE767", "", self.toggle_sound)
        for b in (self.b_full, self.b_sound, self.b_settings, self.b_leave, self.b_join, self.b_play):
            b.pack(side="right", padx=3, pady=6)

        # the stream fills the window; the pages sit on top of it until the video starts
        self.picture = tk.Label(root, bg="#000000")
        self.picture.pack(expand=True, fill="both")
        self.hwnd = self.picture.winfo_id()
        self.shown, self.shown_at = 0, time.monotonic()
        self.pages = {}

        home = self.pages["home"] = tk.Frame(root, bg=BG)
        tk.Label(home, text="TWINPORT", bg=BG, fg=GREEN, font=(family, 46, "bold")).pack(pady=(0, 2))
        tk.Label(home, text=T("Ton ami lance la partie. Tu la rejoins, manette en main."), bg=BG, fg=MUTED,
                 font=("Segoe UI", 12)).pack()
        self.host_line = tk.Label(home, text="", bg=BG, fg=TEXT, font=("Segoe UI Semibold", 13))
        self.host_line.pack(pady=(26, 10))
        self.big_play = Button(home, "", T("JOUER"), self.go, big=True)
        self.big_play.pack()
        self.hint = tk.Label(home, text="", bg=BG, fg=MUTED, font=("Segoe UI", 11), wraplength=560)
        self.hint.pack(pady=(14, 0))
        self.pad_line = tk.Label(home, text="", bg=BG, fg=MUTED, font=("Segoe UI", 11))
        self.pad_line.pack(pady=(22, 0))

        join = self.pages["join"] = tk.Frame(root, bg=BG)
        tk.Label(join, text=T("Rejoindre une partie"), bg=BG, fg=GREEN, font=(family, 22, "bold")).pack(pady=(0, 14))
        tk.Label(join, text=T("Invitation reçue de l’hôte (une seule fois par PC)"), bg=BG, fg=MUTED,
                 font=("Segoe UI", 11)).pack(anchor="w")
        entry = dict(bg=PANEL, fg=TEXT, insertbackground=GREEN, relief="flat", font=("Segoe UI", 14), width=34,
                     highlightthickness=1, highlightbackground=LINE, highlightcolor=GREEN)
        self.code = tk.Entry(join, show="•", **entry)
        self.code.pack(ipady=7, pady=(4, 12))
        if options.invitation:
            self.code.insert(0, options.invitation.read_text(encoding="ascii").strip())
        # VPN (Tailscale, Hamachi, WireGuard): no LAN discovery there, so the host's address and an invitation.
        tk.Label(join, text=T("Adresse de l’hôte · seulement à travers un VPN"), bg=BG, fg=MUTED,
                 font=("Segoe UI", 11)).pack(anchor="w")
        self.address = tk.Entry(join, **entry)
        self.address.pack(ipady=7, pady=(4, 18))
        self.address.insert(0, options.address or "")
        self.join_go = Button(join, "", T("Rejoindre"), self.go, big=True)
        self.join_go.pack()

        settings = self.pages["settings"] = tk.Frame(root, bg=BG)
        tk.Label(settings, text=T("Paramètres avancés"), bg=BG, fg=GREEN, font=(family, 22, "bold")).pack(pady=(0, 14))
        tk.Label(settings, text=T("Hôte"), bg=BG, fg=MUTED, font=("Segoe UI", 11)).pack(anchor="w")
        theme = ttk.Style(root)
        theme.theme_use("clam")
        theme.configure("TCombobox", fieldbackground=PANEL, background=PANEL, foreground=TEXT, arrowcolor=GREEN,
                        bordercolor=LINE, lightcolor=PANEL, darkcolor=PANEL)
        theme.map("TCombobox", fieldbackground=[("readonly", PANEL)], foreground=[("readonly", TEXT)])
        self.pick = ttk.Combobox(settings, state="readonly", width=46)
        self.pick.pack(pady=(4, 14))
        self.pick.bind("<<ComboboxSelected>>", self.show_pair)
        self.tech = tk.Label(settings, text="", bg=PANEL, fg=TEXT, justify="left", anchor="w", font=(family, 10),
                             padx=14, pady=10, width=56)
        self.tech.pack(fill="x")
        tk.Label(settings, text=T("Échap : retour · F11 : plein écran · M : son · la barre se cache pendant le jeu"),
                 bg=BG, fg=MUTED, font=("Segoe UI", 10)).pack(pady=(14, 0))

        self.status = tk.Label(root, bg=BG, fg=DIM, padx=10, anchor="w", font=("Segoe UI", 9), text="")
        self.status.pack(fill="x", side="bottom", before=self.picture)
        self.show("home")
        threading.Thread(target=self.discover, daemon=True).start()
        root.after(100, self.tick)

    # ---- pages, focus ring (arrows, pad) and the bar that hides while playing

    def show(self, name):
        if self.page:
            self.pages[self.page].place_forget()
        self.page = name
        if name:
            self.pages[name].place(in_=self.picture, relx=.5, rely=.46, anchor="center")
            self.pages[name].lift()
        self.ring = {"home": [self.big_play], "join": [self.join_go], "settings": []}.get(name, []) + [
            self.b_play, self.b_join, self.b_leave, self.b_settings, self.b_sound, self.b_full]
        self.ring_at = 0
        self.move(0)
        if name == "join":
            self.code.focus_set()

    def back(self):
        if self.fullscreen:
            self.exit_fullscreen()
        elif self.page in ("join", "settings"):
            self.show("home")

    def move(self, step):
        live = [b for b in self.ring if b.enabled and b.winfo_ismapped()] or self.ring
        if not live:
            return
        current = next((i for i, b in enumerate(live) if b.focused), 0)
        for b in self.ring:
            b.focused = False
            b.paint()
        live[(current + step) % len(live)].focused = True
        live[(current + step) % len(live)].paint()

    def press(self):
        b = next((b for b in self.ring if b.focused and b.enabled), None)
        if b:
            b.command()

    def wake(self):
        self.idle_at = time.monotonic()
        if self.playing and not self.bar.winfo_ismapped():
            self.bar.pack(fill="x", before=self.picture)
            self.status.pack(fill="x", side="bottom", before=self.picture)

    def poll_pad(self):
        """Pad state for the home line, and menu navigation with the pad while no video plays."""
        state = self.pad.read()
        seen = state is not None
        if seen != self.pad_seen:
            self.pad_seen = seen
            self.pad_line.configure(text=T("Manette prête · A pour jouer") if seen else T("Branchez une manette Xbox (XInput)"),
                                    fg=GREEN if seen else MUTED)
        if not seen or self.playing:
            self.pad_prev = {}
            return
        b = state["buttons"]
        now = {"a": b[0], "b": b[1], "start": b[9], "prev": b[14] or b[12] or state["axes"][0] < -.6 or state["axes"][1] > .6,
               "next": b[15] or b[13] or state["axes"][0] > .6 or state["axes"][1] < -.6}
        fresh = {k for k, v in now.items() if v and not self.pad_prev.get(k)}
        self.pad_prev = now
        if "prev" in fresh:
            self.move(-1)
        if "next" in fresh:
            self.move(1)
        if "a" in fresh or "start" in fresh:
            self.press()
        if "b" in fresh:
            self.back()

    def discover(self):
        try:
            self.discovery = Discovery()
        except OSError:
            self.events.put(("hint", T("Aucun réseau IPv4 privé disponible.")))

    def show_pair(self, _event=None):
        idx = self.pick.current()
        if idx < 0:
            return
        try:
            paired = Credentials(self.profile).get(self.hosts[idx].id) is not None
        except (ValueError, OSError):
            self.hint.configure(text=T("Stockage local illisible. Consultez le mode d’emploi pour réappairer."))
            self.set_play(False)
            return
        self.paired = paired
        self.code.configure(state="disabled" if paired else "normal")
        self.hint.configure(text=T("Prêt. Appuyez sur Jouer ou sur A.") if paired else
                            T("Premier essai avec cet hôte : Rejoindre, puis collez l’invitation."))
        self.set_play(True)

    def set_play(self, enabled):
        for b in (self.b_play, self.big_play):
            b.set(enabled)

    def load_remembered(self):
        try:
            return tuple(Endpoint(**e) for e in json.loads(self.remembered_path.read_text(encoding="utf-8")))
        except (OSError, ValueError, TypeError):
            return ()

    def remember(self, endpoint):
        self.remembered = (endpoint,) + tuple(e for e in self.remembered if e.id != endpoint.id)
        self.remembered_path.parent.mkdir(parents=True, exist_ok=True)
        self.remembered_path.write_text(json.dumps([e.__dict__ for e in self.remembered[:8]]), encoding="utf-8")

    def go(self):
        if self.worker and self.worker.is_alive():
            return
        typed = self.address.get().strip()
        if typed:
            ip, _, port = typed.partition(":")  # "100.101.102.103" or "…:8786" when the host moved its ports
            try:
                port = int(port or 8776)
                endpoint = Endpoint(split_invite(self.code.get())[0], typed, str(IPv4Address(ip)), port, port + 1)
            except ValueError:
                known = next((e for e in self.remembered if e.address == ip), None)
                if not known:
                    self.show("join")
                    self.hint.configure(text=T("Adresse : collez aussi l’invitation copiée sur l’hôte."))
                    return
                endpoint = known
        else:
            idx = self.pick.current()
            if idx < 0:
                return
            endpoint = self.hosts[idx]
            if not getattr(self, "paired", True) and not self.code.get().strip():
                self.show("join")
                return
        self.stopped.clear()
        self.pick.configure(state="disabled")
        self.set_play(False)
        self.join_go.set(False)
        self.b_leave.set(True)
        self.show("home")
        self.hint.configure(text=T("Connexion…"))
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
            self.events.put(("hint", T("Appairage…")))
            trust = await pair(endpoint, pin.strip(), socket.gethostname()[:64] or "Windows")
        xinput = XInput(self.options.pad)
        resume = None
        connected_once = False
        delay, lost_at = .8, None  # retry pace, and when the game was lost (None while connected)
        while not self.stopped.is_set():
            seen = self.discovery.snapshot() if self.discovery else ()
            endpoint = next((e for e in seen if e.id == endpoint.id), endpoint)
            restrict_ice(endpoint.address)
            try:
                async with ClientSession(timeout=ClientTimeout(total=10), trust_env=False) as client:
                    async with connection(client, endpoint, trust) as ws:
                        if needs_save:
                            store.put(endpoint.id, trust)
                            needs_save = False
                        self.remember(endpoint)
                        joined = await acquire(ws, trust, resume)
                        resume = joined["resume"]
                        connected_once = True
                        delay, lost_at = .8, None
                        self.events.put(("hint", T("P{} · connecté", joined["seat"])))
                        consumer = sound = None
                        felt_at = 0.0  # when the host last spoke of the motors
                        got_video = False
                        last_picture = None
                        hud, painter = [], Painter()

                        def hud_received(text):
                            nonlocal hud
                            hud = parse_hud(text)

                        async def frames(track):
                            nonlocal got_video, last_picture
                            mark = time.perf_counter()
                            try:
                                while not self.stopped.is_set():
                                    frame = await track.recv()
                                    draw(self.hwnd, frame, hud, painter)
                                    last_picture = time.monotonic()
                                    self.shown += 1
                                    if self.shown % 150 == 0:  # received video rate, for the measures
                                        now = time.perf_counter()
                                        print(f"vidéo reçue: {frame.width}x{frame.height}, {150 / (now - mark):.1f} im/s", flush=True)
                                        mark = now
                                    if not got_video:
                                        got_video = True
                                        self.events.put(("video", ""))
                            except MediaStreamError:
                                pass
                            except Exception:  # a dead consumer would otherwise leave the window waiting, silently
                                traceback.print_exc()
                                self.events.put(("hint", T("Image illisible, voir le journal du client.")))
                                raise

                        def track_started(track):
                            print("piste reçue:", track.kind, flush=True)
                            nonlocal consumer, sound
                            if track.kind == "audio":
                                sound = asyncio.create_task(self.listen(track))
                                return
                            consumer = asyncio.create_task(frames(track))

                        def read_pad():
                            if time.monotonic() - felt_at > .4:
                                xinput.rumble()
                            return xinput.read() if background or self.focused.is_set() else None

                        def echoed(message):
                            nonlocal felt_at
                            motors = message.get("motors")
                            if isinstance(motors, list) and len(motors) == 2 and all(
                                    type(m) is int and 0 <= m <= 255 for m in motors):
                                felt_at = time.monotonic()
                                xinput.rumble(*motors)
                            if message.get("video_error"):
                                self.events.put(("hint", T("Impossible de négocier le flux. Vérifiez le réseau local.")))
                            elif message.get("video") is False:
                                self.events.put(("status", T("Image en attente · commandes au repos")))
                            elif message.get("active"):
                                self.events.put(("status", T("P{} · manette reçue · {} états", joined["seat"], message["count"])))
                            else:
                                self.events.put(("status", T("Commandes au repos · branchez une manette XInput")))

                        try:
                            background = self.options.background_input
                            await play_session(ws, joined,
                                               read_pad, echoed, track_started, lambda: not self.stopped.is_set(), hud_received,
                                               lambda: None if last_picture is None else time.monotonic() - last_picture)
                        finally:
                            xinput.rumble()
                            tasks = [t for t in (consumer, sound) if t]
                            for task in tasks:
                                task.cancel()
                            await asyncio.gather(*tasks, return_exceptions=True)
            except SeatError as error:
                if str(error) == "reprise_expirée" and resume:
                    resume = None
                    continue
                names = {"device_rejected": T("Cet appareil a été révoqué. Réappairez-le sur l’hôte."),
                         "device_already_playing": T("Cet appareil est déjà connecté."),
                         "slot_indisponible": T("Les trois places sont occupées.")}
                raise SeatError(names.get(str(error), str(error))) from error
            except (ssl.SSLError,) as error:
                raise PairError(T("Identité TLS de l’hôte refusée.")) from error
            except (ClientError, OSError, TimeoutError, TypeError):
                if not connected_once:
                    raise PairError(T("Hôte inaccessible ou identité TLS refusée."))
            if not self.stopped.is_set():
                lost_at = lost_at or time.monotonic()
                if time.monotonic() - lost_at > RETRY_SECONDS:
                    raise PairError(T("La partie ne répond plus depuis 2 minutes. Vérifiez que le jeu tourne, puis Rejoindre."))
                self.events.put(("hint", T("Reconnexion automatique…")))
                self.events.put(("status", T("Commandes au repos")))
                await asyncio.to_thread(self.stopped.wait, delay)  # Quitter n'attend pas la fin du délai
                delay = min(delay * 2, 5.0)

    async def listen(self, track):
        try:
            await play_track(track, self.speaker)
        except MediaStreamError:
            pass
        except Exception:  # the game goes on without sound
            traceback.print_exc()
        finally:
            self.speaker.close()

    def tick(self):
        found = self.discovery.snapshot() if self.discovery else ()
        current = found + tuple(e for e in self.remembered if all(f.id != e.id for f in found))
        if not (self.worker and self.worker.is_alive()) and current != self.hosts:
            idx = self.pick.current()
            previous = self.hosts[idx].id if 0 <= idx < len(self.hosts) else None
            self.hosts = current
            self.pick["values"] = [f"{h.label} · {h.id[:6]}" for h in current]
            if current:
                self.pick.current(next((i for i, h in enumerate(current) if h.id == previous), 0))
                self.host_line.configure(text="\u25CF  " + T("Partie trouvée : {}", self.hosts[self.pick.current()].label), fg=GREEN)
                self.show_pair()
            else:
                self.pick.set("")
                self.set_play(False)
                self.host_line.configure(text="\u25CB  " + T("Recherche d’une partie sur le réseau…"), fg=MUTED)
                self.hint.configure(text=T("Sur le même réseau, la partie apparaît seule. Sinon : Rejoindre."))
        while not self.events.empty():
            kind, text = self.events.get()
            if kind == "hint":
                self.hint.configure(text=text)
                self.stats["état"] = text
            elif kind == "status":
                self.status.configure(text=text)
            elif kind == "ready":
                self.b_leave.set(False)
                self.join_go.set(True)
                self.pick.configure(state="readonly")
                self.set_play(self.pick.current() >= 0)
                self.wake()  # while still playing: brings the bar and the status line back
                self.playing = False
                self.exit_fullscreen()
                self.show("home")
            elif kind == "video":
                self.playing = True
                self.show(None)
                self.idle_at = time.monotonic()
                if not self.options.windowed:
                    self.enter_fullscreen()
        if self.options.join and (current or self.address.get().strip()) and not self.worker:
            self.go()
        now = time.monotonic()
        if now - self.shown_at >= 1:
            if self.shown:
                rate = T("{} im/s", round(self.shown / (now - self.shown_at)))
                self.root.title(f"TwinPort Client · {rate}")
                self.stats["vidéo"] = rate
            self.shown, self.shown_at = 0, now
            idx = self.pick.current()
            host = self.hosts[idx] if 0 <= idx < len(self.hosts) else None
            self.tech.configure(text="\n".join([
                T("hôte      {}", host.label if host else "—"),
                T("adresse   {}", f"{host.address}:{host.port}" if host else "—"),
                T("identité  {}", host.id[:16] + "…" if host else "—"),
                T("vidéo     {}", self.stats["vidéo"]),
                T("son       {}", T("coupé") if self.speaker.muted else T("actif") if self.speaker.played else "—"),
                T("manette   {}", f"XInput {self.pad.selected + 1}" if self.pad_seen and self.pad.selected is not None
                  else T("aucune")),
                T("état      {}", self.stats["état"])]))
        self.poll_pad()
        if self.playing and now - self.idle_at > 2.5 and self.bar.winfo_ismapped():
            self.bar.pack_forget()
            self.status.pack_forget()  # the whole picture is the game's
        self.root.after(70, self.tick)

    def enter_fullscreen(self):
        if not self.fullscreen:
            self.fullscreen = True
            self.root.attributes("-fullscreen", True)

    def exit_fullscreen(self):
        if self.fullscreen:
            self.fullscreen = False
            self.root.attributes("-fullscreen", False)

    def toggle_fullscreen(self):
        self.exit_fullscreen() if self.fullscreen else self.enter_fullscreen()

    def toggle_sound(self):
        self.speaker.muted = not self.speaker.muted
        self.b_sound.configure(text="\uE74F" if self.speaker.muted else "\uE767")

    def stop(self):
        self.stopped.set()
        self.exit_fullscreen()
        if self.worker and self.worker.is_alive():
            self.hint.configure(text=T("Déconnexion…"))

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
    parser.add_argument("--address", help="adresse IPv4 de l’hôte (VPN)")
    parser.add_argument("--invitation", type=Path, help="fichier contenant l’invitation de l’hôte")
    parser.add_argument("--pad", type=int, choices=range(4), help="manette XInput lue (0 à 3)")
    parser.add_argument("--background-input", action="store_true",
                        help="envoyer la manette même sans le focus (essai sur un seul PC)")
    parser.add_argument("--windowed", action="store_true", help="ne pas passer en plein écran")
    parser.add_argument("--join", action="store_true", help="rejoindre dès qu’un hôte est connu")
    parser.add_argument("--geometry", help="taille et place de la fenêtre, ex. 2560x1440+2560+0 (essai sur un seul PC)")
    parser.add_argument("--topmost", action="store_true", help="fenêtre au-dessus du jeu (essai sur un seul PC)")
    args = parser.parse_args()
    if args.probe:
        try:
            asyncio.run(probe(*args.probe))
        except Exception as error:
            args.probe[1].write_text(f"Échec du banc: {type(error).__name__}: {error}\n", encoding="utf-8")
            raise SystemExit(1) from error
        return
    root = tk.Tk()
    Window(root, args.profile, args)
    root.mainloop()


if __name__ == "__main__":
    # One executable for both sides: TwinPort.exe starts the host with --host on the game's computer.
    if sys.argv[1:2] == ["--host"]:
        del sys.argv[1]
        import native_host
        native_host.main()
    else:
        main()
