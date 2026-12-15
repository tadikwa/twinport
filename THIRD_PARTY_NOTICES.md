# Licenses and credits

TwinPort's own launcher, kit and tools are under the MIT License, see [LICENSE](LICENSE) (in the download: `licenses/TwinPort-MIT.txt`). The co-op plugin (4PlayersCoop-owned code), the VODKA and ScriptHook VI patches, the package scripts and the co-op changes authored for this project are under **GPL-3.0-or-later**, see [licenses/GPL-3.0.txt](licenses/GPL-3.0.txt). Upstream code and third-party material retain their original licenses and copyright notices.

## VODKA integration

TwinPort includes a modified VODKA 0.7.5 host, built from [VODKA 0.7.5](https://github.com/skuza-oss/vodka/tree/926b76cb0a931daeb6f8bf04cd99907f4ff2f1cf) by skuza and contributors, GPL-3.0-or-later. It adapts the [VODKA 0.6.0 port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0/tree/e286764ef06fbf6617b51c8a7445fc7889b4a43d) by ToxiCreep, which integrated the ScriptHook and input patches by vyksav on 2026-12-11. The changes are in [patches/](patches) (`vodka-0.7.5-coop.patch`); the source archive published with each release holds the patched host, licenses and build scripts.

## 4PlayersCoop

The co-op plugin in [plugin/](plugin) is a port of [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and contributors, GPL-3.0-or-later: its clone system, movement and vehicle tasks and shared camera. The VODKA port follows [ToxiCreep's fork](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0/tree/e286764ef06fbf6617b51c8a7445fc7889b4a43d). The TwinPort changes (controller routing per player, drop-in with START, VODKA 0.7.x support) are under the same license.

## LARP

- **LarpCity / LARP** by its contributors, based on CNF LARP and VIctory. The historical co-op mod used [LarpCity v1.2.4](https://github.com/larpcity/larp/tree/00af3db58c7dd218888584cac1f94c7232286f49), under GPL-3.0-or-later. See the [upstream credits](https://github.com/larpcity/larp/blob/00af3db58c7dd218888584cac1f94c7232286f49/README.md#credits-contributors--license) and [license text](licenses/LARP-GPL-3.0.txt).
- **D3D12 Memory Allocator 3.3.0**, Advanced Micro Devices, Inc. and contributors, under MIT. The upstream notices also credit Microsoft DirectX Graphics Samples and AMD Vulkan Memory Allocator. See [license](licenses/D3D12MA-MIT.txt) and [notices](licenses/D3D12MA-NOTICES.txt).
- **NVIDIA Image Scaling**, NVIDIA Corporation and affiliates, under MIT. See [license](licenses/NIS-MIT.txt).
- **Rust dependencies** are pinned by the upstream `Cargo.lock`. Examples include `iced-x86` (MIT), `mimalloc` and `libmimalloc-sys` (MIT), `opus-pure` (BSD-3-Clause), `fast-bcpack` (MIT or Apache-2.0, with its own notices for bcpack-rs, Microsoft silicon-rans and bcdec), `zlib-rs` (Zlib), and crates with MIT, Apache-2.0, Unicode-3.0, CC0, MIT-0 or Unlicense terms or options. The build source bundle includes the pinned crates, their manifests and license files. The binary distribution includes their notices and license texts under `licenses/rust/`, including notices for build dependencies.
- **Rust standard library**, from Rust `1.98.1`. See the [toolchain's library copyright and license notices](licenses/Rust-1.98.1-COPYRIGHT-library.html).

## ScriptHook VI

- **ScriptHook VI 0.1.0**, copyright © 2026 the ScriptHook VI contributors, under GPL-3.0-or-later. The co-op core and plugin use the [pinned `modpapi/scripthook-vi` source](https://github.com/modpapi/scripthook-vi/tree/78032d49a1e67941f370962707bb324670f82ca1), including the SDK and trainer headers. See the [license text](licenses/ScriptHook-VI-GPL-3.0.txt) and the [co-op patch](patches/scripthook-vi-coop.patch).
- **MinHook 1.3.4**, copyright © 2009–2017 Tsuda Kageyu, with Hacker Disassembler Engine portions copyright © 2008–2009 Vyacheslav Patkov, under BSD-2-Clause. The modified trampoline is in the [MinHook patch](patches/minhook-coop.patch). See the [complete upstream notices](licenses/MinHook-BSD-2-Clause.txt).
- **Dear ImGui 1.93.0**, copyright © 2014–2026 Omar Cornut, under MIT. See the [license text](licenses/Dear-ImGui-MIT.txt) and [embedded stb notices](licenses/Dear-ImGui-stb-NOTICES.txt). Its default fonts include [ProggyClean](licenses/ProggyClean-MIT.txt) and [ProggyForever](licenses/ProggyForever-MIT.txt), both under MIT. See [Dear ImGui's upstream font credits](https://github.com/ocornut/imgui/blob/c1aaac65e896a45f81f47a4d68f9959e0f86c859/docs/FONTS.md#creditslicenses-for-fonts-included-in-repository).
- **Zycore 1.5.2 and Zydis 4.1.1**, Florian Bernd and Joel Höner, under MIT. These are dependencies of upstream NativeDB tools. See the [Zycore license](licenses/Zycore-MIT.txt) and [Zydis license](licenses/Zydis-MIT.txt).

## NativeDB data

TwinPort ships an unmodified copy of the **GTA VI NativeDB from ScriptHook VI**, licensed under [CC BY 4.0](licenses/NativeDB-CC-BY-4.0.txt), as `payload/0.7.5/shvi/natives/1794606036.json`. It is `nativedb/db/1794606036/native_table_full.json` from ScriptHook VI commit `78032d49a1e67941f370962707bb324670f82ca1`, SHA-256 `4CF36D398780C4BC669EB61CEBBCDF2D92EB7C75423119FA1D4561264198F4F7`, 1,250,459 bytes. The same file, byte for byte, is redistributed unchanged under CC BY 4.0 by [ViceHook](https://github.com/0x000NULL/vicehook) as `data/natives-1794606036.json` (from ScriptHook VI commit `505c54a`) and published by [Kerosene](https://kerosene.gg/research/database/natives/). The `modpapi/scripthook-vi` repository has been offline since December 2026; no change was made to the data. The licence covers only the rights its contributors hold in the database: it grants nothing over GTA VI or other Rockstar Games / Take-Two material or trademarks. See the [upstream notes on attribution and data provenance](licenses/NativeDB-README.md).

TwinPort uses an existing VODKA installation and copies VODKA's own shader replacements from it on first launch. Game files, game assets, and separately supplied DirectX Agility SDK, Visual C++ Redistributable, DLSS, and FSR binaries are outside this package. GTA VI and third-party trademarks are subject to their owners' rights.
