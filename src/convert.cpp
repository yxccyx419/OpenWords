#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <cstdio>
#include <memory>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <LibreOfficeKit/LibreOfficeKit.hxx>

static int error(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}

static QByteArray fileUrl(const QString &path)
{
    return QUrl::fromLocalFile(path).toEncoded();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 4)
        return error("Usage: openwords-convert PROGRAM_DIRECTORY INPUT OUTPUT.docx|OUTPUT.pdf");

    const QFileInfo input(args[2]), output(args[3]);
    const auto format = output.suffix().toLower().toLatin1();
    if (!input.isFile() || !input.isReadable())
        return error("Cannot read the input file.");
    if (format != "docx" && format != "pdf")
        return error("Choose a .docx or .pdf output.");
    if (output.exists())
        return error("Output already exists. Choose a new filename.");

    // Keep profile state and partial exports private to this conversion.
    QTemporaryDir profile;
    QTemporaryDir staging(output.absoluteDir().filePath(".openwords-XXXXXX"));
    if (!profile.isValid() || !staging.isValid())
        return error("Cannot create temporary directories.");
    const auto program = QDir::toNativeSeparators(QDir(args[1]).absolutePath()).toUtf8();
    std::unique_ptr<lok::Office> office(lok::lok_cpp_init(program, fileUrl(profile.path())));
    if (!office)
        return error("Cannot initialize LibreOfficeKit. Check the program directory and runtime.");
    auto finish = [&](int code) -> int {
        office.reset();
        staging.remove();
        profile.remove();
        std::fflush(nullptr);
#ifdef Q_OS_WIN
        // LibreOfficeKit's HTML/WriterWeb DLLs can deadlock during ExitProcess
        // DllMain teardown after office destruction has already completed.
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
#endif
        return code;
    };
    std::unique_ptr<lok::Document> document(office->documentLoad(fileUrl(input.absoluteFilePath()), "MacroSecurityLevel=3"));
    if (!document)
        return finish(error("LibreOfficeKit could not open the document."));
    const auto result = staging.filePath(output.fileName());
    if (!document->saveAs(fileUrl(result), format)) {
        document.reset();
        return finish(error("LibreOfficeKit could not export the document."));
    }
    document.reset();
    QFile file(result);
    if (!file.rename(output.absoluteFilePath()))
        return finish(error(file.errorString()));
    return finish(0);
}
