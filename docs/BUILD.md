# Building TwinPort 1.0.0 from source

`TwinPort-1.0.0-source.zip`, published with the release, holds the complete corresponding source of every binary in `TwinPort-1.0.0-win64.zip`:

TwinPort 1.0.0 builds the VODKA core from VODKA 0.9.0 with the TwinPort changes (build ID `1.0.0-rc3+vodka.0.9.0`, with the independent views, the per-view auto exposure and the NVENC encoder of TwinPort Remote), the in-game plugin, `shvi_core.dll`, the launcher (TwinPort.exe) and the Remote client. The core and the plugin are those of the unpublished release candidate 3, kept byte for byte, so the core keeps its build ID; `TwinPort.exe` alone is rebuilt for the final version number. Compared with RC 2, the VODKA core, the plugin and the launcher change: `shvi_core.dll` in the download is that of 0.9.1 and the Remote client that of 0.9.0, built from the same sources; the NativeDB table is the Alpha 1 file. The Remote sources (`labs/remote/`) are included, and the Remote client `remote/TwinPortClient.exe` is part of the download.

| Binary in the download | Built from (folder in the source archive) | License |
|---|---|---|
| `TwinPort.exe` | `launcher/` | MIT |
| `payload/0.9.0/vodka-coop.exe` | `vodka-090/`: VODKA [`e71f45a`](https://github.com/skuza-oss/vodka/tree/e71f45ab581e2a6e4562e3dd4413ee72a29add5b), tag `v0.9.0` (0.9.0) + `patches/vodka-0.9.0-coop.patch`, already applied | GPL-3.0-or-later |
| `payload/0.9.0/shvi/shvi_core.dll` | `deps/scripthook-vi/` and `deps/minhook/` (both patched), `deps/imgui/`, `deps/zycore/`, `deps/zydis/` | GPL-3.0-or-later, BSD-2-Clause, MIT |
| `payload/0.9.0/shvi/plugins/story_probe.asi` | `plugin/` with the ScriptHook VI SDK of `deps/scripthook-vi/` | GPL-3.0-or-later |
| `app/*.ps1` | `package/` (shipped as source) | GPL-3.0-or-later |

`vendor/` holds every Rust crate pinned by `vodka-090/Cargo.lock`, so the build runs offline. Upstream revisions of the C/C++ dependencies:

| Dependency | Revision |
|---|---|
| ScriptHook VI | [`78032d49`](https://github.com/modpapi/scripthook-vi/tree/78032d49a1e67941f370962707bb324670f82ca1) + `patches/scripthook-vi-coop.patch` |
| MinHook | [`c3fcafdc`](https://github.com/TsudaKageyu/minhook/tree/c3fcafdc10146beb5919319d0683e44e3c30d537) + `patches/minhook-coop.patch` |
| Dear ImGui | [`c1aaac65`](https://github.com/ocornut/imgui/tree/c1aaac65e896a45f81f47a4d68f9959e0f86c859) |
| Zycore | [`0b2432ce`](https://github.com/zyantific/zycore-c/tree/0b2432ced0884fd152b471d97ecf0258ff4d859f) |
| Zydis | [`a2278f1d`](https://github.com/zyantific/zydis/tree/a2278f1d254e492f6a6b39f6cb5d1f5d515659dc) |

The patched folders hold the patches already applied. The VODKA folder leaves out upstream's `.github/` folder (CI files and an image), which the build does not use.

## Tools

Windows x64, Visual Studio Build Tools with MSVC and the Windows SDK 10.0.26100.0 (DXC included), CMake 3.24+, Ninja, Rust 1.98.1 (`rust-toolchain.toml`). Releases 0.4.0 to 0.6.0 used MSVC 14.51 (Build Tools 18) for the ScriptHook core and the plugin, and MSVC 14.44 (Build Tools 2022) for the launcher and to link the VODKA cores.

## Commands

Open a Developer PowerShell x64 in the extracted archive. The VODKA core is built from drive `Z:` with the folder names and build ID below, as the release was: the core keeps a fallback path to its build folder.

```powershell
$root = (Get-Location).Path
subst Z: $root
$env:DXC = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe'
$env:CARGO_PROFILE_RELEASE_DEBUG = '0'
$env:CARGO_TARGET_DIR = 'Z:\rust-release-090'
$env:VODKA_BUILD_ID = '1.0.0-rc3+vodka.0.9.0'
# The release read the crates from Cargo's cache: the third remap gives vendor/ the same path in the binary.
$env:CARGO_ENCODED_RUSTFLAGS = @('-C', 'target-cpu=x86-64-v3', '--remap-path-prefix=Z:\=/build/vodka-coop/', '--remap-path-prefix=Z:/=/build/vodka-coop/',
  '--remap-path-prefix=Z:\vodka-090\..\vendor=/build/vodka-coop/cargo-home\registry\src\index.crates.io-1949cf8c6b5b557f',
  '-C', 'link-arg=/PDBALTPATH:vodka-coop.pdb') -join [char]31
Push-Location Z:\vodka-090
cargo build --locked --offline --release -p larp --target x86_64-pc-windows-msvc
cargo test --locked --offline --release -p larp-hle --lib modules::gameinput --target x86_64-pc-windows-msvc
Pop-Location
subst Z: /D

$flags = @('-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_TRY_COMPILE_CONFIGURATION=Release',
  '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded', '-DCMAKE_POLICY_DEFAULT_CMP0141=NEW',
  '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded', '-DFETCHCONTENT_FULLY_DISCONNECTED=ON')
cmake -S "$root/deps/scripthook-vi" -B "$root/out/core" @flags `
  "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=$root/deps/minhook" "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$root/deps/imgui" `
  "-DFETCHCONTENT_SOURCE_DIR_ZYCORE=$root/deps/zycore" "-DFETCHCONTENT_SOURCE_DIR_ZYDIS=$root/deps/zydis"
cmake --build "$root/out/core" --target shvi_core
cmake -S "$root/plugin" -B "$root/out/plugin" @flags "-DSHVI_SOURCE_DIR=$root/deps/scripthook-vi"
cmake --build "$root/out/plugin"
ctest --test-dir "$root/out/plugin" --output-on-failure --no-tests=error

powershell -ExecutionPolicy Bypass -File tools\build-launcher.ps1
```

The Remote client: in a Python 3.14 virtual environment, `pip install aiortc==1.17.2 av==19.1.0 aiohttp==3.14.5 zeroconf==0.154.1 cryptography==51.0.1 spake2==0.9` (their pinned dependencies are listed in THIRD_PARTY_NOTICES.md), then, with PyInstaller 6.22.0 in the Python that runs it:

```powershell
powershell -ExecutionPolicy Bypass -File labs\remote\build.ps1 -Destination out\remote -SitePackages <venv>\Lib\site-packages
```

Outputs: `rust-release-090\…\release\vodka.exe` (VODKA 0.9.0 core), `out\core\shvi_core.dll`, `out\plugin\story_probe.asi`, `build\launcher\TwinPort.exe` and `out\remote\TwinPortClient.exe`.

## Comparing with the release

Checked for 0.6.0 by rebuilding everything from `TwinPort-0.6.0-source.zip` with the commands above:

- `vodka-coop.exe`: identical apart from the link timestamp and the PDB identifier; the `gameinput` tests pass (181 passed, 2 ignored).
- `TwinPort.exe`: identical apart from the timestamp once `launcher/launcher.manifest` has CRLF line endings, as on the release machine (the archive stores LF, which changes the embedded manifest by 13 bytes).
- `story_probe.asi` and `shvi_core.dll`: MSVC hashes the source path into anonymous-namespace names, which also moves code. Built from the same drive path, the plugin from the archive is identical to the release build apart from the timestamp. `shvi_core.dll` differs by those names in the same way.

## Assembling the download

`package/stage.ps1` builds the `TwinPort` folder for VODKA 0.9.0. It takes the binaries above and the official VODKA 0.9.0 release (zip or extracted folder), whose fingerprints it checks. It copies the native table (`-NativeTable`, checked against its SHA-256) into the payload, and records the SHA-256 of VODKA's shader replacements without copying them: TwinPort copies those from the player's VODKA folder at first launch.

```powershell
package\stage.ps1 -Destination dist\stage\TwinPort -UpstreamZip <official VODKA 0.9.0 vodka-win64.zip> `
  -HostExe rust-release-090\x86_64-pc-windows-msvc\release\vodka.exe -CoreDll out\core\shvi_core.dll `
  -PluginAsi out\plugin\story_probe.asi -NativeTable <native_table_full.json from ScriptHook VI 78032d49> `
  -LauncherExe build\launcher\TwinPort.exe -RemoteExe out\remote\TwinPortClient.exe
```

Never swap a file in a staged folder by hand: stage again. Before publishing, check the ZIP itself; it fails when a shipped payload file does not match `hashes.json` (the 0.5.0 download did not start for that reason):

```powershell
python -I tools\check-package.py TwinPort-X.Y.Z-win64.zip
```

The separate Remote client ZIP comes from the same staged folder:

```powershell
python -I package\client-zip.py dist\stage\TwinPort TwinPort-Remote-Client-X.Y.Z-win64.zip
```
