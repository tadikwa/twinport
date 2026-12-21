"""Build package/gamecontrollerdb.txt from SDL_GameControllerDB (zlib licence, see THIRD_PARTY_NOTICES.md).

Keeps the Windows lines only and drops the ids TwinPort must leave as they are:
Xbox (045E) and Steam virtual pads (28DE), read through XInput, and Sony (054C), read by the runner's own HID reader.
Nothing is downloaded at game start: SDL reads this file through SDL_GAMECONTROLLERCONFIG_FILE.
Usage: python -I tools/make-gamecontrollerdb.py <upstream gamecontrollerdb.txt> <commit> [out]
       python -I tools/make-gamecontrollerdb.py --self-test
"""
import pathlib
import re
import sys

KEEP_OUT = {"045e", "054c", "28de"}  # vendor ids, as SDL's GUIDs store them (little endian: 5e04 -> 045e)
GUID = re.compile(r"^([0-9a-f]{32}),")


def vendor(guid):
    return guid[10:12] + guid[8:10]


def keep(line):
    m = GUID.match(line)
    if not m or "platform:Windows," not in line:
        return False
    return vendor(m.group(1)) not in KEEP_OUT


def build(text, commit):
    lines = [x.strip() for x in text.splitlines()]
    kept = list(dict.fromkeys(x for x in lines if keep(x)))  # upstream order: for one GUID, SDL keeps the last line
    head = [
        "# SDL_GameControllerDB, https://github.com/mdqinc/SDL_GameControllerDB, commit " + commit,
        "# zlib licence (licenses/SDL_GameControllerDB-zlib.txt). Windows lines only, without Xbox (045E),",
        "# Sony (054C) and Steam (28DE) ids. Made by tools/make-gamecontrollerdb.py; do not edit by hand.",
    ]
    return "\n".join(head + kept) + "\n", len(kept)


def self_test():
    sample = "\n".join([
        "# comment",
        "xinput,XInput Controller,a:b0,platform:Windows,",
        "03000000c82d00001630000000000000,8BitDo Ultimate C,a:b0,platform:Windows,",
        "030000005e0400008e02000000000000,Xbox 360 Controller,a:b0,platform:Windows,",
        "030000004c050000cc09000000000000,PS4 Controller,a:b0,platform:Windows,",
        "03000000de2800000112000000000000,Steam Controller,a:b0,platform:Windows,",
        "030000007e0500000920000000000000,Nintendo Switch Pro Controller,a:b0,platform:Windows,",
        "03000000c82d00001630000000000000,8BitDo Ultimate C,a:b0,platform:Linux,",
    ])
    out, n = build(sample, "test")
    assert n == 2, out
    assert "8BitDo Ultimate C,a:b0,platform:Windows," in out and "Nintendo Switch Pro" in out, out
    body = "\n".join(x for x in out.splitlines() if not x.startswith("#"))
    assert "Xbox" not in body and "PS4" not in body and "Steam Controller" not in body and "xinput," not in body, out
    print("self-test OK")


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src, commit = pathlib.Path(sys.argv[1]), sys.argv[2]
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        sys.exit("commit: 40 hex digits")
    out = pathlib.Path(sys.argv[3]) if len(sys.argv) == 4 else pathlib.Path(__file__).resolve().parent.parent / "package" / "gamecontrollerdb.txt"
    text, n = build(src.read_text(encoding="utf-8"), commit)
    out.write_bytes(text.encode("ascii"))  # ASCII: a non-ASCII name upstream fails here rather than in SDL
    print(f"{n} mappings -> {out}")


if __name__ == "__main__":
    main()
