"""Write the complete corresponding source ZIP of a TwinPort release (see docs/BUILD.md).

Usage: python -I package/archive-sources.py <work> <output.zip>
<work> holds the prepared checkouts the release was built from: vodka-081/
(VODKA 0.8.1), deps/<name>/ and vendor/. The TwinPort files come from this
repository's HEAD, so commit first.
"""

import argparse
from pathlib import Path
import subprocess
import tomllib
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
CORES = ("vodka-081",)
CPP_DEPENDENCIES = ("scripthook-vi", "minhook", "imgui", "zycore", "zydis")
# Game data or prebuilt binaries never belong in a source archive.
FORBIDDEN = {".rpf", ".xvc", ".msixvc", ".asi", ".exe", ".dll", ".pdb", ".zip"}


def git_files(directory, *args):
    out = subprocess.check_output(["git", "-C", str(directory), "ls-files", "-z", *args])
    return [name for name in out.decode().split("\0") if name]


def add(archive, path, name):
    if path.suffix.casefold() in FORBIDDEN:
        raise ValueError(f"Unexpected file {name}")
    archive.write(path, name)


def add_checkout(archive, directory, prefix, skip=()):
    for name in git_files(directory, "--cached", "--others", "--exclude-standard"):
        if name.startswith(skip) or name == ".cargo/config.toml":
            continue
        path = directory / name
        if path.is_file():
            add(archive, path, f"{prefix}/{name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    work = args.work.resolve(strict=True)
    if subprocess.check_output(["git", "-C", str(ROOT), "status", "--porcelain"]).strip():
        raise SystemExit("Commit TwinPort first: the archive takes its files from HEAD.")
    # Offline builds need every locked crate; a missing folder would only show up on the reader's PC.
    missing = [f"{p['name']}-{p['version']}" for core in CORES
               for p in tomllib.loads((work / core / "Cargo.lock").read_text(encoding="utf-8"))["package"]
               if "source" in p and not (work / "vendor" / f"{p['name']}-{p['version']}" / "Cargo.toml").is_file()]
    if missing:
        raise SystemExit(f"Missing from vendor/: {missing}")
    top = args.output.stem
    with ZipFile(args.output, "x", ZIP_DEFLATED, compresslevel=6) as archive:
        for name in git_files(ROOT):
            if not name.startswith("kit/build/"):
                archive.writestr(f"{top}/{name}", subprocess.check_output(
                    ["git", "-C", str(ROOT), "show", f"HEAD:{name}"]))
        for core in CORES:
            config = (work / core / ".cargo/config.toml").read_text(encoding="utf-8")
            config += ('\n[source.crates-io]\nreplace-with = "vendored-sources"\n'
                       '\n[source.vendored-sources]\ndirectory = "../vendor"\n')
            add_checkout(archive, work / core, f"{top}/{core}", skip=(".github/",))
            archive.writestr(f"{top}/{core}/.cargo/config.toml", config)
        for name in CPP_DEPENDENCIES:
            add_checkout(archive, work / "deps" / name, f"{top}/deps/{name}")
        for path in sorted((work / "vendor").rglob("*")):
            if path.is_file():
                archive.write(path, f"{top}/vendor/{path.relative_to(work / 'vendor').as_posix()}")
    with ZipFile(args.output) as archive:
        names = archive.namelist()
        if archive.testzip() is not None or len(names) != len(set(names)):
            raise ValueError("Invalid archive or duplicate names")
    print(f"{args.output.name}: {len(names)} files, {args.output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
