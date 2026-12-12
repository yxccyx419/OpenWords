#include "officeview.h"

#include <QClipboard>
#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputMethod>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QPainter>
#include <QQuickWindow>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QWaitCondition>
#include <QStyleHints>
#include <QCursor>
#include <algorithm>
#include <cmath>
#include <cstdlib>

#ifdef OPENWORDS_WITH_LOK
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#define LOK_USE_UNSTABLE_API
#include <LibreOfficeKit/LibreOfficeKit.hxx>
#include <LibreOfficeKit/LibreOfficeKitEnums.h>

namespace {
QString programPath()
{
    QString path = qEnvironmentVariable("OPENWORDS_OFFICE_PATH");
    if (path.isEmpty())
        path = qEnvironmentVariable("WRITER_OFFICE_PATH");
#ifdef Q_OS_WIN
    const auto hasRuntime = [](const QString &dir) {
        return QFileInfo::exists(dir + "/mergedlo.dll") || QFileInfo::exists(dir + "/sofficeapp.dll");
    };
    if (path.isEmpty()) {
        const auto local = qEnvironmentVariable("LOCALAPPDATA");
        path = qEnvironmentVariable("ProgramFiles") + "/LibreOffice/program";
        if (!hasRuntime(path))
            path = local + "/OpenWordsDev/office/program";
        if (!hasRuntime(path))
            path = local + "/WriterDev/office/program";
    }
    if (!hasRuntime(path))
        return {};
#elif defined(Q_OS_MACOS)
    const auto hasRuntime = [](const QString &dir) {
        return QFileInfo::exists(dir + "/libmergedlo.dylib") || QFileInfo::exists(dir + "/libsofficeapp.dylib");
    };
    if (path.isEmpty())
        path = QStringLiteral("/Applications/LibreOffice.app/Contents/Frameworks");
    if (!hasRuntime(path))
        return {};
#else
    const auto hasRuntime = [](const QString &dir) {
        return QFileInfo::exists(dir + "/libmergedlo.so") || QFileInfo::exists(dir + "/libsofficeapp.so");
    };
    if (path.isEmpty() || !hasRuntime(path))
        return {};
#endif
    return QDir::toNativeSeparators(QDir(path).absolutePath());
}

QByteArray localUrl(const QString &path) { return QUrl::fromLocalFile(path).toEncoded(); }

// LibreOfficeKit supports one office instance per process. Keep the profile alive
// until every document and the office itself have been released.
struct Runtime {
    QTemporaryDir profile;
    std::unique_ptr<lok::Office> office;
    Runtime()
    {
        const auto path = programPath();
        if (path.isEmpty() || !profile.isValid())
            return;
        // Keep new paragraphs on document defaults instead of hijacking empty
        // paragraphs with the host keyboard layout or a mismatched 10.5pt CJK height.
        const QDir userDir(profile.filePath(QStringLiteral("user")));
        if (userDir.mkpath(QStringLiteral("."))) {
            QFile reg(userDir.filePath(QStringLiteral("registrymodifications.xcu")));
            if (reg.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                reg.write(
                    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<oor:items xmlns:oor=\"http://openoffice.org/2001/registry\""
                    " xmlns:xs=\"http://www.w3.org/2001/XMLSchema\""
                    " xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">\n"
                    "<item oor:path=\"/org.openoffice.Setup/L10N\">"
                    "<prop oor:name=\"IgnoreLanguageChange\" oor:op=\"fuse\"><value>true</value></prop>"
                    "</item>\n"
                    "<item oor:path=\"/org.openoffice.Office.Writer/DefaultFontCJK\">"
                    "<prop oor:name=\"StandardHeight\" oor:op=\"fuse\"><value>423</value></prop>"
                    "</item>\n"
                    "</oor:items>\n");
            }
        }
#ifdef Q_OS_WIN
        const std::wstring merged = path.toStdWString() + L";" + qEnvironmentVariable("PATH").toStdWString();
        _wputenv_s(L"PATH", merged.c_str());
#endif
        office.reset(lok::lok_cpp_init(path.toUtf8(), localUrl(profile.path())));
    }
    QByteArray take(char *p)
    {
        QByteArray result(p);
        if (p)
            office->freeMemory(p);
        return result;
    }
};

Runtime &runtime()
{
    static Runtime engine;
    return engine;
}

QRectF rectangle(QByteArray payload)
{
    if (payload.startsWith('{'))
        payload = QJsonDocument::fromJson(payload).object()["rectangle"].toString().toLatin1();
    auto parts = payload.split(',');
    if (parts.size() < 4)
        return {};
    return {parts[0].toDouble(), parts[1].toDouble(), parts[2].toDouble(), parts[3].toDouble()};
}

QList<QRectF> rectangles(const QByteArray &payload)
{
    QList<QRectF> result;
    for (const auto &part : payload.split(';')) {
        auto r = rectangle(part.trimmed());
        if (!r.isEmpty())
            result.append(r);
    }
    return result;
}

int modifiers(Qt::KeyboardModifiers m)
{
    return (m.testFlag(Qt::ShiftModifier) ? 4096 : 0)
        | (m.testFlag(Qt::ControlModifier) ? 8192 : 0)
        | (m.testFlag(Qt::AltModifier) ? 16384 : 0);
}

QJsonObject argument(const QString &type, double value)
{
    return {{"type", type}, {"value", value}};
}
}
#endif

