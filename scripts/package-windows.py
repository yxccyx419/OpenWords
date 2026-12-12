"""Build the per-user Windows x64 installer from a clean CMake Release build."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from qt_sources import VERSION, qt_sources, sha256

ROOT = Path(__file__).resolve().parents[1]
APP = "OpenWords"
TOOL = "openwords-convert.exe"
FEATURE = "OPENWORDS_WITH_LOK"


def read_cache(build):
    result = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith(("#", "//")) or "=" not in line:
            continue
        key, value = line.split("=", 1)
        result[key.split(":")[0]] = value
    if (result["CMAKE_PROJECT_NAME"] != APP or result.get(FEATURE) != "ON"
            or Path(result["CMAKE_HOME_DIRECTORY"]).resolve() != ROOT):
        raise ValueError(f"Use a clean build of this checkout with {FEATURE}=ON")
    return result


def package(args):
    build = args.build.resolve()
    cache = read_cache(build)
    version = cache["CMAKE_PROJECT_VERSION"]
    qt = Path(cache["Qt6_DIR"]).parents[2]
    if not (qt / "sbom" / f"qtbase-{VERSION}.spdx").is_file():
        raise ValueError(f"These source checksums require Qt {VERSION}")
    release = f"https://github.com/yxccyx419/{APP}/releases/tag/v{version}"
    output = build / "installer"
    output.mkdir(exist_ok=True)
    installer = output / f"{APP}-{version}-Windows-x64-Setup.exe"
    with tempfile.TemporaryDirectory(prefix="stage-", dir=build.parent) as temp:
        stage = Path(temp)
        for exe in (f"{APP}.exe", TOOL):
            shutil.copyfile(build / "Release" / exe, stage / exe)
        env = dict(os.environ, PATH=str(qt / "bin") + os.pathsep + os.environ["PATH"])
        subprocess.run([
            qt / "bin" / "windeployqt.exe", "--release", "--qmldir", ROOT,
            "--no-translations", "--no-compiler-runtime", "--no-opengl-sw",
            "--no-system-d3d-compiler", "--no-system-dxc-compiler",
            "--skip-plugin-types", "qmltooling", stage / f"{APP}.exe",
        ], env=env, check=True)
        # Use the x64 Visual C++ redistributable directory, never the system DLLs.
        for dll in args.crt.glob("*.dll"):
            if dll.name.lower().startswith(("msvcp140", "vcruntime140", "concrt140")):
                shutil.copyfile(dll, stage / dll.name)
        for file in ("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll",
                     "Qt6Quick.dll", "platforms/qwindows.dll", "imageformats/qsvg.dll"):
            if not (stage / file).is_file():
                raise FileNotFoundError(file)
        licenses = stage / "licenses"
        sources = qt_sources(args.qt_sources or build / "qt-sources", output, licenses / "Qt")
        shutil.copyfile(ROOT / "LICENSE", stage / "LICENSE.txt")
        shutil.copyfile(ROOT / "icons/LICENSE.txt", licenses / "Fluent-Icons.txt")
        headers = Path(cache["LOK_INCLUDE_DIR"]) / "LibreOfficeKit"
        kit = licenses / "LibreOfficeKit"
        kit.mkdir()
        for header in headers.glob("*.h*"):
            if header.suffix in (".h", ".hxx"):
                shutil.copyfile(header, kit / header.name)
        shutil.copyfile(licenses / "Qt/MPL-2.0.txt", kit / "MPL-2.0.txt")
        notice = f"""{APP} {version} for 64-bit Windows

You can edit HTML drafts right away. To edit DOCX files or export PDFs,
install 64-bit LibreOffice separately. Restart OpenWords after installing it.
https://www.libreoffice.org/download/download-libreoffice/

Setup installs {APP} and {TOOL} for your Windows account.
Open {APP} from Start. Remove it through Settings > Apps.

{APP} is distributed under the MIT license. See LICENSE.txt.
Microsoft Fluent UI System Icons are used under the MIT license.

This program uses Qt {VERSION}, copyright The Qt Company Ltd and contributors,
under the GNU Lesser General Public License version 3. You may replace the
shared Qt libraries with compatible modified versions and reverse engineer
the application to debug your modifications to those libraries.
See licenses\\Qt for LGPLv3, GPLv3 and third-party notices.
The corresponding Qt source is available from the same release as Setup.
Download {sources.name} at
{release}

Microsoft Visual C++ runtime files are distributed under Microsoft's terms.
LibreOfficeKit header sources and the Mozilla Public License 2.0 are in
licenses\\LibreOfficeKit. The LibreOffice runtime is installed separately.
"""
        (stage / "NOTICE.txt").write_text(notice, encoding="utf-8-sig")
        subprocess.run([args.iscc.resolve(), "/Qp", f"/O{output}", f"/DStage={stage}",
                        f"/DAppVersion={version}", ROOT / "scripts/windows.iss"], check=True)
    (output / "SHA256SUMS.txt").write_text(
        "".join(f"{sha256(path)}  {path.name}\n" for path in (installer, sources)),
        encoding="ascii")
    print(installer)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--crt", type=Path, required=True, help="x64 Microsoft.VC*.CRT folder")
    parser.add_argument("--iscc", type=Path, required=True, help="Inno Setup 6.7.3 ISCC.exe")
    parser.add_argument("--qt-sources", type=Path, help="Optional Qt source archive cache")
    package(parser.parse_args())
