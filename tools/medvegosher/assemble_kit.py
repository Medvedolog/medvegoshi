"""Assemble MedveGosher with existing CI firmware artifacts, without builds.

Read-only GitHub Actions API + gh run download. The firmware comes from an
already successful native build job. Never mix firmware/app/metadata from
different runs. The utility itself has no firmware embedded.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from urllib.parse import quote
from urllib.request import Request, urlopen
import zipfile

from tools.medvegosher.core import Bundle, _sha

ES3_NAME = "medvegoshi-es3c28p-native-UNTESTED"
V1_NAME = "medvegoshi-v1-native-UNTESTED"
ES3_JOB = "build-es3c28p"
V1_JOB = "build-native-sh8601"
ES3_BIN = "medvegoshi-es3c28p-FACTORY-UNTESTED.bin"
V1_BIN = "medvegoshi-amoled-v1-experimental.bin"
PACKAGE = "MedveGosher-win64-firmware-kit-UNTESTED.zip"


def check_sha256s(directory):
    root = Path(directory)
    manifest = root / "SHA256SUMS"
    if not manifest.is_file():
        raise ValueError("Artifact has no SHA256SUMS")
    names = []
    for row in manifest.read_text(encoding="utf-8").splitlines():
        digest, sep, name = row.partition("  ")
        if (not sep or len(digest) != 64 or
                any(c not in "0123456789abcdef" for c in digest.lower()) or
                not name or Path(name).name != name or name in names):
            raise ValueError("Invalid artifact SHA256SUMS")
        target = root / name
        if not target.is_file() or _sha(target) != digest.lower():
            raise ValueError("Firmware integrity failure: " + name)
        names.append(name)
    return names


def verify_es3(root, source_sha):
    check_sha256s(root)
    Bundle(root).verify()  # Native image, 16 MiB factory, app index, board ID.
    meta = json.loads((Path(root) / "BUILD-METADATA.json").read_text("utf-8"))
    if meta.get("application_source_sha") != source_sha:
        raise ValueError("ES3 source SHA does not match artifact build run")
    return meta


def verify_v1(root, source_sha):
    names = check_sha256s(root)
    meta = json.loads((Path(root) / "BUILD-METADATA.json").read_text("utf-8"))
    if (meta.get("board") != "Waveshare ESP32-S3-Touch-AMOLED-1.8 V1 ONLY"
            or meta.get("application_source_sha") != source_sha
            or meta.get("installable") is not False
            or meta.get("status") != "BUILT_NOT_HARDWARE_TESTED"
            or V1_BIN not in names
            or "medvegoshi-v1-app-UNTESTED.zip" not in names):
        raise ValueError("Wrong or unverified AMOLED V1 artifact")
    if not (Path(root) / V1_BIN).stat().st_size:
        raise ValueError("Empty V1 firmware")
    with zipfile.ZipFile(Path(root) / "medvegoshi-v1-app-UNTESTED.zip") as app:
        if app.testzip():
            raise ValueError("Corrupt V1 application ZIP")
    return meta


class ArtifactResolver:
    def __init__(self, repo, token, branch):
        if not repo or "/" not in repo or not token:
            raise ValueError("Repository and GITHUB_TOKEN required")
        self.repo, self.token, self.branch = repo, token, branch

    def _api(self, path):
        req = Request(
            "https://api.github.com/repos/" + self.repo + "/" + path,
            headers={
                "Accept": "application/vnd.github+json",
                "Authorization": "Bearer " + self.token,
                "X-GitHub-Api-Version": "2022-11-28",
            },
        )
        with urlopen(req, timeout=30) as reply:
            return json.load(reply)

    def candidates(self, name, pinned=None):
        matching = []
        for page in range(1, 21):
            data = self._api(
                "actions/artifacts?per_page=100&page=%d&name=%s" %
                (page, quote(name)))
            result = data.get("artifacts", [])
            for art in result:
                run = art.get("workflow_run") or {}
                if (art.get("name") != name or art.get("expired")
                        or run.get("head_branch") != self.branch):
                    continue
                if pinned and str(run.get("id")) != str(pinned):
                    continue
                matching.append(art)
            if len(result) < 100:
                break
        matching.sort(key=lambda item: item["created_at"], reverse=True)
        return matching

    def verified_firmware_job(self, run_id, job_name):
        jobs = self._api("actions/runs/%s/jobs?per_page=100" % run_id)
        return any(job.get("name") == job_name and
                   job.get("conclusion") == "success"
                   for job in jobs.get("jobs", []))

    def download_existing(self, run_id, name, destination):
        destination.mkdir(parents=True)
        subprocess.run(
            ["gh", "run", "download", str(run_id), "--repo", self.repo,
             "--name", name, "--dir", str(destination)],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True,
        )

    def acquire(self, name, job, validator, pinned=None):
        """Download latest *valid* matched artifact; never compile firmware."""
        available = self.candidates(name, pinned=pinned)
        if pinned and not available:
            raise RuntimeError("Specified firmware run %s has no available %s" %
                               (pinned, name))
        for art in available:
            run = art["workflow_run"]
            run_id, sha = run["id"], run["head_sha"]
            if not self.verified_firmware_job(run_id, job):
                continue
            with tempfile.TemporaryDirectory(prefix="medvegosher-fw-") as work:
                source = Path(work) / name
                try:
                    self.download_existing(run_id, name, source)
                    validator(source, sha)
                except (OSError, ValueError, RuntimeError,
                        subprocess.CalledProcessError, zipfile.BadZipFile) as exc:
                    print("Rejecting firmware artifact %s from run %s: %s" %
                          (name, run_id, exc))
                    continue
                # Copy into a persistent staging dir for the following packaging.
                dest = Path(tempfile.mkdtemp(prefix="medvegosher-verified-"))
                for item in source.iterdir():
                    if not item.is_file():
                        raise ValueError("Unexpected subdirectory in firmware ZIP")
                    shutil.copy2(item, dest / item.name)
                return {
                    "path": dest, "source_sha": sha, "run_id": run_id,
                    "artifact_id": art["id"], "name": name,
                    "created_at": art["created_at"],
                }
        if pinned:
            raise RuntimeError("No compatible, successfully built firmware "
                               "for run " + str(pinned))
        return None


def assemble(standalone, output, es3=None, v1=None, require_es3=False):
    """Create one kit with explicit provenance and optional old firmware."""
    standalone = Path(standalone)
    output = Path(output)
    if not (standalone / "MedveGosher.exe").is_file():
        raise FileNotFoundError("Standalone MedveGosher.exe not found")
    if not (standalone / "bjorni.ico").is_file():
        raise FileNotFoundError("Bjorni .ico not found")
    if require_es3 and not es3:
        raise RuntimeError("No verified ES3C28P factory artifact: refusing full release")
    output.mkdir(parents=True, exist_ok=True)
    kit = output / "MedveGosher"
    kit.mkdir(parents=True, exist_ok=True)
    for name in ("MedveGosher.exe", "bjorni.ico"):
        shutil.copy2(standalone / name, kit / name)
    manifest = {
        "schema_version": 1,
        "medvegosher": "standalone Windows x64, firmware not embedded in EXE",
        "assembled_at_utc": datetime.now(timezone.utc).isoformat(),
        "firmware": {},
    }
    for kind, asset, target in (
            ("lcdwiki-es3c28p", es3, kit),
            ("waveshare-amoled-18-v1", v1, kit / "firmware" / "amoled-v1")):
        if not asset:
            manifest["firmware"][kind] = {"included": False}
            continue
        target.mkdir(parents=True, exist_ok=True)
        for source in asset["path"].iterdir():
            if source.is_file():
                shutil.copy2(source, target / source.name)
        manifest["firmware"][kind] = {
            "included": True,
            "source_sha": asset["source_sha"],
            "workflow_run_id": asset["run_id"],
            "workflow_artifact_id": asset["artifact_id"],
            "artifact": asset["name"],
            "sha256_verified": True,
            "installable_factory": kind == "lcdwiki-es3c28p",
        }
    (kit / "KIT-MANIFEST.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", "utf-8")
    (kit / "README-KIT.txt").write_text(
        "MedveGosher — самостоятельный Windows x64 прошивальщик.\n"
        "EXE не содержит встроенных прошивок.\n"
        "ES3C28P: factory BIN и парный app ZIP в корне, если доступны.\n"
        "Waveshare AMOLED V1: экспериментальная прошивка и отдельный app ZIP\n"
        "  в firmware/amoled-v1/; это НЕ готовый factory BIN для установки\n"
        "  одной кнопкой. На AMOLED V2 не использовать.\n"
        "Waveshare Touch LCD 1.83: заводской образ пока отсутствует.\n"
        "Можно выбрать сторонний или старый BIN с диска в ручном режиме.\n"
        "Точные SHA256 и SHA исходных прошивок записаны в KIT-MANIFEST.json.\n"
        "Аппаратная проверка не выполнена. Статус: UNTESTED.\n", "utf-8")
    archive = Path(shutil.make_archive(
        str(output / PACKAGE.removesuffix(".zip")), "zip", kit.parent, kit.name))
    checksum = _sha(archive)
    (output / (PACKAGE + ".sha256")).write_text(
        checksum + "  " + PACKAGE + "\n", encoding="ascii")
    print("KIT:", archive, "SHA256:", checksum)
    print("Sources:", json.dumps(manifest["firmware"], ensure_ascii=False))
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--standalone", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--es3-run-id", default="")
    parser.add_argument("--v1-run-id", default="")
    parser.add_argument("--require-es3", action="store_true")
    args = parser.parse_args()
    res = ArtifactResolver(
        os.environ["GITHUB_REPOSITORY"],
        os.environ["GH_TOKEN"],
        "feature/russian-game-ui",
    )
    es3 = res.acquire(ES3_NAME, ES3_JOB, verify_es3,
                      pinned=args.es3_run_id or None)
    v1 = res.acquire(V1_NAME, V1_JOB, verify_v1,
                     pinned=args.v1_run_id or None)
    try:
        assemble(args.standalone, args.output, es3, v1,
                 require_es3=args.require_es3)
    finally:
        for asset in (es3, v1):
            if asset is not None:
                shutil.rmtree(asset["path"], ignore_errors=True)


if __name__ == "__main__":
    main()
