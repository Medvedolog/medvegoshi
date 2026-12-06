#!/usr/bin/env python3
"""Offline, safe-by-default file-level VFS migration bundle.

The input must be a DIRECTORY already exported from legacy MicroPython.
This tool does not parse a raw FAT partition, flash an ESP32 or modify a
partition table. Package ZIP includes a canonical JSON manifest with SHA256
and every explicit directory/file entry; all paths are UTF-8 POSIX relative.

Commands:
  pack SOURCE_DIR OUT.zip
  verify OUT.zip
  restore OUT.zip EMPTY_DEST_DIR

Restore verifies the entire archive and writes into a *new* staging directory
before atomically publishing it under the requested absent destination.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import stat
import sys
import tempfile
import zipfile

VERSION = 1
MAX_FILES = 100000
MAX_BYTES = 14 * 1024 * 1024
MANIFEST = "manifest.json"
PREFIX = "data/"

def digest(data):
    return hashlib.sha256(data).hexdigest()

def validate_rel(path):
    if not isinstance(path, str) or not path or "\\" in path or "\x00" in path:
        raise ValueError(f"invalid relative path: {path!r}")
    p = PurePosixPath(path)
    if p.is_absolute() or path.startswith("/") or "//" in path or any(
        item in ("", ".", "..") for item in path.split("/")
    ) or str(p) != path:
        raise ValueError(f"unsafe relative path: {path!r}")
    return path

def scan_source(root):
    if not root.is_dir() or root.is_symlink():
        raise ValueError("source must be an ordinary directory")
    entries = []
    total = 0
    def walk(directory, relative):
        nonlocal total
        for item in sorted(directory.iterdir(), key=lambda p:p.name):
            name = relative + item.name
            validate_rel(name)
            mode = item.lstat().st_mode
            if stat.S_ISLNK(mode):
                raise ValueError(f"symlink prohibited: {name}")
            if stat.S_ISDIR(mode):
                entries.append({"path":name,"type":"dir"})
                walk(item, name + "/")
            elif stat.S_ISREG(mode):
                data = item.read_bytes()
                total += len(data)
                if total > MAX_BYTES:
                    raise ValueError("source exceeds legacy 14-MiB VFS bound")
                entries.append({"path":name,"type":"file","size":len(data),
                                "sha256":digest(data)})
            else:
                raise ValueError(f"non-regular source entry: {name}")
            if len(entries) > MAX_FILES:
                raise ValueError("too many source entries")
    walk(root, "")
    return entries, total

def make_manifest(entries, total):
    return {"format":"medve-vfs-files", "version":VERSION,
            "entries":entries, "total_bytes":total}

def manifest_bytes(manifest):
    return (json.dumps(manifest,ensure_ascii=False,sort_keys=True,
                       separators=(",",":"))+"\n").encode("utf-8")

def pack(source, archive):
    if archive.exists():
        raise ValueError("refusing to overwrite existing archive")
    entries, total = scan_source(source)
    manifest = make_manifest(entries,total)
    archive.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp = tempfile.mkstemp(prefix=".medve-vfs-",suffix=".zip",
                              dir=archive.parent)
    os.close(fd)
    try:
        with zipfile.ZipFile(tmp,"w",compression=zipfile.ZIP_DEFLATED,
                             compresslevel=6,allowZip64=False) as z:
            z.writestr(MANIFEST,manifest_bytes(manifest))
            for entry in entries:
                if entry["type"]=="file":
                    z.write(source.joinpath(*entry["path"].split("/")),
                            PREFIX+entry["path"])
        verify(Path(tmp))
        os.replace(tmp,archive)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)
    return manifest

def verify(archive):
    if archive.is_symlink() or not archive.is_file():
        raise ValueError("archive must be an ordinary file")
    with zipfile.ZipFile(archive) as z:
        infos = z.infolist()
        names = [i.filename for i in infos]
        if len(set(names)) != len(names):
            raise ValueError("duplicate archive entries")
        if not infos or names[0] != MANIFEST:
            raise ValueError("missing first manifest")
        if infos[0].file_size > 16 * 1024 * 1024:
            raise ValueError("manifest too large")
        m = json.loads(z.read(MANIFEST))
        if (not isinstance(m,dict) or m.get("format") != "medve-vfs-files"
            or m.get("version") != VERSION or not isinstance(m.get("entries"),list)
            or not isinstance(m.get("total_bytes"),int)):
            raise ValueError("bad manifest/version")
        entries = m["entries"]
        if len(entries) > MAX_FILES: raise ValueError("too many entries")
        expected = {MANIFEST}
        observed = set()
        total = 0
        for entry in entries:
            if not isinstance(entry,dict):
                raise ValueError("bad entry")
            path = validate_rel(entry.get("path"))
            if path in observed: raise ValueError("duplicate logical path")
            observed.add(path)
            typ = entry.get("type")
            if typ == "dir":
                if set(entry) != {"path","type"}:
                    raise ValueError("invalid directory entry")
            elif typ == "file":
                if set(entry) != {"path","type","size","sha256"}:
                    raise ValueError("invalid file entry")
                size, sha = entry["size"],entry["sha256"]
                if (type(size) is not int or size < 0 or size > MAX_BYTES
                    or not isinstance(sha,str) or len(sha)!=64
                    or any(c not in "0123456789abcdef" for c in sha)):
                    raise ValueError("invalid size/checksum")
                member = PREFIX+path
                expected.add(member)
                info = z.getinfo(member)
                if info.is_dir() or info.file_size != size:
                    raise ValueError("file length mismatch")
                # Streaming verification caps decompressed payload.
                h=hashlib.sha256()
                count=0
                with z.open(info) as inp:
                    while True:
                        block=inp.read(65536)
                        if not block: break
                        h.update(block)
                        count+=len(block)
                        if count>size or count>MAX_BYTES:
                            raise ValueError("decompression size exceeded")
                if count!=size or h.hexdigest()!=sha:
                    raise ValueError(f"sha256 mismatch: {path}")
                total+=size
                if total>MAX_BYTES: raise ValueError("total length exceeded")
            else:
                raise ValueError("invalid entry type")
            # File cannot be parent of another entry.
        if total!=m["total_bytes"]:
            raise ValueError("manifest total mismatch")
        if set(names)!=expected:
            raise ValueError("unlisted or missing archive members")
        for info in infos:
            kind = (info.external_attr >> 16) & 0o170000
            if kind not in (0, stat.S_IFREG):
                raise ValueError("nonregular archive member")
        types = {e["path"]:e["type"] for e in entries}
        for path in observed:
            if any(types.get(str(parent)) == "file"
                   for parent in PurePosixPath(path).parents):
                raise ValueError("file used as directory")
        if z.read(MANIFEST)!=manifest_bytes(m):
            raise ValueError("noncanonical manifest")
        return m

def restore(archive,dest):
    manifest=verify(archive)
    if dest.exists() or dest.is_symlink():
        raise ValueError("destination must not exist; refuse overwrite")
    if not dest.parent.is_dir():
        raise ValueError("destination parent directory must exist")
    with tempfile.TemporaryDirectory(prefix=".medve-restore-",dir=dest.parent) as tmp:
        stage=Path(tmp)/"data"
        stage.mkdir()
        with zipfile.ZipFile(archive) as z:
            for entry in manifest["entries"]:
                target=stage.joinpath(*entry["path"].split("/"))
                if entry["type"]=="dir":
                    target.mkdir(parents=True,exist_ok=True)
                else:
                    target.parent.mkdir(parents=True,exist_ok=True)
                    with z.open(PREFIX+entry["path"]) as inp, target.open("xb") as out:
                        while True:
                            chunk=inp.read(65536)
                            if not chunk: break
                            out.write(chunk)
        actual,_=scan_source(stage)
        if actual!=manifest["entries"]:
            raise ValueError("post-restore directory verification failed")
        os.rename(stage,dest)
    return manifest

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest="cmd",required=True)
    p=sub.add_parser("pack");p.add_argument("source",type=Path);p.add_argument("archive",type=Path)
    p=sub.add_parser("verify");p.add_argument("archive",type=Path)
    p=sub.add_parser("restore");p.add_argument("archive",type=Path);p.add_argument("destination",type=Path)
    args=parser.parse_args()
    if args.cmd=="pack": m=pack(args.source,args.archive)
    elif args.cmd=="restore": m=restore(args.archive,args.destination)
    else: m=verify(args.archive)
    print(json.dumps({"command":args.cmd,"entries":len(m["entries"]),
                       "total_bytes":m["total_bytes"],"verified":True,
                       "flash_modified":False},sort_keys=True))

if __name__=="__main__":
    try: main()
    except (OSError,ValueError,zipfile.BadZipFile,KeyError,UnicodeError) as e:
        print(f"VFS BUNDLE REJECTED: {e}",file=sys.stderr)
        sys.exit(1)
