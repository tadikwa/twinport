"""Check a TwinPort win64 ZIP before release: every payload file it ships must match its
payload\\<version>\\hashes.json, or play.ps1 refuses to start (the 0.5.0 bug).

Usage: python -I tools/check-package.py TwinPort-X.Y.Z-win64.zip
"""
import hashlib
import json
import sys
import zipfile

# Listed in hashes.json but copied from the user's VODKA on first Play by app\common.ps1, never shipped.
FETCHED = ("shader-replace/",)
NOT_HASHED = {"hashes.json", "game-build.json"}


def check(path):
    errors = []
    with zipfile.ZipFile(path) as archive:
        names = [n for n in archive.namelist() if not n.endswith("/")]
        manifests = [n for n in names if n.count("/") == 3 and n.endswith("/hashes.json")
                     and n.split("/")[1] == "payload"]
        if not manifests:
            errors.append("no payload/<version>/hashes.json")
        for manifest in manifests:
            prefix = manifest[: -len("hashes.json")]
            expected = json.loads(archive.read(manifest).decode("ascii"))
            shipped = {n[len(prefix):] for n in names if n.startswith(prefix)} - NOT_HASHED
            for name in sorted(shipped):
                digest = hashlib.sha256(archive.read(prefix + name)).hexdigest().upper()
                if name not in expected:
                    errors.append(f"{prefix}{name}: shipped but not in hashes.json")
                elif expected[name].upper() != digest:
                    errors.append(f"{prefix}{name}: {digest[:12]} != hashes.json {expected[name][:12]}")
            for name in sorted(set(expected) - shipped):
                if not name.startswith(FETCHED):
                    errors.append(f"{prefix}{name}: in hashes.json but not shipped")
    return errors


if __name__ == "__main__":
    problems = check(sys.argv[1])
    for problem in problems:
        print("FAIL", problem)
    print("OK" if not problems else f"{len(problems)} problem(s)")
    sys.exit(1 if problems else 0)
