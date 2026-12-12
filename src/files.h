#pragma once

#include <QObject>
#include <QUrl>

class Files final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    QString error() const { return message; }
    Q_INVOKABLE QString name(const QUrl &url) const { return url.fileName(); }
    Q_INVOKABLE QString read(const QUrl &url);
    Q_INVOKABLE bool write(const QUrl &url, const QString &html);

signals:
    void errorChanged();

private:
    bool validate(const QUrl &url);
    bool fail(const QString &reason);
    QString message;
};