struct OfficeView::State {
    OfficeView *view;
    explicit State(OfficeView *v) : view(v) {}
    QString error, preedit;
    QVariantMap formatting;
    bool dirty = false, lokModified = false, lokCleanValid = true, table = false, pictureTools = false, caretVisible = true;
    double zoom = 1, x = 0, y = 0;
    QSizeF size{0, 0};
    QList<QRectF> pages, selection;
    QRectF caret, graphic;
    QImage frame;
    bool fail(const QString &message)
    {
        error = message;
        emit view->changed();
        return false;
    }
    void edited()
    {
        dirty = true;
        error.clear();
        emit view->changed();
    }
    double scale() const { return zoom / 15.; } // 1440 twips per inch at 96 logical dpi
    QPointF origin() const
    {
        return {qMax(0., (view->width() - size.width() * scale()) / 2) - x, -y};
    }
    QRectF screen(QRectF rect) const
    {
        return {origin() + rect.topLeft() * scale(), rect.size() * scale()};
    }
#ifdef OPENWORDS_WITH_LOK
    struct Session : QObject {
        QTemporaryDir dir;
        std::unique_ptr<lok::Document> doc;
        QMutex idleMutex;
        QWaitCondition idleCond;
        quint64 idleSent = 0;
        quint64 idleDone = 0;
        quint64 saveSeq = 0;
        QString lastSavedSnapshot;
        // Key events are queued by the office thread. Use monotonic idle IDs so
        // a late reply from a timed-out flush cannot satisfy a newer flush.
        bool flush()
        {
            const quint64 target = ++idleSent;
            const QByteArray arg = QByteArrayLiteral(R"({"idleID":{"type":"string","value":"openwords-)")
                + QByteArray::number(target) + QByteArrayLiteral(R"("}})");
            doc->postUnoCommand(".uno:ReportWhenIdle", arg.constData());
            QMutexLocker lock(&idleMutex);
            QDeadlineTimer deadline(5000);
            while (idleDone < target) {
                if (!idleCond.wait(&idleMutex, deadline))
                    return false;
            }
            return true;
        }
        ~Session() override
        {
            if (doc)
                doc->registerCallback(nullptr, nullptr);
        }
    };
    std::unique_ptr<Session> session;
    lok::Document *doc() const { return session ? session->doc.get() : nullptr; }
    void layout()
    {
        long w = 0, h = 0;
        doc()->getDocumentSize(&w, &h);
        size = QSizeF(w, h);
        pages = rectangles(runtime().take(doc()->getPartPageRectangles()));
    }
    void notify(int type, const QByteArray &data)
    {
        switch (type) {
        case LOK_CALLBACK_INVALIDATE_TILES: view->polish(); return;
        case LOK_CALLBACK_DOCUMENT_SIZE_CHANGED: layout(); break;
        case LOK_CALLBACK_INVALIDATE_VISIBLE_CURSOR: {
            view->resetBlink();
            caret = rectangle(data);
            auto r = screen(caret);
            if (caret.height() > 0) {
                if (r.top() < 0) y += r.top() - 20;
                else if (r.bottom() > view->height()) y += r.bottom() - view->height() + 20;
                if (r.left() < 0) x += r.left() - 20;
                else if (r.right() > view->width()) x += r.right() - view->width() + 20;
            }
            QGuiApplication::inputMethod()->update(Qt::ImCursorRectangle);
            break;
        }
        case LOK_CALLBACK_CURSOR_VISIBLE: caretVisible = data != "false"; break;
        case LOK_CALLBACK_TEXT_SELECTION: selection = rectangles(data); break;
        case LOK_CALLBACK_GRAPHIC_SELECTION: {
            const bool newlySelected = graphic.isEmpty();
            graphic = rectangle(data);
            const auto r = screen(graphic);
            if (newlySelected && !r.isEmpty() && !r.intersects(view->boundingRect())) {
                x += r.left() - 24;
                y += r.top() - 24;
            }
            break;
        }
        case LOK_CALLBACK_SEARCH_NOT_FOUND: emit view->searchMissed(); return;
        case LOK_CALLBACK_STATE_CHANGED: {
            const auto split = data.indexOf('=');
            if (!data.startsWith(".uno:") || split < 6) return;
            const auto key = QString::fromLatin1(data.mid(5, split - 5));
            const auto value = QString::fromUtf8(data.mid(split + 1));
            if (key == "InsertRowsAfter") table = value == "enabled";
            else if (key == "WrapOff") pictureTools = value == "enabled";
            else if (key == "ModifiedStatus") {
                const bool nextModified = value == "true";
                if (nextModified) {
                    lokModified = true;
                    if (!dirty) {
                        dirty = true;
                        error.clear();
                    } else {
                        return;
                    }
                } else {
                    const bool wasLokModified = lokModified;
                    lokModified = false;
                    if (wasLokModified && lokCleanValid && dirty) {
                        dirty = false;
                    } else {
                        return;
                    }
                }
            } else {
                static const QStringList tracked{"CharFontName","FontHeight","StyleApply","Bold",
                    "Italic","Underline","Strikeout","LeftPara","CenterPara","RightPara","JustifyPara",
                    "DefaultBullet","DefaultNumbering","Undo","Redo","Color","BackColor"};
                if (!tracked.contains(key) || formatting.value(key) == value) return;
                formatting.insert(key, value);
                emit view->formattingChanged();
                return;
            }
            break;
        }
        default: return;
        }
        view->refresh();
    }
