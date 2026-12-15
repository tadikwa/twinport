from pathlib import Path, PureWindowsPath

source = Path(SPECPATH)
a = Analysis(
    [str(source / "client.py")],
    pathex=[],
    binaries=[],
    datas=[],
    hiddenimports=[],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=["numpy", "PIL", "pytest", "pydantic"],
    noarchive=False,
)
# PyAV wheels make these DLLs available from av.libs. Dependency analysis
# also copies some into the archive root. Drop only the exact same source.
nested = {(PureWindowsPath(name).name.lower(), Path(path).resolve())
          for name, path, kind in a.binaries if PureWindowsPath(name).parent.name.lower() == "av.libs"}
a.binaries = [(name, path, kind) for name, path, kind in a.binaries
              if not (PureWindowsPath(name).parent == PureWindowsPath(".")
                      and (name.lower(), Path(path).resolve()) in nested)]
pyz = PYZ(a.pure)
exe = EXE(pyz, a.scripts, a.binaries, a.datas, [], name="TwinPortClient",
          debug=False, strip=False, upx=False, console=False)
