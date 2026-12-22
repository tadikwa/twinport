# Licenses and credits

TwinPort's own launcher, kit and tools are under the MIT License, see [LICENSE](LICENSE) (in the download: `licenses/TwinPort-MIT.txt`). The co-op plugin (4PlayersCoop-owned code), the VODKA and ScriptHook VI patches, the package scripts and the co-op changes authored for this project are under **GPL-3.0-or-later**, see [licenses/GPL-3.0.txt](licenses/GPL-3.0.txt). Upstream code and third-party material retain their original licenses and copyright notices.

## VODKA integration

TwinPort includes a modified VODKA 0.9.0 host, built from [VODKA 0.9.0](https://github.com/skuza-oss/vodka/tree/e71f45ab581e2a6e4562e3dd4413ee72a29add5b) by skuza and contributors, GPL-3.0-or-later. It adapts the [VODKA 0.6.0 port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0/tree/e286764ef06fbf6617b51c8a7445fc7889b4a43d) by ToxiCreep, which integrated the ScriptHook and input patches by vyksav on 2026-12-11. The changes are in [patches/](patches) (`vodka-0.9.0-coop.patch`); the source archive published with each release holds the patched host, licenses and build scripts.

## 4PlayersCoop

The co-op plugin in [plugin/](plugin) is a port of [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and contributors, GPL-3.0-or-later: its clone system, movement and vehicle tasks and shared camera. The VODKA port follows [ToxiCreep's fork](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0/tree/e286764ef06fbf6617b51c8a7445fc7889b4a43d). The TwinPort changes (controller routing per player, drop-in with START, VODKA 0.7.x support) are under the same license.

Later 4PlayersCoop work by vyksav, adapted to TwinPort and VODKA 0.8.1 on 2026-12-18, carried over to 0.9.0 (GPL-3.0-or-later, each changed place is marked in the source with the upstream version and the date):

| TwinPort change | 4PlayersCoop source |
| --- | --- |
| DX12 overlay: command allocator ring of at least six slots | v2.0.1, [`aeac5bf`](https://github.com/vyksav/4PlayersCoop/commit/aeac5bf73f25811e9deec6131876e6d7fbb3459e) |
| DX12 overlay: no submission when nothing is drawn, with its WARP test | v2.0.0, [`9485d3f`](https://github.com/vyksav/4PlayersCoop/commit/9485d3f97854aeace4634bbf6a7fc6d8af87c311) |
| Analog walk pace, secondary driving (brake/handbrake, smoothed steering) | v2.0.1, [`aeac5bf`](https://github.com/vyksav/4PlayersCoop/commit/aeac5bf73f25811e9deec6131876e6d7fbb3459e) |
| Boarding: a seat in player 1's car first, entry into a parked locked car | v2.0.2, [`8cfa50f`](https://github.com/vyksav/4PlayersCoop/commit/8cfa50f05857b5d8e1fd767b143ea7814d059886) |
| Passenger button held until released (runner) | v2.0.0, [`30fda1f`](https://github.com/vyksav/4PlayersCoop/commit/30fda1f575b30a470897049ab1ae5d254557717c) |
| Exclusive driver for player 2 | v2.0.0, [`30fda1f`](https://github.com/vyksav/4PlayersCoop/commit/30fda1f575b30a470897049ab1ae5d254557717c) |
| Co-op ABI 1.8 `native_call_succeeded`, creation confirmed by the pinned task result | v1.1.0, [`99a2173`](https://github.com/vyksav/4PlayersCoop/commit/99a21739b0e05092b1ca8af618d4cf265995252b), [`dafc4e5`](https://github.com/vyksav/4PlayersCoop/commit/dafc4e5d02ecffde3e224f3ee7e650a9864906a9) |
| Creation in formation | v2.0.0, [`6ff9b84`](https://github.com/vyksav/4PlayersCoop/commit/6ff9b8472c1631351b2b2ba67315fd577cfe8859) |
| Player removal in a valid script context, NPC handback | v1.1.0, [`3d15b20`](https://github.com/vyksav/4PlayersCoop/commit/3d15b204a5abd9d1910706208d2ba8e9ce5a5858), [`bce0729`](https://github.com/vyksav/4PlayersCoop/commit/bce07296700f4f124a05a1db281c45898165249d) |
| Ammo spent only on a dispatched shot, no automatic refill | v1.1.0, [`0aeab8c`](https://github.com/vyksav/4PlayersCoop/commit/0aeab8ce1b8b0672112f3f5a995198ad37cec3d0) |
| Jason and Lucia as independent models, NPC appearance kept in place | v2.0.0, [`04fd01d`](https://github.com/vyksav/4PlayersCoop/commit/04fd01d7a0843f5b096b6da3a7855ae5457ade60) |
| HID pads (DualShock 4, DualSense) in mixed slots, rumble per source (runner) | v2.0.0, [`9485d3f`](https://github.com/vyksav/4PlayersCoop/commit/9485d3f97854aeace4634bbf6a7fc6d8af87c311) |
| Bounded boarding, passenger aim cleared, guarded return to the wheel, driving task renewal, steering reset, with their tests | v2.1.0, [`9a8fad9`](https://github.com/vyksav/4PlayersCoop/commit/9a8fad9fd68cbbf0367f3b9bd363c19e6862ea92), [`07e2114`](https://github.com/vyksav/4PlayersCoop/commit/07e21142a3b8b92b7b76055b620eb7b16af333cc) |
| Driver aiming and shooting, driver camera, vehicle vibration (plugin and runner), with their tests | v2.1.0, [`9a8fad9`](https://github.com/vyksav/4PlayersCoop/commit/9a8fad9fd68cbbf0367f3b9bd363c19e6862ea92), [`07e2114`](https://github.com/vyksav/4PlayersCoop/commit/07e21142a3b8b92b7b76055b620eb7b16af333cc) |

## FasterMP

[FasterMP](https://github.com/traidy2222/FasterMP) (formerly SixM) by traidy2222 and contributors, GPL-3.0-or-later, read on 2026-12-22 at commit [`313d983`](https://github.com/traidy2222/FasterMP/tree/313d983da69241294ec3e45784a8272e43164522). No code was copied. One finding documented in its `mods/sixm/src/limp_guard.rs` is applied in TwinPort's own code: clearing the tasks of a ragdolling character immediately can crash the game, so the plugin uses the ordinary task clear for a co-op player in that state.

## LARP

- **LarpCity / LARP** by its contributors, based on CNF LARP and VIctory. The historical co-op mod used [LarpCity v1.2.4](https://github.com/larpcity/larp/tree/00af3db58c7dd218888584cac1f94c7232286f49), under GPL-3.0-or-later. See the [upstream credits](https://github.com/larpcity/larp/blob/00af3db58c7dd218888584cac1f94c7232286f49/README.md#credits-contributors--license) and [license text](licenses/LARP-GPL-3.0.txt).
- **D3D12 Memory Allocator 3.3.0**, Advanced Micro Devices, Inc. and contributors, under MIT. The upstream notices also credit Microsoft DirectX Graphics Samples and AMD Vulkan Memory Allocator. See [license](licenses/D3D12MA-MIT.txt) and [notices](licenses/D3D12MA-NOTICES.txt).
- **NVIDIA Image Scaling**, NVIDIA Corporation and affiliates, under MIT. See [license](licenses/NIS-MIT.txt).
- **Rust dependencies** are pinned by the upstream `Cargo.lock`. Examples include `iced-x86` (MIT), `mimalloc` and `libmimalloc-sys` (MIT), `opus-pure` (BSD-3-Clause), `fast-bcpack` (MIT or Apache-2.0, with its own notices for bcpack-rs, Microsoft silicon-rans and bcdec), `zlib-rs` (Zlib), and crates with MIT, Apache-2.0, Unicode-3.0, CC0, MIT-0 or Unlicense terms or options. The build source bundle includes the pinned crates, their manifests and license files. The binary distribution includes their notices and license texts under `licenses/rust/`, including notices for build dependencies.
- **NVIDIA Video Codec SDK header** `nvEncodeAPI.h` (API 12.2), from [nv-codec-headers n12.2.72.0](https://github.com/FFmpeg/nv-codec-headers/tree/c69278340ab1d5559c7d7bf0edf615dc33ddbba7), copyright © 2010–2024 NVIDIA Corporation, under MIT. It declares the NVENC interface compiled into the host for TwinPort Remote (inactive in 0.8.0); the encoder itself is NVIDIA's driver, not shipped. See [license](licenses/nv-codec-headers-MIT.txt).
- **Rust standard library**, from Rust `1.98.1`. See the [toolchain's library copyright and license notices](licenses/Rust-1.98.1-COPYRIGHT-library.html).

## ScriptHook VI

- **ScriptHook VI 0.1.0**, copyright © 2026 the ScriptHook VI contributors, under GPL-3.0-or-later. The co-op core and plugin use the [pinned `modpapi/scripthook-vi` source](https://github.com/modpapi/scripthook-vi/tree/78032d49a1e67941f370962707bb324670f82ca1), including the SDK and trainer headers. See the [license text](licenses/ScriptHook-VI-GPL-3.0.txt) and the [co-op patch](patches/scripthook-vi-coop.patch).
- **MinHook 1.3.4**, copyright © 2009–2017 Tsuda Kageyu, with Hacker Disassembler Engine portions copyright © 2008–2009 Vyacheslav Patkov, under BSD-2-Clause. The modified trampoline is in the [MinHook patch](patches/minhook-coop.patch). See the [complete upstream notices](licenses/MinHook-BSD-2-Clause.txt).
- **Dear ImGui 1.93.0**, copyright © 2014–2026 Omar Cornut, under MIT. See the [license text](licenses/Dear-ImGui-MIT.txt) and [embedded stb notices](licenses/Dear-ImGui-stb-NOTICES.txt). Its default fonts include [ProggyClean](licenses/ProggyClean-MIT.txt) and [ProggyForever](licenses/ProggyForever-MIT.txt), both under MIT. See [Dear ImGui's upstream font credits](https://github.com/ocornut/imgui/blob/c1aaac65e896a45f81f47a4d68f9959e0f86c859/docs/FONTS.md#creditslicenses-for-fonts-included-in-repository).
- **Zycore 1.5.2 and Zydis 4.1.1**, Florian Bernd and Joel Höner, under MIT. These are dependencies of upstream NativeDB tools. See the [Zycore license](licenses/Zycore-MIT.txt) and [Zydis license](licenses/Zydis-MIT.txt).

## TwinPort Remote client

`TwinPortClient.exe` is in the TwinPort download (`payload/0.9.0/remote/`, also used as the host) and in the separate Remote client ZIP. Its sources are in the source archive (`labs/remote/`). It is TwinPort's own Python code (MIT, [labs/remote](labs/remote)) packed by **PyInstaller 6.22.0** (GPL-2.0 with the bootloader exception) with **Python 3.14.3** (PSF License, including its bundled OpenSSL, libffi, zlib and others) and **Tcl/Tk 8.6** (BSD-style). It bundles these Python packages, unmodified: aiortc 1.17.2, aioice 0.15.1, pylibsrtp 1.1.0, av (PyAV) 19.1.0, pycparser 3.12, idna 3.22 (BSD-3-Clause); aiohttp 3.14.5 (Apache-2.0 and MIT); aiosignal 1.4.0, frozenlist 1.8.0, multidict 7.2.1, propcache 0.5.4, yarl 1.25.1, google-crc32c 1.9.1, pyOpenSSL 26.5.1 (Apache-2.0); cryptography 51.0.1 (Apache-2.0 or BSD-3-Clause); attrs 26.1.0, pyee 16.1.0, spake2 0.9, ifaddr 0.2.0 (MIT); cffi 2.1.1 (MIT-0); dnspython 2.9.2 (ISC); aiohappyeyeballs 2.7.1, typing_extensions 4.16.0 (PSF-2.0); **zeroconf 0.154.1 (LGPL-2.1-or-later)**, used unmodified as a separate module that can be replaced. License texts: [licenses/remote/](licenses/remote) (`licenses/` in the Remote client ZIP).

PyAV 19.1.0 ships **FFmpeg 9.1** libraries (libavcodec 63.24, libavformat 63.16, libavutil 61.19, libavfilter 12.8, libavdevice 63.5, libswscale 10.5, libswresample 7.6) built with **libx264 and libx265**, which makes these FFmpeg libraries GPL-2.0-or-later; they also include dav1d, SVT-AV1, libvpx, opus, libwebp, libvmaf, libvpl, FreeType, HarfBuzz, FriBidi, libunibreak, libiconv, zlib and the MinGW runtime (libgcc, libstdc++, winpthreads), each under its own license. They are the unmodified binaries of the PyAV 19.1.0 wheel for Windows x64 (built by the [PyAV project](https://github.com/PyAV-Org/PyAV) with its [FFmpeg build scripts](https://github.com/PyAV-Org/pyav-ffmpeg)). TwinPort uses FFmpeg to decode the H.264 picture, and on the host to encode it when the graphics card cannot; it does not change these libraries.

## NativeDB data

TwinPort ships an unmodified copy of the **GTA VI NativeDB from ScriptHook VI**, licensed under [CC BY 4.0](licenses/NativeDB-CC-BY-4.0.txt), as `payload/0.9.0/shvi/natives/1794606036.json`. It is `nativedb/db/1794606036/native_table_full.json` from ScriptHook VI commit `78032d49a1e67941f370962707bb324670f82ca1`, SHA-256 `4CF36D398780C4BC669EB61CEBBCDF2D92EB7C75423119FA1D4561264198F4F7`, 1,250,459 bytes. The same file, byte for byte, is redistributed unchanged under CC BY 4.0 by [ViceHook](https://github.com/0x000NULL/vicehook) as `data/natives-1794606036.json` (from ScriptHook VI commit `505c54a`) and published by [Kerosene](https://kerosene.gg/research/database/natives/). The `modpapi/scripthook-vi` repository has been offline since December 2026; no change was made to the data. The licence covers only the rights its contributors hold in the database: it grants nothing over GTA VI or other Rockstar Games / Take-Two material or trademarks. See the [upstream notes on attribution and data provenance](licenses/NativeDB-README.md).

## SDL_GameControllerDB

TwinPort ships controller mappings from the community **SDL_GameControllerDB** (https://github.com/mdqinc/SDL_GameControllerDB), under the [zlib license](licenses/SDL_GameControllerDB-zlib.txt), as `payload/0.9.0/gamecontrollerdb.txt`. It is `gamecontrollerdb.txt` from commit `3fcd764d7663159540146fc2840e044938581c1e`, **altered**: only its Windows lines are kept, without the Xbox (045E), Sony (054C) and Steam (28DE) vendor ids, by `tools/make-gamecontrollerdb.py`; the mappings themselves are unchanged. VODKA's own SDL3.dll reads the file in co-op; nothing is downloaded.

TwinPort uses an existing VODKA installation and copies VODKA's own shader replacements from it on first launch. Game files, game assets, and separately supplied DirectX Agility SDK, Visual C++ Redistributable, DLSS, and FSR binaries are outside this package. GTA VI and third-party trademarks are subject to their owners' rights.