#endif
};

OfficeView::OfficeView(QQuickItem *parent) : QQuickPaintedItem(parent), s(new State(this))
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemAcceptsInputMethod);
    setActiveFocusOnTab(true);
    setCursor(QCursor(Qt::IBeamCursor));
    connect(this, &QQuickItem::activeFocusChanged, this, &OfficeView::resetBlink);
    connect(&blink, &QTimer::timeout, this, [this] {
        caretOn = !caretOn;
        update(s->screen(s->caret).adjusted(-2,-2,3,2).toAlignedRect());
    });
    scroll.setDuration(115);
    scroll.setEasingCurve(QEasingCurve::OutCubic);
    connect(&scroll, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        s->y = v.toDouble();
        refresh();
    });
}
void OfficeView::resetBlink()
{
    caretOn = true;
    if (!hasActiveFocus() && !s->preedit.isEmpty())
        s->preedit.clear();
    const int period = QGuiApplication::styleHints()->cursorFlashTime();
    if (hasActiveFocus() && period > 0) blink.start(period / 2);
    else blink.stop();
    update();
}
OfficeView::~OfficeView() = default;
bool OfficeView::available() const
{
#ifdef OPENWORDS_WITH_LOK
    return !programPath().isEmpty();
#else
    return false;
#endif
}
bool OfficeView::modified() const { return s->dirty; }
QString OfficeView::error() const { return s->error; }
QRectF OfficeView::pageRect() const
{
    return s->pages.isEmpty() ? QRectF() : s->screen(s->pages.at(page()-1));
}
void OfficeView::goToPage(int number)
{
    if (number < 1 || number > pageCount()) return;
    setScrollY(s->pages.at(number-1).top() * s->scale() - 12);
}
void OfficeView::fitPage()
{
    const int number = page();
    const QRectF rect = pageRect();
    if (rect.isEmpty()) return;
    setZoom(zoom() * qMin((width()-32) / rect.width(), (height()-24) / rect.height()));
    setScrollX(qMax(0., (contentWidth()-width()) / 2));
    goToPage(number);
}
int OfficeView::pageCount() const { return int(s->pages.size()); }
int OfficeView::page() const
{
    for (int i = 0; i < pageCount(); ++i)
        if (s->screen(s->pages[i]).bottom() >= qMin(height() / 2, 48.))
            return i + 1;
    return pageCount();
}
bool OfficeView::imageSelected() const { return s->pictureTools && !s->graphic.isEmpty(); }
bool OfficeView::inTable() const { return s->table; }
double OfficeView::zoom() const { return s->zoom; }
double OfficeView::scrollX() const { return s->x; }
double OfficeView::scrollY() const { return s->y; }
double OfficeView::contentWidth() const { return s->size.width() * s->scale(); }
double OfficeView::contentHeight() const { return s->size.height() * s->scale(); }
void OfficeView::refresh()
{
    s->x = qBound(0., s->x, qMax(0., contentWidth() - width()));
    s->y = qBound(0., s->y, qMax(0., contentHeight() - height()));
    polish();
    emit changed();
}
void OfficeView::setScrollX(double v) { if (v != s->x) { s->x = v; refresh(); } }
void OfficeView::setScrollY(double v) { scroll.stop(); if (v != s->y) { s->y = v; refresh(); } }
void OfficeView::setZoom(double v)
{
    zoomAt(v, QPointF(width() / 2, scrollY() == 0 ? 0 : height() / 2));
}
void OfficeView::zoomAt(double v, QPointF center)
{
    scroll.stop();
    v = qBound(.25, v, 3.);
    if (v == zoom()) return;
    const auto offset = (center - s->origin()) * (v / zoom()) - center;
    s->zoom = v;
    s->x = offset.x();
    s->y = offset.y();
    refresh();
}
void OfficeView::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickPaintedItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange)
        polish();
}
void OfficeView::geometryChange(const QRectF &a, const QRectF &b)
{
    QQuickPaintedItem::geometryChange(a, b);
    refresh();
}

