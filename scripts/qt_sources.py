"""Collect Qt 6.8.3 notices and the matching unmodified source archives."""
import hashlib
import json
import posixpath
import shutil
import tarfile
import urllib.request
import zipfile
from pathlib import Path

VERSION = "6.8.3"
ARCHIVES = {
    "qtbase": "56001b905601bb9023d399f3ba780d7fa940f3e4861e496a7c490331f49e0b80",
    "qtdeclarative": "1f03a2b8f5588b4face7da87926e9b2c1372b3a32157c52df07a75067a9db1af",
    "qtsvg": "35eb516460f00f264eb504baa253432384351cf23fb9980a5857190e8deef438",
}


def sha256(path: Path):
    with path.open("rb") as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        return digest.hexdigest()


def qt_sources(cache, output, licenses):
    cache.mkdir(parents=True, exist_ok=True)
    licenses.mkdir(parents=True)
    bundle = output / f"Qt-{VERSION}-sources.zip"
    notices = [f"Qt {VERSION} third-party notices\n"
               "The following notices cover the source modules, including optional components."]
    with zipfile.ZipFile(bundle, "w") as archive:
        for module, digest in ARCHIVES.items():
            source = cache / f"{module}-everywhere-src-{VERSION}.tar.xz"
            if not source.exists():
                url = f"https://download.qt.io/archive/qt/6.8/{VERSION}/submodules/{source.name}"
                with urllib.request.urlopen(url, timeout=120) as response, source.open("wb") as dest:
                    shutil.copyfileobj(response, dest)
            if sha256(source) != digest:
                raise ValueError(f"Unexpected source checksum for {source}")
            archive.write(source, source.name)
            # Read notices as data only. Never unpack arbitrary archive paths.
            with tarfile.open(source, "r:xz") as tar:
                entries = {}
                for member in tar:
                    if not member.isfile():
                        continue
                    path = member.name.partition("/")[2]
                    if path.startswith("LICENSES/") or path.endswith("qt_attribution.json") or any(
                        key in path.lower().split("/")[-1] for key in ("licen", "copying", "copyright")
                    ):
                        entries[path] = tar.extractfile(member).read()
                for path, contents in sorted(entries.items()):
                    if path.startswith("LICENSES/"):
                        (licenses / Path(path).name).write_bytes(contents)
                    if not (path.startswith("src/") and path.endswith("/qt_attribution.json")):
                        continue
                    # Some upstream descriptions contain literal newlines.
                    records = json.loads(contents, strict=False)
                    for record in records if isinstance(records, list) else [records]:
                        notices.append(f"\n---- {module} / {record['Name']} ----")
                        for field in ("Copyright", "License"):
                            lines = record.get(field, "")
                            notices.extend(lines if isinstance(lines, list) else [lines])
                        files = record.get("LicenseFiles", [])
                        if record.get("LicenseFile"):
                            files = [record["LicenseFile"]]
                        for file in files:
                            key = posixpath.normpath(posixpath.join(posixpath.dirname(path), file))
                            notices.append(entries[key].decode("utf-8-sig"))
    (licenses / "THIRD-PARTY.txt").write_text("\n".join(notices), encoding="utf-8")
    return bundle
