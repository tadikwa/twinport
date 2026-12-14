# Building TwinPort 0.3.0 from source

`TwinPort-0.3.0-source.zip`, published with the release, holds the complete corresponding source of every binary in `TwinPort-0.3.0-win64.zip`:

| Binary in the download | Built from (folder in the source archive) | License |
|---|---|---|
| `TwinPort.exe` | `launcher/` | MIT |
| `payload/0.7.0/vodka-coop.exe` | `vodka/`: VODKA [`ad61e45`](https://github.com/skuza-oss/vodka/tree/ad61e45734ef790fe2de3f16e425eb566e48fc2d) (0.7.0) + `patches/vodka-0.7.0-coop.patch`, already applied | GPL-3.0-or-later |
| `payload/0.7.1/vodka-coop.exe` | `vodka-071/`: VODKA [`0585b40`](https://github.com/skuza-oss/vodka/tree/0585b4086b34ce767e0e2e16274ddab240ceba9a), tag `v0.7.1` (0.7.1) + `patches/vodka-0.7.1-coop.patch`, already applied | GPL-3.0-or-later |
| `payload/*/shvi/shvi_core.dll` | `deps/scripthook-vi/` + `deps/minhook/` (patched), `deps/imgui/`, `deps/zycore/`, `deps/zydis/` | GPL-3.0-or-later, BSD-2-Clause, MIT |
| `payload/*/shvi/plugins/story_probe.asi` | `plugin/` with the ScriptHook VI SDK of `deps/scripthook-vi/` | GPL-3.0-or-later |
| `app/*.ps1` | `package/` (shipped as source) | GPL-3.0-or-later |

`vendor/` holds every Rust crate pinned by the two `Cargo.lock` files, so the build runs offline. Upstream revisions of the C/C++ dependencies:

| Dependency | Revision |
|---|---|
| ScriptHook VI | [`78032d49`](https://github.com/modpapi/scripthook-vi/tree/78032d49a1e67941f370962707bb324670f82ca1) + `patches/scripthook-vi-coop.patch` |
| MinHook | [`c3fcafdc`](https://github.com/TsudaKageyu/minhook/tree/c3fcafdc10146beb5919319d0683e44e3c30d537) + `patches/minhook-coop.patch` |
| Dear ImGui | [`c1aaac65`](https://github.com/ocornut/imgui/tree/c1aaac65e896a45f81f47a4d68f9959e0f86c859) |
| Zycore | [`0b2432ce`](https://github.com/zyantific/zycore-c/tree/0b2432ced0884fd152b471d97ecf0258ff4d859f) |
| Zydis | [`a2278f1d`](https://github.com/zyantific/zydis/tree/a2278f1d254e492f6a6b39f6cb5d1f5d515659dc) |

The VODKA folders leave out upstream's `.github/` folder (CI files and an image), which the build does not use.

## Tools

Windows x64, Visual Studio Build Tools with MSVC and the Windows SDK 10.0.26100.0 (DXC included), CMake 3.24+, Ninja, Rust 1.98.1 (`rust-toolchain.toml`).

## Commands

Open a Developer PowerShell x64 in the extracted archive. The two VODKA cores are built from drive `Z:` with the folder names and build IDs below, as the release was: the cores keep a fallback path to their build folder.

```powershell
$root = (Get-Location).Path
subst Z: $root
$env:DXC = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe'
$env:CARGO_PROFILE_RELEASE_DEBUG = '0'
$env:CARGO_ENCODED_RUSTFLAGS = @('--remap-path-prefix=Z:\=/build/vodka-coop/', '--remap-path-prefix=Z:/=/build/vodka-coop/',
  '-C', 'link-arg=/PDBALTPATH:vodka-coop.pdb') -join [char]31
foreach ($core in @(@('vodka', 'rust-private-free', '0.1.3-local-coop+vodka.0.7.0'),
                    @('vodka-071', 'rust-release-071', '0.1.4-local-coop+vodka.0.7.1'))) {
  $env:CARGO_TARGET_DIR = "Z:\$($core[1])"; $env:VODKA_BUILD_ID = $core[2]
  Push-Location "Z:\$($core[0])"
  cargo build --locked --offline --release -p larp --target x86_64-pc-windows-msvc
  cargo test --locked --offline --release -p larp-hle --lib modules::gameinput --target x86_64-pc-windows-msvc
  Pop-Location
}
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

Outputs: `rust-private-free\…\release\vodka.exe` (0.7.0 core), `rust-release-071\…\release\vodka.exe` (0.7.1 core), `out\core\shvi_core.dll`, `out\plugin\story_probe.asi`, `build\launcher\TwinPort.exe`.

## Assembling the download

`package/stage.ps1` builds the `TwinPort` folder, once per VODKA version on the same destination. It takes the binaries above and an official VODKA release (zip or extracted folder), whose fingerprints it checks. It records the SHA-256 of the native table and of VODKA's shader replacements without copying them: TwinPort fetches them on the player's machine at first launch.

```powershell
foreach ($v in '0.7.0', '0.7.1') {
  package\stage.ps1 -Destination dist\stage\TwinPort -VodkaVersion $v -UpstreamZip <official vodka-win64.zip for $v> `
    -HostExe <vodka.exe built for $v> -CoreDll out\core\shvi_core.dll -PluginAsi out\plugin\story_probe.asi `
    -NativeTable <native_table_full.json from ScriptHook VI 78032d49> -LauncherExe build\launcher\TwinPort.exe
}
```