bool OfficeView::create() { return load({}, true); }
bool OfficeView::open(const QUrl &url) { return load(url, false); }
bool OfficeView::save(const QUrl &url) { return write(url, false); }
bool OfficeView::exportPdf(const QUrl &url) { return write(url, true); }
void OfficeView::closeDocument()
{
    scroll.stop();
    s.reset(new State(this));
    emit formattingChanged();
    refresh();
    update();
}

bool OfficeView::load(const QUrl &url, bool blank)
{
#ifdef OPENWORDS_WITH_LOK
    if (!blank && (!url.isLocalFile() || !url.fileName().endsWith(".docx", Qt::CaseInsensitive)))
        return s->fail(tr("Choose a local DOCX file."));
    auto &rt = runtime();
    if (!rt.office)
        return s->fail(tr("LibreOfficeKit could not start. Check OPENWORDS_OFFICE_PATH."));
    auto next = std::make_unique<State::Session>();
    if (!next->dir.isValid()) return s->fail(next->dir.errorString());
    const auto path = next->dir.filePath(blank ? "blank.rtf" : "draft.docx");
    if (blank) {
        QFile file(path);
        const QByteArray blankText = R"({\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}{\stylesheet{\s0\loch\f0\hich\f0\dbch\f0\fs24 Normal;}}\pard\plain\s0\loch\f0\hich\f0\dbch\f0\fs24 })";
        if (!file.open(QIODevice::WriteOnly) || file.write(blankText) != blankText.size())
            return s->fail(file.errorString());
    } else {
        QFile source(url.toLocalFile());
        if (!source.open(QIODevice::ReadOnly)) return s->fail(source.errorString());
        if (source.peek(4) != QByteArray("PK\x03\x04", 4))
            return s->fail(tr("This file is not an unencrypted DOCX archive."));
        source.close();
        if (!source.copy(path)) return s->fail(source.errorString());
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    next->doc.reset(rt.office->documentLoad(localUrl(path), "MacroSecurityLevel=3"));
    if (!next->doc || next->doc->getDocumentType() != LOK_DOCTYPE_TEXT)
        return s->fail(tr("LibreOffice could not open this Word document."));
    next->setParent(this);
    next->doc->registerCallback([](int type, const char *payload, void *context) {
        auto session = static_cast<State::Session *>(context);
        if (type == LOK_CALLBACK_UNO_COMMAND_RESULT) {
            const auto id = QJsonDocument::fromJson(payload).object()["idleID"].toString();
            if (id.startsWith(QLatin1String("openwords-"))) {
                bool ok = false;
                const quint64 seq = id.mid(10).toULongLong(&ok);
                if (ok) {
                    QMutexLocker lock(&session->idleMutex);
                    if (seq > session->idleDone) {
                        session->idleDone = seq;
                        session->idleCond.wakeAll();
                    }
                    return;
                }
            }
        }
        // Queue on the session so closing a document cancels its pending events.
        QMetaObject::invokeMethod(session, [session, type, data = QByteArray(payload)] {
            auto view = static_cast<OfficeView *>(session->parent());
            view->s->notify(type, data);
        }, Qt::QueuedConnection);
    }, next.get());
    next->doc->initializeForRendering();
    // On Windows the initial hidden frame can render yet reject every UNO
    // command. Switching back from another view activates the original frame.
    const int original = next->doc->getView();
    const int extra = next->doc->createView();
    if (extra < 0 || extra == original)
        return s->fail(tr("Could not activate the document view."));
    next->doc->setView(original);
    scroll.stop();
    s.reset(new State(this));
    emit formattingChanged();
    s->session = std::move(next);
    s->doc()->destroyView(extra);
    // Establish the initial insertion point and request its formatting from Kit.
    s->doc()->postUnoCommand(".uno:GoToStartOfDoc", nullptr);
    s->layout();
    refresh();
    return true;
#else
    return s->fail(tr("This build does not include LibreOfficeKit."));
#endif
}

bool OfficeView::write(const QUrl &url, bool pdf)
{
#ifdef OPENWORDS_WITH_LOK
    const QByteArray format = pdf ? "pdf" : "docx";
    if (!s->doc() || !url.isLocalFile() || !url.fileName().endsWith("." + format, Qt::CaseInsensitive))
        return s->fail(tr("Choose a local .%1 file.").arg(QString::fromLatin1(format)));
    QGuiApplication::inputMethod()->commit();
    if (!s->session->flush()) return s->fail(tr("The document is still processing edits. Try saving again."));
    QTemporaryDir staging;
    QString exportPath;
    if (pdf) {
        if (!staging.isValid()) return s->fail(staging.errorString());
        exportPath = staging.filePath(QStringLiteral("export.pdf"));
    } else {
        exportPath = s->session->dir.filePath(QStringLiteral("saved-%1.docx").arg(++s->session->saveSeq));
    }
    QFile result(exportPath);
    if (!s->doc()->saveAs(localUrl(result.fileName()), format, pdf ? nullptr : "TakeOwnership")
        || !result.open(QIODevice::ReadOnly) || !result.size())
        return s->fail(tr("LibreOffice could not export the document."));
    const auto failAfterTakeOwnership = [&](const QString &reason) {
        if (!pdf) {
            s->lokCleanValid = false;
            s->dirty = true;
        }
        return s->fail(reason);
    };
    QSaveFile out(url.toLocalFile());
    if (!out.open(QIODevice::WriteOnly)) return failAfterTakeOwnership(out.errorString());
    while (!result.atEnd()) {
        const auto bytes = result.read(1024 * 1024);
        if (bytes.isEmpty()) return failAfterTakeOwnership(result.errorString());
        if (out.write(bytes) != bytes.size()) return failAfterTakeOwnership(out.errorString());
    }
    if (result.error() != QFile::NoError) return failAfterTakeOwnership(result.errorString());
    if (!out.commit()) return failAfterTakeOwnership(out.errorString());
    result.close();
    if (!pdf) {
        if (!s->session->lastSavedSnapshot.isEmpty() && s->session->lastSavedSnapshot != exportPath)
            QFile::remove(s->session->lastSavedSnapshot);
        s->session->lastSavedSnapshot = exportPath;
        s->dirty = false;
        s->lokModified = false;
        s->lokCleanValid = true;
    }
    s->error.clear();
    emit changed();
    return true;
#else
    return false;
#endif
}

bool OfficeView::dispatch(const QString &name, const QByteArray &args)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc()) return false;
    if (!s->session->flush())
        return s->fail(tr("The document is still processing edits."));
    s->doc()->postUnoCommand((".uno:" + name).toUtf8(), args.isEmpty() ? nullptr : args.constData(), true);
    const auto reason = runtime().take(runtime().office->getError());
    if (!reason.isEmpty()) return s->fail(QString::fromUtf8(reason));
    if (name != "SelectAll" && name != "ExecuteSearch" && name != "Undo" && name != "Redo")
        s->edited();
    polish();
    return true;
