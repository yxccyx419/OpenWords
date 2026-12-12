See [development status](development-plan.md).

# Bug-scan remediation verification on 9 December 2026

Windows 11 x64, MSVC, Qt 6.8.3, LibreOffice 26.8.3, Release.

- **Office-enabled CTest (`build`):** 4/4 passed (`interface`, `office`, `files`, `startup`) with `OPENWORDS_REFERENCE_DIR` supplying the reference, picture, and 100-page fixtures. `openwords_ui_qmllint` passed with zero warnings.
- **HTML-only CTest (`build-html`):** 3/3 passed (`interface`, `files`, `startup`). `openwords_ui_qmllint` passed with zero warnings.
- **Document fidelity (`tests/reference.py`):** Verified page breaks, headers, numbering, Georgia, heading/color/highlight XML, edited table, and resized embedded picture.
- **Added automated regression coverage:**
  - `tests/office_test.cpp` (`regressions`): blank-document font family and 18pt size, clean-doc `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Space`/`Alt+A` non-editing checks, non-BMP `QKeyEvent` (`🌊`) round-trip, undo-to-clean `modified` reset (both pre-save and post-save), IME `replacementStart`/`replacementLength`, table mouse-drag non-dirtying, and `.webp` image insertion.
  - `tests/ui_test.cpp`: `NumberBox` typed commits on button click and `Return` in `tableDialog`, `pageDialog`, and `scaleDialog`; `errorDialog` focus retention and `Escape` dismissal; `saveDialog`/`pdfDialog` reset on new untitled drafts; HTML font formatting preservation across family, size, bold, italic, underline, strikethrough, and `inkFor` color; `FormatBox` `currentIndex` resync after dropdown selection; collapsed height for hidden `editMenu` contextual entries.
- **Standalone converter (`openwords-convert.exe`):** Verified all 4 format pairs (`html → docx`, `html → pdf`, `docx → pdf`, `docx → docx`) exited cleanly in ~3.5s each with non-empty outputs and zero leftover staging directories.
- **Packaged executable (`build/package/OpenWords.exe`):** Refreshed from Release and passed `--smoke-test` (exit `0`) with the Windows platform plugin and without the Qt SDK on `PATH`.

Remaining manual/platform coverage: physical multi-monitor mixed-DPI transitions, live Windows TSF Chinese IME candidate/reconversion sessions, native OS file dialogs, assistive technology, complex Word fixtures, and macOS builds/runtime.

# Desktop redesign verification on 9 December 2026

Windows 11 x64, Qt 6.8.3, Release. All four Office-enabled CTest entries and all three HTML-only entries passed. The QML lint target completed without warnings in both builds. The Office run used the reference directory below, including the 100-page fixture. The Python checks confirmed the heading, foreground color and highlight in the saved Word XML alongside the existing layout and image checks.

The new interface test loads the same QML module as OpenWords. It checks ribbon widths from 480 to 1130 logical pixels, keyboard commands, search, unsaved cancellation, discard, and editing and undo in a fresh draft. With Office available it exercises font size, table insertion and page fitting. Supplying OPENWORDS_REFERENCE_DIR also exercises picture tools. Set OPENWORDS_UI_CAPTURES to an existing directory to save screenshots.

A separate Windows platform run passed at 200% display scale. Reviewed the ribbon, font list, contextual tools, ruler, prompts, HTML editor and compact layouts. The packaged executable opened a two-page sample with live formatting, and the desktop shortcut opened a responsive blank OpenWords window. Windows displayed an Open File security warning during repeat launch testing. No security settings were changed.

Remaining coverage includes physical IME input, moving between monitors, assistive technology, complex documents and macOS. Large file operations still block the UI. LibreOffice sometimes leaves files in its temporary profile on exit.

# Verification on 8 December 2026

Windows x64 Release, MSVC, Qt 6.8.3 and LibreOffice 26.8.3. The Office build passed all three CTest entries. The HTML-only build passed both entries. The separate converter exported the edited reference DOCX to PDF and exited successfully.

## Repeat the checks

Build as described in the README. CTest exercises file errors and startup. With Office enabled, the engine test also covers a Unicode filename, failed open and save, simulated preedit and commit, keyboard selection, clipboard, reopening and PDF export. It skips the engine round trip when the runtime is missing.

For document and performance checks install Python packages python-docx and PyMuPDF. Use a disposable directory and a small local PNG. The Windows run used the Qt documentation logo.

```powershell
python tests/reference.py build/ref --picture "$qt\doc\global\template\images\Qt-logo.png"
$env:OPENWORDS_REFERENCE_DIR = (Resolve-Path build/ref).Path
$env:QT_QPA_PLATFORM = "offscreen"
.\build\Release\office_test.exe -o build/office-results.txt,txt
Get-Content build/office-results.txt
python tests/reference.py build/ref
Remove-Item Env:QT_QPA_PLATFORM
```

The independent checks found bold 18-point A世界 after saving, two pages with headers, numbered entries, Georgia and the expected page break in the PDFs, a table expanded from two to three rows and an embedded image enlarged by 50% in both dimensions. These fixtures cover a small subset of Word documents.

## Performance and display

On the generated 100-page text document, 100 viewport updates at 1024 × 768 took 3.53 ms median and 4.65 ms at the 95th percentile for scrolling. Alternating 100% and 125% zoom took 3.59 ms median and 4.99 ms at the 95th percentile. Peak process working set across the full integration run was about 568 MiB. Timings measure synchronous viewport preparation offscreen and exclude display presentation, input latency and loading.

The deployed executable opened a DOCX without the SDK on PATH. Windows captures at 1000 × 760 and 3000 × 2280 showed matching page and text positions in logical pixels. Set OPENWORDS_SMOKE_CAPTURE to a PNG path and run OpenWords.exe with a document path followed by --smoke-test to reproduce. Windows defaults to Qt software rendering because the hardware capture scaled the scene incorrectly on this host.

## Outstanding checks

- Exercise native Chinese candidate selection, cancellation and reconversion, mouse dragging, ribbon keyboard traversal, native dialogs and unsaved prompts interactively. Automated composition uses Qt events.
- Move the window between physical displays. Compare complex documents against Microsoft Word on a machine with matching fonts.
- Validate macOS separately. This checkout was tested on Windows only.
- Windows logged font fallback warnings and sometimes retained an extension registry file in a temporary LibreOffice profile after exit. The packaged smoke runs returned zero.
