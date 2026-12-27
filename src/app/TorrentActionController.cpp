// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/TorrentActionController.h"

#include "features/disclaimer/DisclaimerDialog.h"
#include "shared/ui/FluentDialogs.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QStandardPaths>
#include <QUrl>

namespace btsearcher {
namespace {

bool isInvalidFileNameChar(QChar ch) noexcept {
    switch (ch.unicode()) {
    case '\\':
    case '/':
    case ':':
    case '*':
    case '?':
    case '"':
    case '<':
    case '>':
    case '|':
    case '\r':
    case '\n':
    case '\t':
        return true;
    default:
        return false;
    }
}

QString sanitizeFileName(const QString& title) {
    QString clean;
    const QString trimmed = title.trimmed();
    clean.reserve(trimmed.size());
    bool lastWasBad = false;
    for (const QChar ch : trimmed) {
        if (isInvalidFileNameChar(ch)) {
            if (!lastWasBad) {
                clean.append(QLatin1Char('_'));
                lastWasBad = true;
            }
        } else {
            clean.append(ch);
            lastWasBad = false;
        }
    }
    if (clean.size() > 120) {
        clean.truncate(120);
    }
    if (clean.isEmpty()) {
        clean = QStringLiteral("download");
    }
    if (!clean.endsWith(QLatin1String(".torrent"), Qt::CaseInsensitive)) {
        clean += QStringLiteral(".torrent");
    }
    return clean;
}

} // namespace

TorrentActionController::TorrentActionController(AppContext& context, QWidget* hostWidget, QObject* parent)
    : QObject(parent), m_context(context), m_host(hostWidget) {}

QString TorrentActionController::resolveMagnetUri(const TorrentResult& item) {
    if (!item.magnetUri.trimmed().isEmpty()) {
        return item.magnetUri.trimmed();
    }
    if (!item.infoHash.trimmed().isEmpty()) {
        return buildMagnetUri(item.infoHash, item.title);
    }
    return {};
}

void TorrentActionController::copyMagnet(const TorrentResult& item) {
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(), tr("copy this magnet link"), m_host)) {
        return;
    }

    if (!resolveMagnetUri(item).isEmpty()) {
        executeCopyMagnet(item);
        return;
    }

    emit statusMessage(
        tr("Resolving magnet link from %1...").arg(localizedSiteDisplayName(item.providerId, item.providerName)));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                const QString msg = tr("Failed to resolve magnet link: %1").arg(resolved.error());
                showWarningToast(m_host, tr("Copy Magnet"), msg);
                announceAccessibility(m_host, msg);
                return;
            }
            emit resultUpdated(*resolved);
            executeCopyMagnet(*resolved);
        });
}

void TorrentActionController::copyMagnetsBatch(const QList<TorrentResult>& items, const QString& groupLabel) {
    QStringList magnets;
    magnets.reserve(items.size());
    for (const TorrentResult& item : items) {
        if (const QString uri = resolveMagnetUri(item); !uri.isEmpty() && !magnets.contains(uri)) {
            magnets.append(uri);
        }
    }
    if (magnets.isEmpty()) {
        const QString msg = tr("No magnet links are available for the selected items.");
        showWarningToast(m_host, tr("Copy Magnet"), msg);
        announceAccessibility(m_host, msg);
        return;
    }

    const int magnetCount = static_cast<int>(magnets.size());
    const QString actionText = groupLabel.isEmpty()
                                   ? tr("copy %n magnet link(s)", "", magnetCount)
                                   : tr("copy %n magnet link(s) from \"%1\"", "", magnetCount).arg(groupLabel);
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(), actionText, m_host)) {
        return;
    }

    if (QClipboard* clipboard = QApplication::clipboard(); clipboard != nullptr) {
        clipboard->setText(magnets.join(QLatin1Char('\n')));
    }

    if (groupLabel.isEmpty()) {
        emit statusMessage(tr("Copied %n magnet link(s) to clipboard.", "", magnetCount));
    } else {
        emit statusMessage(tr("Copied %n magnet link(s) from \"%1\".", "", magnetCount).arg(groupLabel));
    }
}

void TorrentActionController::openInClient(const TorrentResult& item) {
    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(),
                                                  tr("open this magnet link in your BitTorrent client"), m_host)) {
        return;
    }

    if (!resolveMagnetUri(item).isEmpty()) {
        executeOpenClient(item);
        return;
    }

    emit statusMessage(
        tr("Resolving magnet link from %1...").arg(localizedSiteDisplayName(item.providerId, item.providerName)));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                const QString msg = tr("Failed to resolve magnet link: %1").arg(resolved.error());
                showWarningToast(m_host, tr("Open in BT Client"), msg);
                announceAccessibility(m_host, msg);
                return;
            }
            emit resultUpdated(*resolved);
            executeOpenClient(*resolved);
        });
}