#else
    return false;
#endif
}

bool OfficeView::command(const QString &name)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc()) return false;
    if (name == "Copy" || name == "Cut") {
        if (!s->session->flush()) return s->fail(tr("The selection is still updating."));
        auto text = runtime().take(s->doc()->getTextSelection("text/plain;charset=utf-8"));
        if (text.isEmpty()) return true;
        QGuiApplication::clipboard()->setText(QString::fromUtf8(text));
        return name == "Copy" || dispatch("Delete");
    }
    if (name == "Paste") {
        if (!s->session->flush()) return s->fail(tr("The document is still processing edits."));
        auto data = QGuiApplication::clipboard()->text().toUtf8();
        if (data.isEmpty()) return true;
        if (!s->doc()->paste("text/plain;charset=utf-8", data, data.size()))
            return s->fail(tr("Cannot paste this text."));
        s->edited();
        polish();
        return true;
    }
    if ((name.startsWith("Delete") || name == "InsertRowsAfter" || name == "InsertColumnsAfter") && !inTable())
        return s->fail(tr("Place the cursor in a table and wait for the Table tab to highlight."));
    static const QStringList allowed{"Bold","Italic","Underline","LeftPara","CenterPara",
        "Strikeout","ResetAttributes","IncrementIndent","DecrementIndent",
        "RightPara","JustifyPara","Undo","Redo","SelectAll","DefaultBullet","DefaultNumbering",
        "InsertRowsAfter","InsertColumnsAfter","DeleteRows","DeleteColumns","DeleteTable","InsertPagebreak"};
    return allowed.contains(name) && dispatch(name);
