// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/net/HttpClient.h"

#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QtTypes>

#include <functional>

namespace btsearcher {

class PosterImageLoader : public QObject {
    Q_OBJECT

public:
    using LoadedCallback = std::function<void(const QPixmap& pixmap)>;

    explicit PosterImageLoader(QSize targetSize, int maxCacheEntries = 64, QObject* parent = nullptr);

    void setHttpClient(HttpClient* http) noexcept;
    void cancel();
    void load(const QString& posterUrl, LoadedCallback onLoaded);

private:
    HttpClient* m_http = nullptr;
    QSize m_targetSize;
    int m_maxCacheEntries = 64;
    quint64 m_generation = 0;
    QString m_activeUrl;
    QHash<QString, QPixmap> m_cache;
};

} // namespace btsearcher
