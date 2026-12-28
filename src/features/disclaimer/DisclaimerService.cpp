// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerService.h"

#include <SQLiteCpp/Statement.h>

namespace btsearcher {
namespace {

constexpr const char* kVersionKey = "disclaimer_version";
constexpr const char* kAcceptedAtKey = "disclaimer_accepted_at";

std::expected<void, QString> upsertAppState(SQLite::Database& db, const char* key, const QString& value,
                                            const QString& updatedAtIso) {
    try {
        SQLite::Statement query(db, R"SQL(
            INSERT INTO app_state (key, value, updated_at)
            VALUES (?, ?, ?)
            ON CONFLICT(key) DO UPDATE SET
                value = excluded.value,
                updated_at = excluded.updated_at
        )SQL");
        query.bind(1, key);
        query.bind(2, value.toStdString());
        query.bind(3, updatedAtIso.toStdString());
        query.exec();
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(QStringLiteral("Failed to write app_state '%1': %2")
                                   .arg(QString::fromLatin1(key), QString::fromUtf8(ex.what())));
    }
}

} // namespace

DisclaimerService::DisclaimerService(AppDatabase& db) : m_db(db) {}

bool DisclaimerService::isAccepted() const {
    const QString versionStr = readStateValue(QString::fromLatin1(kVersionKey));
    if (versionStr.isEmpty()) {
        return false;
    }

    bool ok = false;
    const int version = versionStr.toInt(&ok);
    return ok && version >= kCurrentDisclaimerVersion;
}

QDateTime DisclaimerService::acceptedAt() const {
    const QString raw = readStateValue(QString::fromLatin1(kAcceptedAtKey));
    if (raw.isEmpty()) {
        return {};
    }

    QDateTime dt = QDateTime::fromString(raw, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(raw, Qt::ISODate);
    }
    return dt;
}

std::expected<void, QString> DisclaimerService::recordAcceptance() {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    SQLite::Database& db = m_db.database();
    const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    if (auto res = upsertAppState(db, kVersionKey, QString::number(kCurrentDisclaimerVersion), nowIso);
        !res.has_value()) {
        return res;
    }

    if (auto res = upsertAppState(db, kAcceptedAtKey, nowIso, nowIso); !res.has_value()) {
        return res;
    }

    return {};
}

std::expected<void, QString> DisclaimerService::resetAcceptance() {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    try {
        SQLite::Statement query(m_db.database(), "DELETE FROM app_state WHERE key IN (?, ?)");
        query.bind(1, kVersionKey);
        query.bind(2, kAcceptedAtKey);
        query.exec();
    } catch (const std::exception& ex) {
        return std::unexpected(
            QStringLiteral("Failed to reset disclaimer state: %1").arg(QString::fromUtf8(ex.what())));
    }

    m_actionReminderSuppressedForSession = false;
    return {};
}

bool DisclaimerService::isActionReminderSuppressedForSession() const {
    return m_actionReminderSuppressedForSession;
}

void DisclaimerService::setActionReminderSuppressedForSession(bool suppressed) {
    m_actionReminderSuppressedForSession = suppressed;
}

QString DisclaimerService::fullDisclaimerText() {
    return tr("IMPORTANT LEGAL DISCLAIMER AND TERMS OF USE\n"
              "\n"
              "Please read the following terms carefully before using BTSearcher:\n"
              "\n"
              "1. Search Aggregator Only\n"
              "BTSearcher is a metadata and BitTorrent search aggregator only. It does not host, "
              "store, upload, or distribute any media files, software, torrent files, or copyrighted "
              "content. All search results originate from third-party websites configured by the user.\n"
              "\n"
              "2. Legally Authorized Content Only\n"
              "You MUST only search for, access, and obtain content that you are legally entitled "
              "and authorized to access under all applicable laws and copyright regulations (such as "
              "public domain materials, open-source software, Creative Commons releases, or content "
              "for which you hold a valid license or permission).\n"
              "\n"
              "3. 24-Hour Deletion Requirement\n"
              "Any files obtained or downloaded for technical evaluation, study, or research purposes "
              "MUST be permanently deleted within 24 hours of download. Do not use any obtained "
              "material for commercial purposes or unauthorized redistribution.\n"
              "\n"
              "4. Sole User Responsibility\n"
              "You bear sole and exclusive legal responsibility for your queries, downloads, and any "
              "actions taken with magnet links or torrent files. The authors and contributors of "
              "BTSearcher assume no liability for any misuse or violation of applicable laws.\n"
              "\n"
              "5. Open-Source License & No Warranty\n"
              "BTSearcher is free software licensed under the GNU Affero General Public License v3.0 "
              "(GNU AGPL v3.0). It is provided \"AS IS\", without warranty of any kind, express or "
              "implied.");
}

QString DisclaimerService::shortBannerText() {
    return tr("Legal Notice: Only search and access legally authorized content, and delete any "
              "downloaded files within 24 hours.");
}

QString DisclaimerService::readStateValue(const QString& key) const {
    if (!m_db.isOpen()) {
        return {};
    }

    try {
        SQLite::Statement query(m_db.database(), "SELECT value FROM app_state WHERE key = ? LIMIT 1");
        query.bind(1, key.toStdString());
        if (!query.executeStep()) {
            return {};
        }
        return QString::fromUtf8(query.getColumn(0).getString());
    } catch (const std::exception&) {
        return {};
    }
}

} // namespace btsearcher