#else
    return false;
#endif
}

QVariantMap OfficeView::formatting() const { return s->formatting; }

namespace {
QJsonObject field(const QString &type, const QJsonValue &value)
{
    return {{"type", type}, {"value", value}};
}
}

bool OfficeView::setFamily(const QString &family)
{
    return !family.trimmed().isEmpty() && dispatch("CharFontName", QJsonDocument(QJsonObject{
        {"CharFontName.FamilyName", field("string", family)}}).toJson(QJsonDocument::Compact));
}

bool OfficeView::setStyle(const QString &style)
{
    return dispatch("StyleApply", QJsonDocument(QJsonObject{
        {"Style", field("string", style)}, {"FamilyName", field("string", "ParagraphStyles")}
    }).toJson(QJsonDocument::Compact));
}

bool OfficeView::setColor(const QColor &color, bool highlight)
{
    const QString name = highlight ? "BackColor" : "Color";
    return dispatch(name, QJsonDocument(QJsonObject{
        {name, field("long", color.isValid() && color.alpha() ? int(color.rgb() & 0xffffff) : -1)}
    }).toJson(QJsonDocument::Compact));
}

bool OfficeView::findText(const QString &text, bool backwards)
{
    return !text.isEmpty() && dispatch("ExecuteSearch", QJsonDocument(QJsonObject{
        {"SearchItem.SearchString", field("string", text)},
        {"SearchItem.Backward", field("boolean", backwards)},
        {"SearchItem.Command", field("unsigned short", 0)}
    }).toJson(QJsonDocument::Compact));
}

bool OfficeView::setFontSize(int points)
{
#ifdef OPENWORDS_WITH_LOK
    if (points < 1 || points > 999) return s->fail(tr("Invalid font size."));
    return dispatch("FontHeight", QJsonDocument(QJsonObject{
        {"FontHeight.Height", argument("float", points)}}).toJson(QJsonDocument::Compact));
#else
    return false;
#endif
}

bool OfficeView::insertTable(int rows, int columns)
{
#ifdef OPENWORDS_WITH_LOK
    if (rows < 1 || rows > 50 || columns < 1 || columns > 50)
        return s->fail(tr("Choose between 1 and 50 rows and columns."));
    return dispatch("InsertTable", QJsonDocument(QJsonObject{
        {"Rows", argument("long", rows)}, {"Columns", argument("long", columns)}
    }).toJson(QJsonDocument::Compact));
#else
    return false;
#endif
}

bool OfficeView::insertImage(const QUrl &url)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc() || !url.isLocalFile())
        return s->fail(tr("Choose a readable local image."));
    const QString localPath = url.toLocalFile();
    QImage image;
    bool readableImage = image.load(localPath);
    if (!readableImage) {
        // Qt's base kit omits qwebp, while LibreOfficeKit decodes WebP natively.
        QFile f(localPath);
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray header = f.read(12);
            readableImage = header.size() == 12 && header.startsWith("RIFF") && header.mid(8, 4) == "WEBP";
        }
    }
    if (!readableImage)
        return s->fail(tr("Choose a readable local image."));
    const QJsonObject args{
        {"FileName", QJsonObject{{"type", "string"}, {"value", url.toString(QUrl::FullyEncoded)}}},
        {"AsLink", QJsonObject{{"type", "boolean"}, {"value", false}}}
    };
    return dispatch("InsertGraphic", QJsonDocument(args).toJson(QJsonDocument::Compact));
#else
    return false;
#endif
}

bool OfficeView::resizeImage(double factor)
{
#ifdef OPENWORDS_WITH_LOK
    if (!imageSelected() || !(factor > 0 && factor <= 10))
        return s->fail(tr("Select a picture to resize."));
    const QJsonObject args{
        {"TransformWidth", argument("long", qRound(s->graphic.width() * factor))},
        {"TransformHeight", argument("long", qRound(s->graphic.height() * factor))}
    };
    return dispatch("TransformDialog", QJsonDocument(args).toJson(QJsonDocument::Compact));
#else
    return false;
#endif
}

