#include "files.h"

#include <QFile>
#include <QSaveFile>
#include <QStringDecoder>

bool Files::fail(const QString &reason)
{
    message = reason;
    emit errorChanged();
    return false;
}

bool Files::validate(const QUrl &url)
{
    if (!message.isEmpty()) {
        message.clear();
        emit errorChanged();
    }
    if (!url.isLocalFile() || !url.fileName().endsWith(".html", Qt::CaseInsensitive))
        return fail(tr("Choose a local file ending in .html."));
    return true;
}

QString Files::read(const QUrl &url)
{
    if (!validate(url))
        return {};
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) {
        fail(file.errorString());
        return {};
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        fail(file.errorString());
        return {};
    }
    QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    const QString html = decode(bytes);
    if (decode.hasError()) {
        fail(tr("This file contains invalid UTF-8 text."));
        return {};
    }
    return html;
}

bool Files::write(const QUrl &url, const QString &html)
{
    if (!validate(url))
        return false;
    QSaveFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly))
        return fail(file.errorString());
    const auto bytes = html.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit())
        return fail(file.errorString());
    return true;
}
