// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/storage/AppDatabase.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QString>

#include <expected>

namespace btsearcher {

class DisclaimerService {
    Q_DECLARE_TR_FUNCTIONS(DisclaimerService)

public:
    static constexpr int kCurrentDisclaimerVersion = 1;

    explicit DisclaimerService(AppDatabase& db);

    [[nodiscard]] bool isAccepted() const;
    [[nodiscard]] QDateTime acceptedAt() const;
    [[nodiscard]] std::expected<void, QString> recordAcceptance();
    [[nodiscard]] std::expected<void, QString> resetAcceptance();

    [[nodiscard]] bool isActionReminderSuppressedForSession() const;
    void setActionReminderSuppressedForSession(bool suppressed);

    [[nodiscard]] static QString fullDisclaimerText();
    [[nodiscard]] static QString shortBannerText();

private:
    [[nodiscard]] QString readStateValue(const QString& key) const;

    AppDatabase& m_db;
    bool m_actionReminderSuppressedForSession = false;
};

} // namespace btsearcher
