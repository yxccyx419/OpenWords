#include "files.h"
#include <QQmlApplicationEngine>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

class UiTest : public QObject {
    Q_OBJECT
    Files files;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;

    QVariant eval(const QString &code)
    {
        QQmlExpression expression(qmlContext(window), window, code);
        auto result = expression.evaluate();
        if (expression.hasError()) QTest::qFail(qPrintable(expression.error().toString()), __FILE__, __LINE__);
        return result;
    }
    void capture(const QString &name)
    {
        QTest::qWait(170);
        const QString dir = qEnvironmentVariable("OPENWORDS_UI_CAPTURES");
        if (!dir.isEmpty()) QVERIFY(window->grabWindow().save(dir + "/" + name + ".png"));
    }
private slots:
    void editor()
    {
        QCoreApplication::setApplicationName("OpenWords");
        QQuickStyle::setStyle("Basic");
        engine.setInitialProperties({{"files", QVariant::fromValue(&files)}});
        engine.loadFromModule("OpenWordsApp", "Main");
        QVERIFY(!engine.rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(window->title().endsWith(QStringLiteral(" — OpenWords")));
        QTRY_VERIFY(window->property("hasDocument").toBool());
        window->resize(1160, 740);
        if (window->property("wordMode").toBool()) QTRY_VERIFY(!eval("familyName").toString().isEmpty());
        capture("home");

        if (window->property("wordMode").toBool()) {
            eval("sizeBox.contentItem.forceActiveFocus()");
            QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_1);
            QTest::keyClick(window, Qt::Key_8);
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_COMPARE(eval("pointLabel").toString(), QString("18"));
            eval("showRuler = true");
            eval("familyBox.popup.open()");
            capture("fonts");
            eval("familyBox.popup.close()");
            eval("goTab('insert')");
            capture("insert");
            eval("tableDialog.open()");
            capture("table-dialog");
            QTRY_VERIFY(eval("tableDialog.opened").toBool());
            QTest::keyClick(window, Qt::Key_5);
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_VERIFY(!eval("tableDialog.visible").toBool());
            QCOMPARE(eval("rowsBox.value").toInt(), 5);
            QTRY_VERIFY(eval("office.inTable").toBool());
            eval("goTab('table')");
            capture("table");
            eval("goTab('view')");
            capture("view");
            eval("goTab('home')");
            eval("office.fitPage()");
            capture("fit");
            eval("office.zoom = 1");
            eval("showRuler = false");

            // Typed values in pageDialog and scaleDialog must commit on button click and Return.
            eval("newDocument()");
            QTRY_VERIFY(window->property("wordMode").toBool());
            eval("office.command('InsertPagebreak')");
            QTRY_COMPARE(eval("office.pageCount").toInt(), 2);
            eval("office.goToPage(1)");
            QCOMPARE(eval("office.page").toInt(), 1);
            eval("pageDialog.open()");
            QTRY_VERIFY(eval("pageDialog.opened").toBool());
            QTest::keyClick(window, Qt::Key_2);
            auto *pFooter = eval("pageDialog.footer").value<QQuickItem *>();
            QVERIFY(pFooter);
            QQuickItem *goButton = nullptr;
            for (auto *child : pFooter->childItems())
                if (child->property("primary").toBool()) goButton = child;
            QVERIFY(goButton);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              goButton->mapToScene(goButton->boundingRect().center()).toPoint());
            QTRY_VERIFY(!eval("pageDialog.visible").toBool());
            QCOMPARE(eval("office.page").toInt(), 2);
            eval("office.goToPage(1)");
            eval("pageDialog.open()");
            QTRY_VERIFY(eval("pageDialog.opened").toBool());
            QTest::keyClick(window, Qt::Key_2);
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_VERIFY(!eval("pageDialog.visible").toBool());
            QCOMPARE(eval("office.page").toInt(), 2);

            eval("flashText = ''");
            eval("scaleDialog.open()");
            QTRY_VERIFY(eval("scaleDialog.opened").toBool());
            QTest::keyClick(window, Qt::Key_1);
            QTest::keyClick(window, Qt::Key_5);
            QTest::keyClick(window, Qt::Key_0);
            auto *sFooter = eval("scaleDialog.footer").value<QQuickItem *>();
            QVERIFY(sFooter);
            QQuickItem *resizeButton = nullptr;
            for (auto *child : sFooter->childItems())
                if (child->property("primary").toBool()) resizeButton = child;
            QVERIFY(resizeButton);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              resizeButton->mapToScene(resizeButton->boundingRect().center()).toPoint());
            QTRY_VERIFY(!eval("scaleDialog.visible").toBool());
            QCOMPARE(eval("scaleBox.value").toInt(), 150);
            QVERIFY(!eval("flashText").toString().isEmpty());

