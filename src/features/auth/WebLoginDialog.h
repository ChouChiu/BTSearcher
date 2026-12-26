// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QDialog>
#include <QList>
#include <QNetworkCookie>
#include <QString>
#include <QUrl>

class QLabel;
class QLineEdit;
class QPushButton;
class QWebEnginePage;
class QWebEngineProfile;
class QWebEngineView;

namespace btsearcher {

class WebLoginDialog : public QDialog {
    Q_OBJECT

public:
    explicit WebLoginDialog(
        const QUrl& loginUrl,
        const QString& targetDomain,
        const QString& sessionCookieHint = QStringLiteral("bb_session"),
        QWidget* parent = nullptr
    );
    ~WebLoginDialog() override;

    [[nodiscard]] QList<QNetworkCookie> capturedCookies() const;
    [[nodiscard]] QString capturedCookieHeader() const;
    [[nodiscard]] bool hasSessionCookie() const noexcept;

private:
    void onCookieAdded(const QNetworkCookie& cookie);
    void onCookieRemoved(const QNetworkCookie& cookie);
    void updateStatusBanner();
    [[nodiscard]] bool domainMatchesTarget(const QString& cookieDomain) const;

    QString m_targetDomain;
    QString m_sessionCookieHint;
    QList<QNetworkCookie> m_capturedCookies;
    bool m_sessionCookieCaptured = false;

    QWebEngineProfile* m_profile = nullptr;
    QWebEnginePage* m_page = nullptr;
    QWebEngineView* m_view = nullptr;
    QLineEdit* m_urlBar = nullptr;
    QLabel* m_statusBanner = nullptr;
    QPushButton* m_backButton = nullptr;
    QPushButton* m_reloadButton = nullptr;
    QPushButton* m_acceptButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
};

} // namespace btsearcher
