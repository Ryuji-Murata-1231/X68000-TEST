#!/usr/bin/env python3
"""Package committed binaries/READMEs from a version tag; optionally publish."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import zipfile

TAG_PATTERN = r"v[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*)?"
PACKAGES = (
    ("mandel", "mandel.x", "mandel-x68000.zip", b"HU"),
    ("mandel-win11", "mandel-win11.exe", "mandel-win11-x64.zip", b"MZ"),
    ("pcgbench", "pcgbench.x", "pcgbench-x68000.zip", b"HU"),
)


def run(command, cwd=None, check=True):
    result = subprocess.run(command, cwd=cwd, capture_output=True)
    if check and result.returncode:
        raise RuntimeError(result.stderr.decode("utf-8", errors="replace").strip())
    return result


def git_bytes(root, *arguments):
    return run(["git", *arguments], cwd=root).stdout


def digest(data):
    return hashlib.sha256(data).hexdigest()


def package(root, tag, output):
    if not re.fullmatch(TAG_PATTERN, tag):
        raise ValueError("Tag must be vMAJOR.MINOR.PATCH (optionally -prerelease).")
    commit = git_bytes(root, "rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}").decode().strip()
    # Read Git objects, never dirty files or unrelated files from the checkout.
    contents = []
    for directory, executable, zip_name, magic in PACKAGES:
        # Historical tags predate PCGBENCH. A present directory must be complete.
        if directory == "pcgbench" and not git_bytes(
                root, "ls-tree", "-d", "--name-only", commit, "--", directory).strip():
            continue
        binary = git_bytes(root, "show", f"{commit}:{directory}/{executable}")
        readme = git_bytes(root, "show", f"{commit}:{directory}/README.md")
        if not binary.startswith(magic) or not readme.decode("utf-8-sig").strip():
            raise ValueError(f"Invalid executable or empty README: {directory}")
        contents.append((executable, zip_name, binary, readme))
    output.mkdir(parents=True, exist_ok=True)
    assets = []
    for executable, zip_name, binary, readme in contents:
        binary_path = output / executable
        binary_path.write_bytes(binary)
        zip_path = output / zip_name
        with zipfile.ZipFile(zip_path, "w") as archive:
            for name, data in ((executable, binary), ("README.md", readme)):
                info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                archive.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        with zipfile.ZipFile(zip_path) as archive:
            if archive.namelist() != [executable, "README.md"] or archive.testzip():
                raise RuntimeError(f"Invalid ZIP contents: {zip_name}")
            if archive.read(executable) != binary or archive.read("README.md") != readme:
                raise RuntimeError(f"ZIP round-trip mismatch: {zip_name}")
        assets.extend((binary_path, zip_path))
    checksum = output / "release-SHA256SUMS.txt"
    checksum.write_text("".join(f"{digest(path.read_bytes())}  {path.name}\n" for path in assets),
                        encoding="utf-8", newline="\n")
    assets.append(checksum)
    return commit, assets


def api(endpoint, allow_missing=False):
    result = run(["gh", "api", endpoint], check=False)
    if result.returncode:
        error = result.stderr.decode("utf-8", errors="replace")
        if allow_missing and "HTTP 404" in error:
            return None
        raise RuntimeError(error.strip())
    return json.loads(result.stdout)


def verify_remote_tag(repository, tag, commit):
    obj = api(f"repos/{repository}/git/ref/tags/{tag}")["object"]
    for _ in range(10):
        if obj["type"] != "tag":
            break
        obj = api(f"repos/{repository}/git/tags/{obj['sha']}")["object"]
    if obj["type"] != "commit" or obj["sha"] != commit:
        raise ValueError("Remote tag does not match the packaged commit.")


def publish(repository, tag, commit, assets, output):
    if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
        raise ValueError("Repository must be OWNER/NAME.")
    verify_remote_tag(repository, tag, commit)
    existing = api(f"repos/{repository}/releases/tags/{tag}", allow_missing=True)
    if existing is not None:
        if existing["draft"]:
            raise ValueError("An existing draft needs to be reviewed/published separately.")
        uploaded = {item["name"]: item for item in existing["assets"]}
        missing = []
        # Check all collisions before uploading anything. Never clobber assets.
        for path in assets:
            item = uploaded.get(path.name)
            if item is None:
                missing.append(path)
                continue
            expected = "sha256:" + digest(path.read_bytes())
            actual = item.get("digest")
            if not actual:
                data = run(["gh", "api", f"repos/{repository}/releases/assets/{item['id']}",
                            "-H", "Accept: application/octet-stream"]).stdout
                actual = "sha256:" + digest(data)
            if actual != expected:
                raise ValueError(f"Existing asset differs: {path.name}; use a new version tag.")
        if missing:
            run(["gh", "release", "upload", tag, *map(str, missing), "--repo", repository])
        print(f"Existing release verified; added {len(missing)} asset(s).")
    else:
        notes = output / "release-notes.md"
        base = f"https://github.com/{repository}"
        has_pcg = any(path.name == "pcgbench-x68000.zip" for path in assets)
        title = "Mandelbrot / PCG transfer benchmark" if has_pcg else "Mandelbrot"
        pcg_notes = (
            "\n## PCG転送ベンチマーク\n\n"
            "同期なしDISP=1／VBLANK内DISP=1／VBLANK内で転送中だけDISP=0の3条件を比較します。\n"
            "MC68000・Newlib対応。転送量・回数の指定、CSV保存、ESC中断、終了時の画面復元に対応。\n"
            "XM6で測定・中断・復元を確認済みです。実機の速度差は実機で測定してください。\n"
            f"[操作方法・測定条件]({base}/blob/{tag}/pcgbench/README.md)\n\n"
        ) if has_pcg else ""
        notes.write_text(
            f"# {title} {tag}\n\n"
            "X68000版とWindows 11 x64版の実行ファイル・READMEを配布します。\n\n"
            "| ファイル | 内容・起動方法 |\n|---|---|\n"
            "| mandel-x68000.zip | mandel.x + README.md。展開後、Human68kで mandel を実行。 |\n"
            "| mandel-win11-x64.zip | mandel-win11.exe + README.md。展開後、exeをダブルクリック。 |\n"
            + ("| pcgbench-x68000.zip | pcgbench.x + README.md。展開後、Human68kで PCGBENCH を実行。 |\n"
               if has_pcg else "") +
            "| mandel.x / mandel-win11.exe | 各版の実行ファイル単体。 |\n"
            + ("| pcgbench.x | PCG転送ベンチマークの実行ファイル単体。 |\n" if has_pcg else "") +
            f"| release-SHA256SUMS.txt | 配布ファイル{len(assets) - 1}本のSHA-256一覧。 |\n\n"
            + pcg_notes +
            f"[操作説明と検証状況]({base}/blob/{tag}/README.md)\n\n"
            f"対象コミット: {commit}\n", encoding="utf-8", newline="\n")
        command = ["gh", "release", "create", tag, *map(str, assets), "--repo", repository,
                   "--verify-tag", "--target", commit, "--title", f"{tag} - X68000 / Windows 11 {title}",
                   "--notes-file", str(notes)]
        command.extend(["--prerelease", "--latest=false"] if "-" in tag else ["--latest"])
        run(command)
    # Verify the published metadata too, including uploads to existing releases.
    final = api(f"repos/{repository}/releases/tags/{tag}")
    uploaded = {item["name"]: item for item in final["assets"]}
    for path in assets:
        item = uploaded.get(path.name)
        if item is None or item["state"] != "uploaded" or item["size"] != path.stat().st_size:
            raise RuntimeError(f"Release asset verification failed: {path.name}")
        if item.get("digest") and item["digest"] != "sha256:" + digest(path.read_bytes()):
            raise RuntimeError(f"Release digest mismatch: {path.name}")
    print(final["html_url"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--output", type=Path, default=Path("dist"))
    parser.add_argument("--repository", default=os.environ.get("GITHUB_REPOSITORY",
                                                              "Ryuji-Murata-1231/X68000-TEST"))
    parser.add_argument("--publish", action="store_true", help="Upload/publish; omitted = package only")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    commit, assets = package(root, args.tag, args.output.resolve())
    print(f"Packaged {args.tag} at {commit}")
    for path in assets:
        print(f"{path.name}: {path.stat().st_size} bytes, SHA256 {digest(path.read_bytes())}")
    if args.publish:
        publish(args.repository, args.tag, commit, assets, args.output.resolve())


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, OSError, UnicodeError, zipfile.BadZipFile) as error:
        print(f"Release failed: {error}", file=sys.stderr)
        sys.exit(1)