// LibreOffice calls stay on the GUI thread. The scene graph consumes only a
// viewport-sized snapshot, regardless of document length.
void OfficeView::updatePolish()
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc() || width() < 1 || height() < 1) return;
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.;
    const auto origin = s->origin();
    const auto scale = s->scale();
    const int x = qMax(0, qRound(-origin.x() / scale)), y = qRound(s->y / scale);
    const int w = qMax(1, qRound(qMin(width(), contentWidth()) / scale));
    const int h = qMax(1, qRound(qMin(height(), contentHeight()) / scale));
    const QSize pixels(qMax(1, qRound(w * scale * dpr)), qMax(1, qRound(h * scale * dpr)));
    QImage image(pixels, s->doc()->getTileMode() == LOK_TILEMODE_BGRA
        ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGBA8888_Premultiplied);
    if (image.isNull()) return;
    image.fill(Qt::white);
    s->doc()->setClientVisibleArea(x, y, w, h);
    // LibreOffice on Windows maps twips through the system DPI even though Kit
    // defines its tile scale at 96 dpi. Keep coordinates in document twips.
    double deviceScale = 1;
#ifdef Q_OS_WIN
    deviceScale = GetDpiForSystem() / 96.;
#endif
    s->doc()->paintTile(image.bits(), image.width(), image.height(), x, y,
                        qRound(w * deviceScale), qRound(h * deviceScale));

    s->frame = std::move(image);
    update();
#endif
}

void OfficeView::paint(QPainter *p)
{
    // Only the page interiors belong to the document. Some Windows builds
    // paint the surrounding desk black, others leave it transparent.
    QRegion paper;
    for (const auto &page : s->pages) {
        const auto rect = s->screen(page);
        if (rect.intersects(boundingRect())) {
            paper += rect.toAlignedRect().adjusted(1, 1, -1, -1);
            for (int i = 6; i > 0; --i) {
                p->setPen(QColor(26, 45, 73, (7-i)*3));
                p->drawRect(rect.adjusted(-i, 1-i, i, 1+i));
            }
            p->setPen(QColor("#d3d9e2"));
            p->setBrush(Qt::white);
            p->drawRect(rect);
            p->setBrush(Qt::NoBrush);
        }
    }
    p->save();
    p->setClipRegion(paper);
    const QRectF target(qMax(0., s->origin().x()), 0, qMin(width(), contentWidth()), qMin(height(), contentHeight()));
    p->drawImage(target, s->frame);
    p->restore();
    for (const auto &rect : s->selection)
        p->fillRect(s->screen(rect), QColor(58, 132, 224, 78));
    if (!s->graphic.isEmpty()) {
        p->setPen(QColor("#2977c0"));
        p->drawRect(s->screen(s->graphic));
    }
    if (!hasActiveFocus()) return;
    auto r = s->screen(s->caret);
    if (s->graphic.isEmpty() && s->caretVisible && caretOn && r.height() > 0)
        p->fillRect(QRectF(r.topLeft(), QSizeF(1.5, r.height())), Qt::black);
    if (!s->preedit.isEmpty()) {
        auto font = p->font();
        font.setUnderline(true);
        p->setFont(font);
        p->setPen(Qt::black);
        p->setBackgroundMode(Qt::OpaqueMode);
        p->setBackground(Qt::white);
        p->drawText(r.bottomLeft(), s->preedit);
    }
}

QVariant OfficeView::inputMethodQuery(Qt::InputMethodQuery q) const
{
    if (q == Qt::ImCursorRectangle) return s->screen(s->caret);
    if (q == Qt::ImEnabled) return true;
    return QQuickPaintedItem::inputMethodQuery(q);
}

void OfficeView::inputMethodEvent(QInputMethodEvent *event)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc()) return;
    s->preedit = event->preeditString();
    if (event->replacementLength() > 0) {
        const int start = event->replacementStart();
        const int len = event->replacementLength();
        if (start <= 0 && start + len >= 0) {
            const int before = -start;
            const int after = start + len;
            if ((before > 0 || after > 0) && s->session->flush()) {
                s->doc()->removeTextContext(0, before, after);
                s->edited();
                polish();
            }
        }
    }
    if (!event->commitString().isEmpty()) {
        const QJsonObject args{{"Text", QJsonObject{{"type", "string"}, {"value", event->commitString()}}}};
        dispatch("InsertText", QJsonDocument(args).toJson(QJsonDocument::Compact));
    }
    event->accept();
    update();
#endif
}

