# Windows document editing

The Windows implementation covers the original README milestones for paginated editing, direct DOCX saves, PDF export, pictures, tables, contextual controls and a 100-page benchmark. HTML drafts remain available independently.

The December desktop redesign keeps the native Windows frame and file dialogs. A single navigation row combines File, quick actions and contextual tabs. The ribbon adapts to narrower windows, and both editors share search, menus and prompts. Word adds live formatting, styles, color, page navigation, a read-only centimeter ruler and smoother wheel scrolling. File operations still run synchronously.

Subsequent bug fixes resolved HTML font-property resets, editable `NumberBox` dialog commits on Enter and button click, stale `Save As`/`Export as PDF` filename carryover, `errorDialog` focus loss, `FormatBox` dropdown index desync, hidden `CommandItem` menu spacing, HTML color indicator tracking, LibreOfficeKit CJK empty-paragraph font/size skew (via temporary profile `IgnoreLanguageChange` and `DefaultFontCJK/StandardHeight`), non-BMP keyboard input, modifier-chord filtering, `.uno:ModifiedStatus` + `TakeOwnership` dirty tracking, monotonic `Session::flush()` barriers, WebP picture validation, UTF-16 Windows `PATH` setup, DPR-change repolishing, IME replacement/preedit cleanup, macOS runtime discovery, and Windows `openwords-convert` exit teardown on HTML inputs.

- [Main.qml](Main.qml) owns document switching, the ribbon and status controls. Shared QML controls use [OpenWordsTheme.qml](OpenWordsTheme.qml). The application and UI tests load the same compiled module.
- [OfficeView](src/officeview.h) exposes document operations to QML. Its [implementation](src/officeview.cpp) keeps LibreOfficeKit calls on the GUI thread, queues callbacks by session, paints only the viewport and stages exports before replacing files.
- [Files](src/files.cpp) handles UTF-8 HTML. [The converter](src/convert.cpp) runs separately.

Next validation work covers physical Chinese input, mixed-DPI displays, complex Word fixtures and macOS. See [test results](test-plan.md) and [build instructions](README.md).
