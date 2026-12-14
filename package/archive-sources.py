"""Archive prepared public sources and build scripts for the bundled binaries."""

import argparse
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
DOCUMENTS = (
    "README.md", "PROGRESS.md", "TECHNIQUE.md", "TESTS.md", "CHANGELOG.md",
    "BUILD.md", "LICENSE", "THIRD_PARTY_NOTICES.md",
)
DIRECTORIES = ("package", "patches", "integration", "licenses")
CPP_DEPENDENCIES = ("scripthook-vi", "minhook", "imgui", "zycore", "zydis")


def archive_tree(archive, directory, prefix):
    for path in sorted(directory.rglob("*")):
        if path.is_file():
            archive.write(path, f"{prefix}/{path.relative_to(directory).as_posix()}")


def archive_checkout(archive, directory, prefix):
    paths = subprocess.check_output(
        ["git", "-C", str(directory), "ls-files", "-z", "--cached",
         "--others", "--exclude-standard"],
    ).decode().split("\0")
    for name in paths:
        if not name or (prefix == "vodka" and name == ".cargo/config.toml"):
            continue
        path = directory / name
        if path.is_file():
            if path.suffix.casefold() in {".rpf", ".xvc", ".msixvc", ".asi"}:
                raise ValueError(f"Unexpected payload {prefix}/{name}")
            archive.write(path, f"{prefix}/{name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, help="directory with prepared checkouts and vendor")
    parser.add_argument("output", type=Path, help="new source ZIP")
    args = parser.parse_args()
    work = args.work.resolve(strict=True)
    vodka = work / "vodka"
    cargo_config = (vodka / ".cargo/config.toml").read_text(encoding="utf-8")
    cargo_config += '\n[source.crates-io]\nreplace-with = "vendored-sources"\n'
    cargo_config += '\n[source.vendored-sources]\ndirectory = "../vendor"\n'
    with ZipFile(args.output, "x", ZIP_DEFLATED, compresslevel=5) as archive:
        for name in DOCUMENTS:
            archive.write(ROOT / name, name)
        for name in DIRECTORIES:
            archive_tree(archive, ROOT / name, name)
        archive_checkout(archive, vodka, "vodka")
        for name in CPP_DEPENDENCIES:
            archive_checkout(archive, work / "deps" / name, f"deps/{name}")
        archive.writestr("vodka/.cargo/config.toml", cargo_config)
        archive_tree(archive, work / "vendor", "vendor")
    with ZipFile(args.output) as archive:
        names = archive.namelist()
        if archive.testzip() is not None or len(names) != len(set(names)):
            raise ValueError("Invalid archive or duplicate names")
        print(f"{args.output.name}: {len(names)} files, {args.output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
