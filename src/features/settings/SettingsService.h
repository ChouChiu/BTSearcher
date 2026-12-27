// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"
#include "shared/security/CredentialStore.h"

#include <QList>
#include <QObject>
#include <QString>

namespace btsearcher {

class SettingsService : public QObject {
    Q_OBJECT

public:
    explicit SettingsService(CredentialStore& credentials, QString customIniPath = {}, QObject* parent = nullptr);
    ~SettingsService() override = default;

    [[nodiscard]] static QList<SiteConfig> defaultSiteConfigs();

    AppSettings load();
    void save(const AppSettings& settings);
    [[nodiscard]] AppSettings current() const;

    void applyProxy(HttpClient& http) const;

signals:
    void settingsChanged(const AppSettings& settings);

private:
    void writeOrDeleteSecret(const QString& key, const QString& value);
    [[nodiscard]] QString readSecretOrEmpty(const QString& key) const;
    [[nodiscard]] static QString torznabApiKeySecret(const QString& siteId);

    CredentialStore& m_credentials;
    QString m_customIniPath;
    AppSettings m_current;
};

} // namespace btsearcher
