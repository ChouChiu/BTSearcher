// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/disclaimer/DisclaimerService.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace btsearcher {
namespace {

constexpr QLatin1StringView kVersionKey{"disclaimer_version"};
constexpr QLatin1StringView kAcceptedAtKey{"disclaimer_accepted_at"};

std::expected<void, QString> upsertAppState(QSqlDatabase& db, const QString& key, const QString& value,
                                            const QString& updatedAtIso) {
    QSqlQuery query(db);
    query.prepare(QStringLiteral(R"SQL(
        INSERT INTO app_state (key, value, updated_at)
        VALUES (:key, :value, :updated_at)
        ON CONFLICT(key) DO UPDATE SET
            value = excluded.value,
            updated_at = excluded.updated_at
    )SQL"));
    query.bindValue(QStringLiteral(":key"), key);
    query.bindValue(QStringLiteral(":value"), value);
    query.bindValue(QStringLiteral(":updated_at"), updatedAtIso);

    if (!query.exec()) {
        return std::unexpected(QStringLiteral("Failed to write app_state '%1': %2").arg(key, query.lastError().text()));
    }
    return {};
}

} // namespace

DisclaimerService::DisclaimerService(AppDatabase& db) : m_db(db) {}

bool DisclaimerService::isAccepted() const {
    const QString versionStr = readStateValue(QString(kVersionKey));
    if (versionStr.isEmpty()) {
        return false;
    }

    bool ok = false;
    const int version = versionStr.toInt(&ok);
    return ok && version >= kCurrentDisclaimerVersion;
}

QDateTime DisclaimerService::acceptedAt() const {
    const QString raw = readStateValue(QString(kAcceptedAtKey));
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

    QSqlDatabase db = m_db.database();
    const QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    if (auto res = upsertAppState(db, QString(kVersionKey), QString::number(kCurrentDisclaimerVersion), nowIso);
        !res.has_value()) {
        return res;
    }

    if (auto res = upsertAppState(db, QString(kAcceptedAtKey), nowIso, nowIso); !res.has_value()) {
        return res;
    }

    return {};
}

std::expected<void, QString> DisclaimerService::resetAcceptance() {
    if (!m_db.isOpen()) {
        return std::unexpected(QStringLiteral("Database is not open"));
    }

    QSqlDatabase db = m_db.database();
    QSqlQuery query(db);
    query.prepare(QStringLiteral("DELETE FROM app_state WHERE key IN (:version_key, :accepted_at_key)"));
    query.bindValue(QStringLiteral(":version_key"), QString(kVersionKey));
    query.bindValue(QStringLiteral(":accepted_at_key"), QString(kAcceptedAtKey));

    if (!query.exec()) {
        return std::unexpected(QStringLiteral("Failed to reset disclaimer state: %1").arg(query.lastError().text()));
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
              "You bear sole and exclusive legal responsibility for your queries, downloads, account "
              "usage on third-party sites, and any actions taken with magnet links or torrent files. "
              "The authors and contributors of BTSearcher assume no liability for any misuse or "
              "violation of applicable laws.\n"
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

    QSqlQuery query(m_db.database());
    query.prepare(QStringLiteral("SELECT value FROM app_state WHERE key = :key LIMIT 1"));
    query.bindValue(QStringLiteral(":key"), key);
    if (!query.exec() || !query.next()) {
        return {};
    }
    return query.value(0).toString();
}

} // namespace btsearcher
