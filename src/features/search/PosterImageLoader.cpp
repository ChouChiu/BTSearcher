// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/PosterImageLoader.h"

#include <QUrl>

#include <utility>

namespace btsearcher {

PosterImageLoader::PosterImageLoader(QSize targetSize, int maxCacheEntries, QObject* parent)
    : QObject(parent), m_targetSize(targetSize), m_maxCacheEntries(maxCacheEntries) {}

void PosterImageLoader::setHttpClient(HttpClient* http) noexcept {
    m_http = http;
}

void PosterImageLoader::cancel() {
    ++m_generation;
    m_activeUrl.clear();
}

void PosterImageLoader::load(const QString& posterUrl, LoadedCallback onLoaded) {
    if (!onLoaded) {
        return;
    }

    if (posterUrl.isEmpty()) {
        cancel();
        onLoaded(QPixmap());
        return;
    }

    if (const auto cached = m_cache.constFind(posterUrl); cached != m_cache.constEnd()) {
        m_activeUrl = posterUrl;
        onLoaded(cached.value());
        return;
    }

    if (posterUrl == m_activeUrl) {
        return;
    }

    if (m_http == nullptr) {
        onLoaded(QPixmap());
        return;
    }

    const QUrl url(posterUrl);
    if (!url.isValid() || url.scheme().isEmpty()) {
        onLoaded(QPixmap());
        return;
    }

    ++m_generation;
    const quint64 generation = m_generation;
    m_activeUrl = posterUrl;

    RequestOptions options;
    options.timeoutMs = 10000;
    options.followRedirects = true;

    m_http->get(url, options, this,
                [this, generation, posterUrl, cb = std::move(onLoaded)](std::expected<HttpResponse, QString> response) {
                    if (generation != m_generation) {
                        return;
                    }
                    if (!response.has_value() || !response->isSuccess() || response->body.isEmpty()) {
                        cb(QPixmap());
                        return;
                    }
                    QPixmap pixmap;
                    if (!pixmap.loadFromData(response->body)) {
                        cb(QPixmap());
                        return;
                    }
                    const QPixmap scaled = pixmap.scaled(m_targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    if (m_cache.size() >= m_maxCacheEntries) {
                        m_cache.clear();
                    }
                    m_cache.insert(posterUrl, scaled);
                    cb(scaled);
                });
}

} // namespace btsearcher
