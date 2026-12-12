#pragma once
#include <QQuickPaintedItem>
#include <memory>
#include <QTimer>
#include <QVariantAnimation>

class OfficeView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantMap formatting READ formatting NOTIFY formattingChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QRectF pageRect READ pageRect NOTIFY changed)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY changed)
    Q_PROPERTY(int page READ page NOTIFY changed)
    Q_PROPERTY(bool imageSelected READ imageSelected NOTIFY changed)
    Q_PROPERTY(bool inTable READ inTable NOTIFY changed)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY changed)
    Q_PROPERTY(double scrollX READ scrollX WRITE setScrollX NOTIFY changed)
    Q_PROPERTY(double scrollY READ scrollY WRITE setScrollY NOTIFY changed)
    Q_PROPERTY(double contentWidth READ contentWidth NOTIFY changed)
    Q_PROPERTY(double contentHeight READ contentHeight NOTIFY changed)
public:
    explicit OfficeView(QQuickItem *parent = nullptr);
    ~OfficeView() override;
    bool available() const;
    bool modified() const;
    QString error() const;
    QRectF pageRect() const;
    Q_INVOKABLE void goToPage(int number);
    Q_INVOKABLE void fitPage();
    int pageCount() const;
    int page() const;
    bool imageSelected() const;
    bool inTable() const;
    double zoom() const;
    double scrollX() const;
    double scrollY() const;
    double contentWidth() const;
    double contentHeight() const;
    void setZoom(double value);
    void setScrollX(double value);
    void setScrollY(double value);
    Q_INVOKABLE bool create();
    Q_INVOKABLE bool open(const QUrl &url);
    Q_INVOKABLE bool save(const QUrl &url);
    Q_INVOKABLE bool exportPdf(const QUrl &url);
    Q_INVOKABLE void closeDocument();
    Q_INVOKABLE bool command(const QString &name);
    Q_INVOKABLE bool setFontSize(int points);
    Q_INVOKABLE bool insertTable(int rows, int columns);
    Q_INVOKABLE bool insertImage(const QUrl &url);
    Q_INVOKABLE bool resizeImage(double factor);
    QVariantMap formatting() const;
    Q_INVOKABLE bool setFamily(const QString &family);
    Q_INVOKABLE bool setStyle(const QString &style);
    Q_INVOKABLE bool setColor(const QColor &color, bool highlight);
    Q_INVOKABLE bool findText(const QString &text, bool backwards);
    void paint(QPainter *) override;
signals:
    void changed();
    void formattingChanged();
    void searchMissed();
protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void updatePolish() override;
    void geometryChange(const QRectF &, const QRectF &) override;
    void keyPressEvent(QKeyEvent *) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery) const override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
private:
    struct State;
    std::unique_ptr<State> s;
    bool load(const QUrl &, bool blank);
    bool write(const QUrl &, bool pdf);
    bool dispatch(const QString &, const QByteArray &args = {});
    void pointer(QMouseEvent *, int type, int count);
    QTimer blink;
    QVariantAnimation scroll;
    bool caretOn = true;
    void resetBlink();
    void zoomAt(double value, QPointF anchor);
    void refresh();
};
