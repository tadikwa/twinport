"""Write the standalone Remote client ZIP (for the friend who joins) from a staged TwinPort folder.

Usage: python -I package/client-zip.py <staged TwinPort folder> <output.zip>
The program and the licence texts are the staged ones, so both downloads carry the same files.
"""
import json
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile

stage, out = map(Path, sys.argv[1:])
version, = json.loads((stage / "versions.json").read_text(encoding="utf-8-sig")).values()  # {runner hash: VODKA version}
here = Path(__file__).resolve().parent / "remote-client"
files = {"TwinPortClient.exe": stage / "payload" / version / "remote" / "TwinPortClient.exe",
         "LICENSE.txt": stage / "licenses" / "TwinPort-MIT.txt",
         "licenses/GPL-3.0.txt": stage / "licenses" / "GPL-3.0.txt",  # for the bundled FFmpeg (GPL-2.0-or-later)
         "THIRD_PARTY_NOTICES.md": stage / "THIRD_PARTY_NOTICES.md"}
licenses = stage / "licenses" / "remote"
files |= {f"licenses/{p.relative_to(licenses).as_posix()}": p for p in sorted(licenses.rglob("*")) if p.is_file()}
assert len(files) > 20, "licence texts missing"
with ZipFile(out, "x", ZIP_DEFLATED, compresslevel=9) as z:
    # CRLF and a BOM: Notepad and older tools read the accents right.
    text = (here / "README.txt").read_text(encoding="utf-8").replace("\n", "\r\n")
    z.writestr("TwinPortRemoteClient/README.txt", text.encode("utf-8-sig"))
    for name, path in files.items():
        z.write(path, f"TwinPortRemoteClient/{name}")
print(f"{out.name}: {len(files) + 1} files, {out.stat().st_size / 1048576:.1f} MiB")
