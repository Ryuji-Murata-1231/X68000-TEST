from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import release


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.output = self.root / "output"
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        for directory, executable, _, magic in release.PACKAGES:
            folder = self.root / directory
            folder.mkdir()
            (folder / executable).write_bytes(magic + b"test binary\x00")
            (folder / "README.md").write_bytes("# 操作説明\r\n日本語の説明\r\n".encode())
        subprocess.run(["git", "add", "."], cwd=self.root, check=True)
        subprocess.run(["git", "-c", "user.name=Release test", "-c", "user.email=test@example.invalid",
                        "-c", "commit.gpgsign=false", "commit", "-qm", "fixture"], cwd=self.root, check=True)
        subprocess.run(["git", "tag", "v1.2.3"], cwd=self.root, check=True)

    def test_tag_snapshot_zip_contents_and_reproducibility(self):
        original = (self.root / "mandel" / "mandel.x").read_bytes()
        (self.root / "mandel" / "mandel.x").write_bytes(b"dirty working copy")
        commit, assets = release.package(self.root, "v1.2.3", self.output)
        first = {path.name: path.read_bytes() for path in assets}
        self.assertEqual((self.output / "mandel.x").read_bytes(), original)
        with zipfile.ZipFile(self.output / "mandel-x68000.zip") as archive:
            self.assertEqual(archive.namelist(), ["mandel.x", "README.md"])
            self.assertEqual(archive.read("mandel.x"), original)
            self.assertIn("日本語".encode(), archive.read("README.md"))
        _, again = release.package(self.root, "v1.2.3", self.output)
        self.assertEqual(first, {path.name: path.read_bytes() for path in again})
        self.assertEqual(len(commit), 40)
        with zipfile.ZipFile(self.output / "pcgbench-x68000.zip") as archive:
            self.assertEqual(archive.namelist(), ["pcgbench.x", "README.md"])
            self.assertEqual(archive.read("pcgbench.x"),
                             release.git_bytes(self.root, "show", "v1.2.3:pcgbench/pcgbench.x"))
        self.assertEqual(len((self.output / "release-SHA256SUMS.txt").read_text().splitlines()), 6)

    def test_historical_tag_without_pcg_keeps_original_packages(self):
        subprocess.run(["git", "rm", "-qr", "pcgbench"], cwd=self.root, check=True)
        subprocess.run(["git", "-c", "user.name=Release test", "-c", "user.email=test@example.invalid",
                        "-c", "commit.gpgsign=false", "commit", "-qm", "historical fixture"],
                       cwd=self.root, check=True)
        subprocess.run(["git", "tag", "v1.2.4"], cwd=self.root, check=True)
        _, assets = release.package(self.root, "v1.2.4", self.output)
        self.assertEqual(len(assets), 5)
        self.assertNotIn("pcgbench-x68000.zip", [p.name for p in assets])

    def test_reject_invalid_or_missing_tag_before_writing(self):
        for tag in ("main", "../v1.2.3", "v1.2.3;echo", "v9.9.9"):
            with self.subTest(tag=tag), self.assertRaises((ValueError, RuntimeError)):
                release.package(self.root, tag, self.output)
        self.assertFalse(self.output.exists())

    def test_existing_different_asset_stops_all_uploads(self):
        commit, assets = release.package(self.root, "v1.2.3", self.output)
        existing = {"draft": False, "assets": [{"name": assets[-1].name, "digest": "sha256:wrong"}]}
        with patch.object(release, "verify_remote_tag"), patch.object(release, "api", return_value=existing), \
                patch.object(release, "run") as command:
            with self.assertRaisesRegex(ValueError, "Existing asset differs"):
                release.publish("owner/repo", "v1.2.3", commit, assets, self.output)
            command.assert_not_called()

    def test_existing_matching_assets_are_skipped_and_missing_are_uploaded(self):
        commit, assets = release.package(self.root, "v1.2.3", self.output)
        items = [{"name": path.name, "digest": "sha256:" + release.digest(path.read_bytes()),
                  "state": "uploaded", "size": path.stat().st_size} for path in assets]
        existing = {"draft": False, "assets": items[:1]}
        final = {"assets": items, "html_url": "https://example.invalid/release"}
        with patch.object(release, "verify_remote_tag"), patch.object(release, "api", side_effect=[existing, final]), \
                patch.object(release, "run") as command:
            release.publish("owner/repo", "v1.2.3", commit, assets, self.output)
            args = command.call_args.args[0]
            self.assertNotIn(str(assets[0]), args)
            self.assertIn(str(assets[1]), args)
            self.assertNotIn("--clobber", args)

    def test_new_release_uploads_all_assets_and_verifies_tag(self):
        commit, assets = release.package(self.root, "v1.2.3", self.output)
        final = {"assets": [{"name": path.name, "digest": "sha256:" + release.digest(path.read_bytes()),
                             "state": "uploaded", "size": path.stat().st_size} for path in assets],
                 "html_url": "https://example.invalid/release"}
        with patch.object(release, "verify_remote_tag"), patch.object(release, "api", side_effect=[None, final]), \
                patch.object(release, "run") as command:
            release.publish("owner/repo", "v1.2.3", commit, assets, self.output)
            args = command.call_args.args[0]
            self.assertIn("create", args)
            self.assertIn("--verify-tag", args)
            for path in assets:
                self.assertIn(str(path), args)


if __name__ == "__main__":
    unittest.main()
