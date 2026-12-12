# OpenWords

OpenWords is a Windows word processor built with C++23 and Qt Quick. Write HTML drafts in a continuous editor, or use LibreOfficeKit to edit paginated DOCX files and export PDFs. Both editors run locally.

**[Build on Windows](#build-on-windows)** · [Word support](#enable-docx-and-pdf) · [Keyboard shortcuts](#using-openwords) · [MIT license](LICENSE)

## Install on Windows

**[Download OpenWords 0.2.0 for Windows x64](https://github.com/yxccyx419/OpenWords/releases/download/v0.2.0/OpenWords-0.2.0-Windows-x64-Setup.exe)** · [All releases](https://github.com/yxccyx419/OpenWords/releases)

Run the installer, then open **OpenWords** from Start. Setup installs for your account and leaves your default apps unchanged. You can remove it from **Settings → Apps**.

HTML editing works immediately. **For DOCX editing and PDF export**, install [64-bit LibreOffice](https://www.libreoffice.org/download/download-libreoffice/) and restart OpenWords. The installer includes `openwords-convert.exe` and uses your local LibreOffice installation.

This release is unsigned, so Windows may show an unknown publisher warning. To check the download, compare the output below with [SHA256SUMS.txt](https://github.com/yxccyx419/OpenWords/releases/download/v0.2.0/SHA256SUMS.txt).

```powershell
Get-FileHash .\OpenWords-0.2.0-Windows-x64-Setup.exe -Algorithm SHA256
```

## Build on Windows

Install Visual Studio 2022 or newer with **Desktop development with C++**, CMake 3.22 or newer with support for your Visual Studio version, and a Qt 6.8 or newer MSVC x64 kit. Include Qt Quick, Quick Controls, Quick Dialogs, SVG and Test.

Start in PowerShell and adjust `$qt` to point to your Qt kit. These commands assume CMake uses the Visual Studio generator.

```powershell
git clone https://github.com/yxccyx419/OpenWords.git
Set-Location OpenWords
$qt = "C:\Qt\6.8.3\msvc2022_64"
$env:Path = "$qt\bin;$env:Path"
```

For a lightweight HTML editor, run the following commands. You can skip this step and go straight to [Word support](#enable-docx-and-pdf) if you need DOCX files.

```powershell
cmake -S . -B build-html -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build-html --config Release --parallel
.\build-html\Release\OpenWords.exe
```

## Enable DOCX and PDF

Install [64-bit LibreOffice](https://www.libreoffice.org/download/download-libreoffice/) and get the [LibreOfficeKit headers](https://github.com/LibreOffice/core/tree/861effc5289d539f15c4c18d1ba8579ffd78728b/include/LibreOfficeKit) matching your runtime. OpenWords uses the unstable Kit rendering API. The example below uses the headers for LibreOffice 26.8.3.1. If you already have the headers, set `$include` to the folder **containing** the `LibreOfficeKit` directory.

```powershell
$include = "$PWD\build\include"
$revision = "861effc5289d539f15c4c18d1ba8579ffd78728b"
$base = "https://raw.githubusercontent.com/LibreOffice/core/$revision/include/LibreOfficeKit"
New-Item -ItemType Directory -Force "$include\LibreOfficeKit"
foreach ($file in "LibreOfficeKit.h","LibreOfficeKit.hxx","LibreOfficeKitEnums.h","LibreOfficeKitInit.h","LibreOfficeKitTypes.h") {
    Invoke-WebRequest "$base/$file" -OutFile "$include\LibreOfficeKit\$file"
}
```

Set the path to the LibreOffice `program` folder before running the editor or tests. For a standard installation, OpenWords also finds this location automatically.

```powershell
$env:OPENWORDS_OFFICE_PATH = "$env:ProgramFiles\LibreOffice\program"
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=$qt" -DOPENWORDS_WITH_LOK=ON "-DLOK_INCLUDE_DIR=$include"
cmake --build build --config Release --parallel
.\build\Release\OpenWords.exe
```

## Using OpenWords

Open a local file with **Ctrl+O**, or pass its path on the command line. Each editor saves in its own format. The converter below can turn an HTML draft into a DOCX file.

| Action | Shortcut |
| --- | --- |
| Start a Word document when the engine is available | Ctrl+N |
| Start an HTML draft in either build | Ctrl+Shift+N |
| Save the active document | Ctrl+S |
| Search the document | Ctrl+F |
| Open File or collapse the ribbon | Alt+F or Ctrl+F1 |
| Move between the ribbon and document | F6 |
| Zoom in Word mode | Ctrl+wheel |

In Word mode, use **Insert** for tables, pictures and page breaks. Select a table or picture to see its editing tools. Click the page number to jump to a page, or choose **File → Export as PDF** to keep the current layout.

**Compatibility.** Work on copies of important documents. LibreOffice can change complex Word layouts and substitute missing fonts. Encrypted DOCX files are unsupported. Word clipboard commands transfer plain text. The HTML editor uses Qt’s supported markup subset and may simplify imported files.

## Command-line conversion

The Office build includes `openwords-convert.exe`. Run it with the LibreOffice program directory on PATH. Use new output paths because the converter refuses to overwrite files.

```powershell
$office = $env:OPENWORDS_OFFICE_PATH
$env:Path = "$office;$env:Path"
.\build\Release\openwords-convert.exe $office .\draft.html .\draft.docx
.\build\Release\openwords-convert.exe $office .\draft.docx .\proof.pdf
```

## Testing and contributing

Run `ctest --test-dir build -C Release --output-on-failure` for the Office build or replace `build` with `build-html` for the HTML editor. Additional [document checks](test-plan.md) use Python, python-docx and PyMuPDF. See the [architecture notes](development-plan.md) for how the two editors work.

When reporting a bug, include the editor mode, Windows, Qt and LibreOffice versions, steps to reproduce it and the expected result. Use a synthetic document without personal information if a file is needed.

## Package for local use

For the HTML-only build, replace `build` with `build-html` throughout.

```powershell
New-Item -ItemType Directory -Force build\package
Copy-Item build\Release\OpenWords.exe build\package
windeployqt --release --qmldir . --no-translations build\package\OpenWords.exe
```

Keep the package folder together and launch `build\package\OpenWords.exe`. Word support still requires LibreOffice on the target machine.

## Build the installer

Use a clean Office-enabled Release build with Qt 6.8.3, Python 3.10 or newer, and [Inno Setup](https://jrsoftware.org/isinfo.php) 6.7.3. In a Visual Studio Developer PowerShell, run the following from the repository root. Adjust the ISCC path if needed.

```powershell
$crt = Get-ChildItem "$env:VCToolsRedistDir\x64\Microsoft.VC*.CRT" -Directory | Select-Object -First 1
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
python -B scripts/package-windows.py --build build --crt $crt.FullName --iscc $iscc
```

The [packaging script](scripts/package-windows.py) downloads and verifies the matching Qt source archives. Use `--qt-sources <directory>` to reuse downloaded archives. Publish the installer, Qt source ZIP and checksum file from `build\installer` together.

## License

OpenWords is available under the [MIT license](LICENSE). Microsoft Fluent UI System Icons retain their [MIT notice](icons/LICENSE.txt). Qt and LibreOffice have their own licenses. Review the notices supplied with those packages before redistributing binaries.