void OfficeView::keyPressEvent(QKeyEvent *e)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc()) return e->ignore();
    for (auto [key, name] : std::initializer_list<std::pair<QKeySequence::StandardKey, const char *>>{
        {QKeySequence::Copy,"Copy"}, {QKeySequence::Cut,"Cut"}, {QKeySequence::Paste,"Paste"},
        {QKeySequence::SelectAll,"SelectAll"}, {QKeySequence::Undo,"Undo"}, {QKeySequence::Redo,"Redo"},
        {QKeySequence::Bold,"Bold"}, {QKeySequence::Italic,"Italic"}, {QKeySequence::Underline,"Underline"}}) {
        if (e->matches(key)) { command(name); return; }
    }
    // com.sun.star.awt.Key values used by LibreOfficeKit.
    static const QHash<int,int> keys{{Qt::Key_Down,1024},{Qt::Key_Up,1025},{Qt::Key_Left,1026},
        {Qt::Key_Right,1027},{Qt::Key_Home,1028},{Qt::Key_End,1029},{Qt::Key_PageUp,1030},
        {Qt::Key_PageDown,1031},{Qt::Key_Return,1280},{Qt::Key_Enter,1280},{Qt::Key_Escape,1281},
        {Qt::Key_Tab,1282},{Qt::Key_Backtab,1282},{Qt::Key_Backspace,1283},{Qt::Key_Delete,1286}};
    const auto code = keys.value(e->key());
    auto send = [this](int ch, int key) {
        s->doc()->postKeyEvent(LOK_KEYEVENT_KEYINPUT, ch, key);
        s->doc()->postKeyEvent(LOK_KEYEVENT_KEYUP, ch, key);
    };
    const auto mods = e->modifiers();
    const bool shortcutModifier = (mods & Qt::MetaModifier)
        || ((mods & Qt::ControlModifier) && !(mods & Qt::AltModifier))
        || ((mods & Qt::AltModifier) && !(mods & Qt::ControlModifier));
    if (code) {
        send(0, code | modifiers(mods));
        if (code >= 1280 && code != 1281) s->edited();
    } else if (!e->text().isEmpty() && !shortcutModifier
               && e->text().front().unicode() >= 32 && e->text().front().unicode() != 127) {
        const auto ucs4 = e->text().toUcs4();
        const bool nonBmp = std::any_of(ucs4.cbegin(), ucs4.cend(), [](char32_t ch) { return ch > 0xFFFF; });
        if (nonBmp) {
            const QJsonObject args{{"Text", field("string", e->text())}};
            dispatch("InsertText", QJsonDocument(args).toJson(QJsonDocument::Compact));
        } else {
            for (auto ch : ucs4) send(ch, 0);
            s->edited();
        }
    } else return e->ignore();
    polish();
#else
    e->ignore();
#endif
}

void OfficeView::pointer(QMouseEvent *event, int type, int count)
{
#ifdef OPENWORDS_WITH_LOK
    if (!s->doc()) return;
    const auto pt = (event->position() - s->origin()) / s->scale();
    s->doc()->postMouseEvent(type, qRound(pt.x()), qRound(pt.y()), count, 1, modifiers(event->modifiers()));
#endif
}
void OfficeView::mousePressEvent(QMouseEvent *e)
{
    if (!s->preedit.isEmpty()) {
        QGuiApplication::inputMethod()->commit();
        s->preedit.clear();
        update();
    }
    forceActiveFocus();
    pointer(e, 0, 1);
}
void OfficeView::mouseReleaseEvent(QMouseEvent *e) { pointer(e, 1, 1); }
void OfficeView::mouseMoveEvent(QMouseEvent *e) { pointer(e, 2, 1); }
void OfficeView::mouseDoubleClickEvent(QMouseEvent *e) { pointer(e, 0, 2); }
void OfficeView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier)
        zoomAt(zoom() * std::pow(1.1, e->angleDelta().y() / 120.), e->position());
    else {
        auto delta = e->pixelDelta().isNull() ? e->angleDelta() / 2 : e->pixelDelta();
        if (e->modifiers() & Qt::ShiftModifier) delta = delta.transposed();
        setScrollX(scrollX() - delta.x());
        if (!e->pixelDelta().isNull()) setScrollY(scrollY() - delta.y());
        else if (delta.y()) {
            const double target = scroll.state() == QAbstractAnimation::Running
                ? scroll.endValue().toDouble() : scrollY();
            scroll.stop();
            scroll.setStartValue(scrollY());
            scroll.setEndValue(qBound(0., target - delta.y(), qMax(0., contentHeight() - height())));
            scroll.start();
        }
    }
    e->accept();
}