void TorrentActionController::downloadTorrent(const TorrentResult& item) {
    if (item.isDirectDownload) {
        const QUrl directUrl(item.torrentDownloadUrl.trimmed());
        if (!directUrl.isValid() || directUrl.scheme().isEmpty()) {
            openDetailUrl(item);
            return;
        }
        if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(),
                                                      tr("open this direct download link"), m_host)) {
            return;
        }
        QDesktopServices::openUrl(directUrl);
        emit statusMessage(tr("Opened direct download link in browser."));
        return;
    }

    if (!DisclaimerDialog::confirmCompliantAction(m_context.disclaimerService(), tr("download this .torrent file"),
                                                  m_host)) {
        return;
    }

    if (!item.torrentDownloadUrl.trimmed().isEmpty()) {
        executeDownloadTorrent(item);
        return;
    }

    emit statusMessage(
        tr("Resolving .torrent link from %1...").arg(localizedSiteDisplayName(item.providerId, item.providerName)));
    m_context.searchOrchestrator().resolveResultDetails(
        item, m_context.settings(), this, [this](std::expected<TorrentResult, QString> resolved) {
            if (!resolved.has_value()) {
                const QString msg = tr("Failed to resolve download link: %1").arg(resolved.error());
                showWarningToast(m_host, tr("Download .torrent"), msg);
                announceAccessibility(m_host, msg);
                return;
            }
            emit resultUpdated(*resolved);
            executeDownloadTorrent(*resolved);
        });
}

void TorrentActionController::openDetailUrl(const TorrentResult& item) {
    const QUrl url(item.detailUrl.trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        return;
    }
    QDesktopServices::openUrl(url);
}

void TorrentActionController::toggleFavorite(const TorrentResult& item) {
    auto& repo = m_context.libraryRepository();
    const bool currentlyFav = repo.isFavorite(item.id);
    if (currentlyFav) {
        if (auto res = repo.removeFavorite(item.id); !res.has_value()) {
            const QString msg = tr("Failed to remove favorite: %1").arg(res.error());
            showErrorToast(m_host, tr("Favorites"), msg);
            announceAccessibility(m_host, msg);
            return;
        }
        emit favoriteChanged(item.id, false);
        emit statusMessage(tr("Removed from favorites."));
    } else {
        if (auto res = repo.addFavorite(item); !res.has_value()) {
            const QString msg = tr("Failed to add favorite: %1").arg(res.error());
            showErrorToast(m_host, tr("Favorites"), msg);
            announceAccessibility(m_host, msg);
            return;
        }
        emit favoriteChanged(item.id, true);
        emit statusMessage(tr("Added to favorites."));
    }
}

void TorrentActionController::executeCopyMagnet(const TorrentResult& item) {
    const QString magnet = resolveMagnetUri(item);
    if (magnet.isEmpty()) {
        const QString msg = tr("No magnet link or InfoHash is available for this item.");
        showWarningToast(m_host, tr("Copy Magnet"), msg);
        announceAccessibility(m_host, msg);
        return;
    }
    if (QClipboard* clipboard = QApplication::clipboard(); clipboard != nullptr) {
        clipboard->setText(magnet);
    }
    emit statusMessage(tr("Magnet link copied to clipboard."));
}

void TorrentActionController::executeOpenClient(const TorrentResult& item) {
    const QString magnet = resolveMagnetUri(item);
    if (magnet.isEmpty()) {
        const QString msg = tr("No magnet link or InfoHash is available for this item.");
        showWarningToast(m_host, tr("Open in BT Client"), msg);
        announceAccessibility(m_host, msg);
        return;
    }
    if (!QDesktopServices::openUrl(QUrl(magnet))) {
        const QString msg = tr("Could not launch an external BitTorrent client for this magnet link.");
        showWarningToast(m_host, tr("Open in BT Client"), msg);
        announceAccessibility(m_host, msg);
    } else {
        emit statusMessage(tr("Opened magnet link in external BitTorrent client."));
    }
}

void TorrentActionController::executeDownloadTorrent(const TorrentResult& item) {
    if (item.torrentDownloadUrl.trimmed().isEmpty()) {
        const QString msg = tr("No direct .torrent download URL is available for this item.");
        showWarningToast(m_host, tr("Download .torrent"), msg);
        announceAccessibility(m_host, msg);
        return;
    }

    emit statusMessage(tr("Downloading .torrent file..."));
    m_context.searchOrchestrator().downloadTorrentFile(
        item, m_context.settings(), this, [this, title = item.title](std::expected<QByteArray, QString> data) {
            if (!data.has_value()) {
                const QString msg = tr("Failed to download .torrent file: %1").arg(data.error());
                showErrorToast(m_host, tr("Download .torrent"), msg);
                announceAccessibility(m_host, msg);
                emit statusMessage(tr("Torrent download failed."));
                return;
            }

            QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (defaultDir.isEmpty()) {
                defaultDir = QDir::homePath();
            }
            const QString suggestedPath = QDir(defaultDir).filePath(sanitizeFileName(title));

            const QString savePath = QFileDialog::getSaveFileName(m_host, tr("Save Torrent File"), suggestedPath,
                                                                  tr("BitTorrent Files (*.torrent);;All Files (*)"));
            if (savePath.isEmpty()) {
                emit statusMessage(tr("Save cancelled."));
                return;
            }

            QFile outFile(savePath);
            if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                const QString msg = tr("Could not write file: %1").arg(outFile.errorString());
                showErrorToast(m_host, tr("Save Torrent File"), msg);
                announceAccessibility(m_host, msg);
                return;
            }
            outFile.write(*data);
            outFile.close();
            emit statusMessage(tr("Saved .torrent file to %1").arg(savePath));
        });
}

} // namespace btsearcher
