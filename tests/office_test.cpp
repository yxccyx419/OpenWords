#include "officeview.h"

#include <QGuiApplication>
#include <QClipboard>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

class OfficeTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip()
    {
        OfficeView view;
        if (!view.available()) QSKIP("Set OPENWORDS_OFFICE_PATH to run the engine integration test");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto file = [&](QString name) { return QUrl::fromLocalFile(dir.filePath(name)); };
        const auto doc = file("草稿.docx"), pdf = file("proof.pdf");
        view.setSize({900, 700});
        QVERIFY2(view.create(), qPrintable(view.error()));
        view.ensurePolished();
        QVERIFY(view.pageCount() >= 1);
        QTRY_VERIFY(!view.formatting().value("CharFontName").toString().isEmpty());
        QVERIFY(!view.modified());
        QKeyEvent key(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "A");
        QCoreApplication::sendEvent(&view, &key);
        QInputMethodEvent composition("shi", {});
        QCoreApplication::sendEvent(&view, &composition);
        QInputMethodEvent commit;
        commit.setCommitString("世界");
        QCoreApplication::sendEvent(&view, &commit);
        QVERIFY(view.modified());
        QVERIFY(!view.open(file("missing.docx")));
        QVERIFY(view.modified());
        QVERIFY(!view.save(pdf));
        QVERIFY(view.modified());
        QVERIFY2(view.exportPdf(pdf), qPrintable(view.error()));
        QVERIFY(view.modified());
        QFile proof(pdf.toLocalFile());
        QVERIFY(proof.open(QIODevice::ReadOnly));
        QVERIFY(proof.read(5) == "%PDF-");
        QVERIFY2(view.save(doc), qPrintable(view.error()));
        QVERIFY(!view.modified());
        QVERIFY2(view.open(doc), qPrintable(view.error()));
        QVERIFY(view.command("SelectAll"));
        QVERIFY(view.command("Copy"));
        QCOMPARE(QGuiApplication::clipboard()->text().trimmed(), QString("A世界"));
        QVERIFY(!QGuiApplication::clipboard()->text().contains("shi"));
        QKeyEvent end(QEvent::KeyPress, Qt::Key_End, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &end);
        QKeyEvent left(QEvent::KeyPress, Qt::Key_Left, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&view, &left);
        QVERIFY(view.command("Copy"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("界"));
        QVERIFY(view.command("SelectAll"));
        QVERIFY(view.command("Bold"));
        QVERIFY(view.setFontSize(18));
        QVERIFY(view.setFamily("Georgia"));
        QTRY_COMPARE(view.formatting().value("CharFontName").toString(), QString("Georgia"));
        QCOMPARE(view.formatting().value("Bold").toString(), QString("true"));
        QCOMPARE(view.formatting().value("FontHeight").toString().toDouble(), 18.);
        QVERIFY(!view.insertTable(0, 3));
        QVERIFY(!view.insertImage(file("missing.png")));
        QVERIFY(view.save(doc));
        const QString root = qEnvironmentVariable("OPENWORDS_REFERENCE_DIR");
        if (!root.isEmpty())
            QVERIFY(view.save(QUrl::fromLocalFile(QDir(root).filePath("formatted.docx"))));
        QSignalSpy missed(&view, &OfficeView::searchMissed);
        QVERIFY(view.findText("missing phrase", false));
        QTRY_COMPARE(missed.count(), 1);
        QVERIFY(!view.modified());
        QVERIFY(view.findText("世界", false));
        QVERIFY(view.command("Copy"));
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("世界"));
        QVERIFY(!view.modified());
        QVERIFY(view.setStyle("Heading 1"));
        QTRY_COMPARE(view.formatting().value("StyleApply").toString(), QString("Heading 1"));
        QVERIFY(view.setColor(QColor("#2162ce"), false));
        QVERIFY(view.setColor(QColor("#fff078"), true));
        if (!root.isEmpty())
            QVERIFY(view.save(QUrl::fromLocalFile(QDir(root).filePath("styled.docx"))));
        view.closeDocument();
        QCOMPARE(view.pageCount(), 0);
    }

    void regressions()
    {
        OfficeView view;
        if (!view.available()) QSKIP("Set OPENWORDS_OFFICE_PATH to run the engine integration test");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto file = [&](QString name) { return QUrl::fromLocalFile(dir.filePath(name)); };
        view.setSize({900, 700});

        // Blank document formatting must honor exact point size and family on empty paragraphs.
        QVERIFY2(view.create(), qPrintable(view.error()));
        QTRY_VERIFY(!view.formatting().value("CharFontName").toString().isEmpty());
        QVERIFY(view.setFamily("Georgia"));
        QVERIFY(view.setFontSize(18));
        QTRY_COMPARE(view.formatting().value("CharFontName").toString(), QString("Georgia"));
        QTRY_COMPARE(view.formatting().value("FontHeight").toString().toDouble(), 18.);

        // Modifier chords and Undo/Redo on a clean doc must not edit or dirty it.
        QVERIFY2(view.create(), qPrintable(view.error()));
        QTRY_COMPARE(view.formatting().value("Undo").toString(), QString("disabled"));
        QVERIFY(!view.modified());
        QKeyEvent ctrlZ(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
        QKeyEvent ctrlY(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
        QKeyEvent ctrlSpace(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier, " ");
        QKeyEvent altA(QEvent::KeyPress, Qt::Key_A, Qt::AltModifier, "a");
        QCoreApplication::sendEvent(&view, &ctrlZ);
        QCoreApplication::sendEvent(&view, &ctrlY);
        QCoreApplication::sendEvent(&view, &ctrlSpace);
        QCoreApplication::sendEvent(&view, &altA);
        QVERIFY(!view.modified());

        // Non-BMP characters sent via QKeyEvent must round-trip without 16-bit truncation.
        QKeyEvent wave(QEvent::KeyPress, 0, Qt::NoModifier, QString::fromUtf8("🌊"));
        QCoreApplication::sendEvent(&view, &wave);
        QVERIFY(view.modified());
        QVERIFY(view.command("SelectAll"));
        QVERIFY(view.command("Copy"));
        QCOMPARE(QGuiApplication::clipboard()->text().trimmed(), QString::fromUtf8("🌊"));

        // Undoing back to clean state clears modified.
        QCoreApplication::sendEvent(&view, &ctrlZ);
        QTRY_VERIFY(!view.modified());

        // IME replacementStart / replacementLength deletes before inserting.
        QVERIFY2(view.create(), qPrintable(view.error()));
        QInputMethodEvent insert;
        insert.setCommitString(QString::fromUtf8("A世界"));
        QCoreApplication::sendEvent(&view, &insert);
        QInputMethodEvent replace;
        replace.setCommitString(QString::fromUtf8("新"), -1, 1);
        QCoreApplication::sendEvent(&view, &replace);
        QVERIFY(view.command("SelectAll"));
        QVERIFY(view.command("Copy"));
        QCOMPARE(QGuiApplication::clipboard()->text().trimmed(), QString::fromUtf8("A世新"));

        // Mouse drag inside a saved table must not falsely mark the document modified;
        // post-save edit + Undo must return modified to false.
        const auto tblDoc = file("table.docx");
        QVERIFY2(view.create(), qPrintable(view.error()));
        QVERIFY(view.insertTable(2, 2));
        QTRY_VERIFY(view.inTable());
        QVERIFY2(view.save(tblDoc), qPrintable(view.error()));
        QVERIFY(!view.modified());
        QMouseEvent drag(QEvent::MouseMove, QPointF(200, 100), QPointF(200, 100),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &drag);
        QVERIFY(!view.modified());
        QKeyEvent keyX(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x");
        QCoreApplication::sendEvent(&view, &keyX);
        QVERIFY(view.modified());
        QTRY_COMPARE(view.formatting().value("Undo").toString(), QString("enabled"));
        QCoreApplication::sendEvent(&view, &ctrlZ);
        QTRY_VERIFY(!view.modified());

        // WebP images advertised by the picker must be accepted and embedded.
        const QString webpPath = dir.filePath("tiny.webp");
        const unsigned char webpBytes[] = {
            0x52,0x49,0x46,0x46,0x1a,0x00,0x00,0x00,0x57,0x45,0x42,0x50,0x56,0x50,0x38,0x4c,
            0x0d,0x00,0x00,0x00,0x2f,0x00,0x00,0x00,0x10,0x07,0x10,0x11,0x11,0x88,0x88,0xfe,0x07,0x00
        };
        QFile webp(webpPath);
        QVERIFY(webp.open(QIODevice::WriteOnly));
        QCOMPARE(webp.write(reinterpret_cast<const char *>(webpBytes), sizeof(webpBytes)), qint64(sizeof(webpBytes)));
        webp.close();
        QVERIFY2(view.create(), qPrintable(view.error()));
        QVERIFY2(view.insertImage(QUrl::fromLocalFile(webpPath)), qPrintable(view.error()));
        QTRY_VERIFY(view.imageSelected());

        view.closeDocument();
    }

    void reference()
    {
        const QString root = qEnvironmentVariable("OPENWORDS_REFERENCE_DIR");
        if (root.isEmpty()) QSKIP("Optional reference and performance fixtures");
        auto file = [&](QString name) { return QUrl::fromLocalFile(QDir(root).filePath(name)); };
        OfficeView view;
        view.setSize({1024, 768});
        QVERIFY2(view.open(file("reference.docx")), qPrintable(view.error()));
        QVERIFY(view.exportPdf(file("before.pdf")));
        view.ensurePolished();
        QImage frame(1024, 768, QImage::Format_RGB32);
        frame.fill(Qt::white);
        QPainter painter(&frame);
        view.paint(&painter);
        painter.end();
        QVERIFY(frame.save(file("viewport.png").toLocalFile()));
        // The reference page has black text on a white sheet.
        int dark = 0;
        for (int y = 45; y < 220; ++y)
            for (int x = 190; x < 470; ++x)
                dark += qGray(frame.pixel(x, y)) < 150;
        QVERIFY(dark > 100);
        QVERIFY(view.insertTable(2, 3));
        QTRY_VERIFY(view.inTable());
        QVERIFY(view.command("InsertRowsAfter"));
        QVERIFY(view.insertImage(file("picture.png")));
        QTRY_VERIFY(view.imageSelected());
        QVERIFY(view.save(file("original-size.docx")));
        QVERIFY(view.resizeImage(1.5));
        QVERIFY(view.save(file("edited.docx")));
        QVERIFY(view.open(file("edited.docx")));
        QVERIFY(view.exportPdf(file("after.pdf")));
        QVERIFY(view.open(file("long.docx")));
        QTRY_COMPARE_WITH_TIMEOUT(view.pageCount(), 100, 15000);
        view.goToPage(42);
        QCOMPARE(view.page(), 42);
        view.fitPage();
        QCOMPARE(view.page(), 42);
        QVERIFY(view.pageRect().height() <= view.height());
        view.setZoom(1);
        QList<double> scroll, zoom;
        for (int i = 0; i < 100; ++i) {
            QElapsedTimer timer;
            timer.start();
            view.setScrollY(i * (view.contentHeight() - view.height()) / 99.);
            view.ensurePolished();
            scroll << timer.nsecsElapsed() / 1e6;
            timer.restart();
            view.setZoom(i % 2 ? 1. : 1.25);
            view.ensurePolished();
            zoom << timer.nsecsElapsed() / 1e6;
        }
        for (auto *samples : {&scroll, &zoom}) {
            std::sort(samples->begin(), samples->end());
            qInfo() << (samples == &scroll ? "scroll" : "zoom") << "ms median / p95" << samples->at(49) << samples->at(94);
        }
    }
};
QTEST_MAIN(OfficeTest)
#include "office_test.moc"
