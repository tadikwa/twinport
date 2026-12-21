# TwinPort Remote: two friends, two PCs

One of you runs the game. The other joins as player 2 from another PC, with their own picture, the game's sound and their own controller. The friend who joins needs **neither GTA VI, nor VODKA, nor TwinPort**: only the small Remote client.

**Experimental.** It was tested on one PC, host and client side by side (automated runs), not yet between two PCs. Both PCs must be on the **same local network**: playing over the Internet, even through a VPN, does not work yet.

## What you need

| | Host (runs the game) | Friend (joins) |
|--|--|--|
| Programs | GTA VI, VODKA 0.8.1 and [TwinPort](../README.md#install) | [TwinPort Remote client](https://github.com/tadikwa/twinport/releases/download/v0.9.0/TwinPort-Remote-Client-0.9.0-win64.zip) (about 53 MB), nothing to install |
| Windows | Windows 10 or 11, 64-bit | Windows 10 or 11, 64-bit |
| Controller | One, for player 1 | One Xbox (XInput) controller |
| Graphics card | Enough for split screen: the game draws both views. An NVIDIA card encodes the picture; without it the processor does, more slowly (not tested) | Any: the client only shows a 720p video |
| Network | The same router, if possible by cable | The same router, if possible by cable |

Everything the client needs (Python, the video decoder, encryption) is inside the program. It writes nothing outside `%LOCALAPPDATA%\TwinPort Labs`, where it remembers your hosts.

## Host: start the game

1. Open `TwinPort\TwinPort.exe`. In **Options**, choose **Co-op - Remote (experimental)**.

   <img src="../assets/screenshots/remote-options.png" alt="TwinPort Options menu with the Remote mode and the Copy the Remote invitation command" width="560">

2. Click **Play**, then **Play** in VODKA (with **Options > Play starts the game directly**, the game starts by itself). If Windows Firewall asks about `TwinPortClient.exe`, allow it on **private networks only**.
3. Wait for `TwinPort Remote ready` in the TwinPort window.
4. First time with this friend: **Options > Copy the Remote invitation**, and send it privately. It is valid for 3 minutes and works once. Their PC is then remembered.

## Friend: join with a controller

The client's window is in English, or in French when Windows is in French.

1. Download and extract the [Remote client ZIP](https://github.com/tadikwa/twinport/releases/download/v0.9.0/TwinPort-Remote-Client-0.9.0-win64.zip), then open `TwinPortClient.exe`. It is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.
2. Plug in your controller. The host's game appears by itself: **Game found**.

   <img src="../assets/screenshots/remote-client-home.png" alt="Remote client, home page: a game was found on the network" width="560">

3. First time only: click **Join**, paste the invitation in the first box, leave the address empty, click the big **Join** button.

   <img src="../assets/screenshots/remote-client-join.png" alt="Remote client, join page: invitation and optional address" width="560">

   Next times, **Play** or **A** on the controller is enough.
4. Once the host's game is on screen, press **START** on your controller. You are player 2, with your own view, the game's sound and the vibration of your character in your controller.

| In the client | What it does |
|--|--|
| **F11** / **Esc** | Full screen / back |
| **M**, or the sound button in the bar | Mute or unmute the game |
| **Advanced settings** | Host, picture rate, sound and controller state |

<img src="../assets/screenshots/remote-client-settings.png" alt="Remote client, settings page: host, video and controller state" width="560">

If the connection drops, the client tries again by itself for 2 minutes and player 2's place is kept for 10 seconds. The host stops when the game closes.

## Current limits

- **Same local network only.** The host listens on its local address and refuses other networks. The address box mentions a VPN, but the host does not answer there yet. Never open ports on your router for this.
- **The sound is the host's sound**: what the host hears, with the same left and right. Only the game is captured, not your voice call or your music. If you play in the same room, mute the client.
- Sound and vibration need version 0.9.0 or later on both sides. With a Beta 6 client or host, you get the picture only.
- **One remote player**, always player 2, with an Xbox (XInput) controller.
- 1280x720 picture. The game draws two views, so expect split-screen speed: about 13 to 16 images per second in 4K with ray tracing on the test PC (RTX 5070 Ti). Lower the resolution or turn ray tracing off on the host to go faster.
- The controller is read only while the client's window is in front.
- If the host PC freezes for more than a quarter of a second, the friend's controller is put at rest for an instant, on purpose.

## If it does not work

| You see | Try |
|--|--|
| *Looking for a game on the network…* | Check that the host shows `TwinPort Remote ready`, that both PCs use the same router (not a guest Wi-Fi) and that Windows calls the network **Private**. Then try **Join** with the host's local IPv4 address (`192.168.…`, shown by `ipconfig`) and a new invitation |
| The invitation is refused | It is older than 3 minutes or already used: copy a new one |
| *Host unreachable* | The host's firewall: allow `TwinPortClient.exe` on private networks. Ports: TCP 8776 and 8777, and UDP for the picture |
| `already uses port 8776` on the host | Another program or an old host holds the port: TwinPort names it; close it, then Play |
| Picture but no sound | Press **M**, check the client in the Windows volume mixer, and that both sides are 0.9.0 or later. The host needs Windows 10 version 2004 or later for the sound |
| Connected, but the controller does nothing | Click the client's window, then press START |
| Start again from zero on the friend's PC | Delete `%LOCALAPPDATA%\TwinPort Labs`, then use a new invitation |

The host's log is `TwinPort\remote-host\host.log`. It contains your PC's name and local address: read it before you post it.

## Security

Each PC is paired once with the invitation; the connection is encrypted and tied to that host. TwinPort has no server and sends nothing to the Internet. Whoever gets a valid invitation on your network can join: send it privately.
