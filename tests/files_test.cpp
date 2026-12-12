#include "files.h"

#include <QTemporaryDir>
#include <QtTest>

class FilesTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Files files;
        const auto url = QUrl::fromLocalFile(dir.filePath("我的 draft.HTML"));
        QCOMPARE(files.name(url), QStringLiteral("我的 draft.HTML"));
        const QString html = QStringLiteral("<p>你好，<b>OpenWords</b> 🌊</p>");
        QVERIFY(files.write(url, html));
        QCOMPARE(files.read(url), html);
        QVERIFY(files.write(url, {}));
        QVERIFY(files.read(url).isEmpty());
        QVERIFY(files.error().isEmpty());
    }

    void errorsAndRecovery()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Files files;
        const auto url = QUrl::fromLocalFile(dir.filePath("draft.html"));
        files.read(url);
        QVERIFY(!files.error().isEmpty());
        QFile bad(url.toLocalFile());
        QVERIFY(bad.open(QIODevice::WriteOnly));
        QCOMPARE(bad.write("\xe4", 1), 1);
        bad.close();
        files.read(url);
        QVERIFY(!files.error().isEmpty());
        QVERIFY(!files.write(QUrl("https://example.org/test.html"), "x"));
        QVERIFY(!files.write(QUrl::fromLocalFile(dir.filePath("draft.docx")), "x"));
        QVERIFY(!QFile::exists(dir.filePath("draft.docx")));
        QVERIFY(files.write(url, "recovered"));
        QVERIFY(files.error().isEmpty());
    }
};

QTEST_GUILESS_MAIN(FilesTest)
#include "files_test.moc"