            // Error dialog must keep focus and close on Escape after failed insertTable.
            eval("insertTable(0, 3)");
            QTRY_VERIFY(eval("errorDialog.visible").toBool());
            QVERIFY(!eval("office.activeFocus").toBool());
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!eval("errorDialog.visible").toBool());
            eval("office.insertTable(2, 2)");
            QTRY_VERIFY(eval("office.inTable").toBool());
        }
        for (int width : {1130, 1040, 1000, 950, 860, 760, 730, 480}) {
            window->resize(width, 600);
            capture(QString::number(width));
            const auto used = eval("panels.children[0].implicitWidth").toDouble();
            const auto available = eval("panels.width").toDouble();
            QVERIFY2(used > 0 && used <= available + 1,
                     qPrintable(QString("At %1 the ribbon uses %2 of %3").arg(width).arg(used).arg(available)));
        }
        QTest::keyClick(window, Qt::Key_F1, Qt::ControlModifier);
        QTRY_VERIFY(window->property("collapsed").toBool());
        QTest::keyClick(window, Qt::Key_F1, Qt::ControlModifier);
        QTRY_VERIFY(!window->property("collapsed").toBool());
        eval("fileMenu.open()");
        capture("file");
        eval("fileMenu.close()");
        const QString ref = qEnvironmentVariable("OPENWORDS_REFERENCE_DIR");
        if (!ref.isEmpty() && window->property("wordMode").toBool()) {
            window->resize(1000, 700);
            auto *office = eval("office").value<QObject *>();
            QVERIFY(office);
            bool inserted = false;
            QVERIFY(QMetaObject::invokeMethod(office, "insertImage", Q_RETURN_ARG(bool, inserted),
                                             Q_ARG(QUrl, QUrl::fromLocalFile(ref + "/picture.png"))));
            QVERIFY(inserted);
            QTRY_VERIFY(eval("pictureTab.visible").toBool());
            eval("goTab('picture')");
            capture("picture");
            eval("scaleDialog.open()");
            capture("scale");
            eval("scaleDialog.reject()");
        }
        // Save As / Export PDF file selections must clear when switching to an untitled draft.
        eval("currentUrl = 'file:///C:/temp/previous.docx'");
        eval("saveDialog.selectedFile = currentUrl");
        eval("pdfDialog.selectedFile = 'file:///C:/temp/previous.pdf'");
        eval("newHtmlDocument()");
        QCOMPARE(eval("saveDialog.selectedFiles.length").toInt(), 0);
        QVERIFY(!eval("saveDialog.selectedFile.toString()").toString().contains("previous"));
        QCOMPARE(eval("pdfDialog.selectedFiles.length").toInt(), 0);
        QVERIFY(!eval("pdfDialog.selectedFile.toString()").toString().contains("previous"));

        window->resize(930, 620);
        eval("editor.text = 'A short draft with a second draft.'");

        // HTML formatting actions must preserve existing font properties, FormatBox index must stay synced.
        eval("editor.select(2, 7)");
        eval("familyBox.chosen('Consolas')");
        eval("applyFontSize(24)");
        eval("boldAction.trigger()");
        eval("italicAction.trigger()");
        eval("underlineAction.trigger()");
        eval("strikeAction.trigger()");
        QCOMPARE(eval("editor.cursorSelection.font.family").toString(), QString("Consolas"));
        QCOMPARE(eval("editor.cursorSelection.font.pointSize").toInt(), 24);
        QVERIFY(eval("editor.cursorSelection.font.bold").toBool());
        QVERIFY(eval("editor.cursorSelection.font.italic").toBool());
        QVERIFY(eval("editor.cursorSelection.font.underline").toBool());
        QVERIFY(eval("editor.cursorSelection.font.strikeout").toBool());
        eval("editor.cursorSelection.color = '#2162ce'");
        QCOMPARE(eval("inkFor('Color', '#db3948').toString()").toString(), QString("#2162ce"));

        eval("sizeBox.currentIndex = 7; sizeBox.activated(7)");
        QCOMPARE(eval("sizeBox.currentIndex").toInt(), 7);
        eval("editor.select(8, 13)");
        QCOMPARE(eval("sizeBox.currentIndex").toInt(), 4);

        // Hidden contextual entries must not leave empty space at the bottom of editMenu.
        eval("editMenu.open()");
        QTRY_VERIFY(eval("editMenu.opened").toBool());
        QVERIFY2(eval("editMenu.contentHeight").toDouble() <= 280,
                 qPrintable(QString("editMenu contentHeight=%1").arg(eval("editMenu.contentHeight").toDouble())));
        eval("editMenu.close()");
        eval("editor.cursorPosition = 0");
        eval("markHtmlClean()");
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(window->property("searching").toBool());
        eval("query.text = 'draft'");
        eval("find(false)");
        QCOMPARE(eval("editor.selectedText").toString(), QString("draft"));
        capture("html");
        eval("toggleFind()");
        eval("editor.insert(editor.length, '!')");
        QTRY_VERIFY(window->property("modified").toBool());
        eval("confirmThen(newHtmlDocument)");
        QVERIFY(eval("unsavedDialog.visible").toBool());
        capture("unsaved");
        eval("unsavedDialog.reject()");
        QVERIFY(window->property("modified").toBool());
        eval("confirmThen(newHtmlDocument)");
        QTRY_VERIFY(eval("unsavedDialog.opened").toBool());
        auto *footer = eval("unsavedDialog.footer").value<QObject *>();
        QVERIFY(footer);
        auto *discard = footer->findChild<QQuickItem *>("discardChanges");
        QVERIFY(discard);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          discard->mapToScene(discard->boundingRect().center()).toPoint());
        QTRY_VERIFY(!eval("unsavedDialog.visible").toBool());
        QCOMPARE(eval("editor.length").toInt(), 0);
        QVERIFY(!window->property("modified").toBool());
        eval("focusDocument()");
        QTest::keyClick(window, Qt::Key_A);
        QTRY_VERIFY(window->property("modified").toBool());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!window->property("modified").toBool());
        eval("showError('Could not open the document', 'Choose a readable file.')");
        capture("error");
        eval("errorDialog.accept()");
    }
};
QTEST_MAIN(UiTest)
#include "ui_test.moc"
