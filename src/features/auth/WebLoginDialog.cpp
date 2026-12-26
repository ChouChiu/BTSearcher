// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/WebLoginDialog.h"

#include "shared/net/SiteCookieJar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace btsearcher {

WebLoginDialog::WebLoginDialog(
    const QUrl& loginUrl,
    const QString& targetDomain,
    const QString& sessionCookieHint,
    QWidget* parent
)
    : QDialog(parent)
    , m_targetDomain(SiteCookieJar::normalizeDomain(targetDomain))
    , m_sessionCookieHint(sessionCookieHint.trimmed()) {
    if (m_targetDomain.isEmpty()) {
        m_targetDomain = SiteCookieJar::normalizeDomain(loginUrl.host());
    }

    setWindowTitle(tr("Browser Login - %1").arg(m_targetDomain));
    setModal(true);
    resize(980, 720);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(8);

    auto* navLayout = new QHBoxLayout();
    m_backButton = new QPushButton(tr("Back"), this);
    m_reloadButton = new QPushButton(tr("Reload"), this);
    m_urlBar = new QLineEdit(loginUrl.toString(), this);
    m_urlBar->setReadOnly(true);

    navLayout->addWidget(m_backButton);
    navLayout->addWidget(m_reloadButton);
    navLayout->addWidget(m_urlBar, 1);
    mainLayout->addLayout(navLayout);

    m_statusBanner = new QLabel(this);
    m_statusBanner->setWordWrap(true);
    m_statusBanner->setContentsMargins(10, 8, 10, 8);
    mainLayout->addWidget(m_statusBanner);

    // Off-the-record isolated profile without QObject parent so destructor controls exact teardown order.
    m_profile = new QWebEngineProfile();
    m_page = new QWebEnginePage(m_profile);
    m_view = new QWebEngineView(this);
    m_view->setPage(m_page);
    mainLayout->addWidget(m_view, 1);

    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    m_acceptButton = new QPushButton(tr("Use Captured Session"), this);
    m_acceptButton->setEnabled(false);
    m_cancelButton = new QPushButton(tr("Cancel"), this);
    buttonLayout->addWidget(m_acceptButton);
    buttonLayout->addWidget(m_cancelButton);
    mainLayout->addLayout(buttonLayout);

    if (QWebEngineCookieStore* store = m_profile->cookieStore()) {
        connect(store, &QWebEngineCookieStore::cookieAdded, this, &WebLoginDialog::onCookieAdded);
        connect(store, &QWebEngineCookieStore::cookieRemoved, this, &WebLoginDialog::onCookieRemoved);
        store->loadAllCookies();
    }

    connect(m_backButton, &QPushButton::clicked, m_view, &QWebEngineView::back);
    connect(m_reloadButton, &QPushButton::clicked, m_view, &QWebEngineView::reload);
    connect(m_view, &QWebEngineView::urlChanged, this, [this](const QUrl& url) {
        if (m_urlBar) {
            m_urlBar->setText(url.toString());
        }
    });
    connect(m_acceptButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);

    updateStatusBanner();
    m_view->load(loginUrl);
}

WebLoginDialog::~WebLoginDialog() {
    if (m_profile && m_profile->cookieStore()) {
        disconnect(m_profile->cookieStore(), nullptr, this, nullptr);
    }
    if (m_view) {
        m_view->setPage(nullptr);
    }
    delete m_page;
    m_page = nullptr;
    delete m_profile;
    m_profile = nullptr;
}

QList<QNetworkCookie> WebLoginDialog::capturedCookies() const {
    return m_capturedCookies;
}

QString WebLoginDialog::capturedCookieHeader() const {
    QStringList pairs;
    pairs.reserve(m_capturedCookies.size());

    QSet<QByteArray> seenNames;
    for (const QNetworkCookie& cookie : m_capturedCookies) {
        if (cookie.name().isEmpty() || seenNames.contains(cookie.name())) {
            continue;
        }
        seenNames.insert(cookie.name());
        pairs.append(
            QString::fromUtf8(cookie.name())
            + QLatin1Char('=')
            + QString::fromUtf8(cookie.value())
        );
    }
    return pairs.join(QStringLiteral("; "));
}

bool WebLoginDialog::hasSessionCookie() const noexcept {
    return m_sessionCookieCaptured;
}

bool WebLoginDialog::domainMatchesTarget(const QString& cookieDomain) const {
    const QString normCookie = SiteCookieJar::normalizeDomain(cookieDomain);
    if (normCookie.isEmpty() || m_targetDomain.isEmpty()) {
        return false;
    }
    if (normCookie == m_targetDomain) {
        return true;
    }
    if (m_targetDomain.endsWith(QLatin1Char('.') + normCookie)) {
        return true;
    }
    if (normCookie.endsWith(QLatin1Char('.') + m_targetDomain)) {
        return true;
    }
    return false;
}

void WebLoginDialog::onCookieAdded(const QNetworkCookie& cookie) {
    if (cookie.name().isEmpty() || !domainMatchesTarget(cookie.domain())) {
        return;
    }

    const QString normDomain = SiteCookieJar::normalizeDomain(cookie.domain());
    bool replaced = false;
    for (QNetworkCookie& existing : m_capturedCookies) {
        if (existing.name() == cookie.name()
            && SiteCookieJar::normalizeDomain(existing.domain()) == normDomain
            && existing.path() == cookie.path()) {
            existing = cookie;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_capturedCookies.append(cookie);
    }

    if (!m_sessionCookieHint.isEmpty()
        && QString::fromUtf8(cookie.name()) == m_sessionCookieHint) {
        m_sessionCookieCaptured = true;
    }

    updateStatusBanner();
}

void WebLoginDialog::onCookieRemoved(const QNetworkCookie& cookie) {
    if (cookie.name().isEmpty() || !domainMatchesTarget(cookie.domain())) {
        return;
    }

    const QString normDomain = SiteCookieJar::normalizeDomain(cookie.domain());
    for (qsizetype i = m_capturedCookies.size() - 1; i >= 0; --i) {
        const QNetworkCookie& existing = m_capturedCookies.at(i);
        if (existing.name() == cookie.name()
            && SiteCookieJar::normalizeDomain(existing.domain()) == normDomain
            && existing.path() == cookie.path()) {
            m_capturedCookies.removeAt(i);
        }
    }

    if (!m_sessionCookieHint.isEmpty()) {
        m_sessionCookieCaptured = false;
        for (const QNetworkCookie& existing : m_capturedCookies) {
            if (QString::fromUtf8(existing.name()) == m_sessionCookieHint) {
                m_sessionCookieCaptured = true;
                break;
            }
        }
    }

    updateStatusBanner();
}

void WebLoginDialog::updateStatusBanner() {
    if (!m_statusBanner) {
        return;
    }

    if (m_acceptButton) {
        m_acceptButton->setEnabled(!m_capturedCookies.isEmpty());
        m_acceptButton->setDefault(m_sessionCookieCaptured);
    }

    if (m_sessionCookieCaptured) {
        m_statusBanner->setText(
            tr("Session cookie (%1) captured! Captured %2 cookie(s) for %3. Click \"Use Captured Session\" to save and close.")
                .arg(m_sessionCookieHint)
                .arg(m_capturedCookies.size())
                .arg(m_targetDomain)
        );
        m_statusBanner->setStyleSheet(QStringLiteral(
            "QLabel {"
            "  background-color: #1e4620;"
            "  color: #e8f5e9;"
            "  border: 1px solid #4caf50;"
            "  border-radius: 4px;"
            "  font-weight: bold;"
            "}"
        ));
    } else if (!m_capturedCookies.isEmpty()) {
        if (!m_sessionCookieHint.isEmpty()) {
            m_statusBanner->setText(
                tr("Captured %1 cookie(s) for %2. Waiting for session cookie (%3)...")
                    .arg(m_capturedCookies.size())
                    .arg(m_targetDomain, m_sessionCookieHint)
            );
        } else {
            m_statusBanner->setText(
                tr("Captured %1 cookie(s) for %2. Click \"Use Captured Session\" when finished signing in.")
                    .arg(m_capturedCookies.size())
                    .arg(m_targetDomain)
            );
        }
        m_statusBanner->setStyleSheet(QStringLiteral(
            "QLabel {"
            "  background-color: palette(alternate-base);"
            "  border: 1px solid palette(mid);"
            "  border-radius: 4px;"
            "}"
        ));
    } else {
        m_statusBanner->setText(
            tr("Sign in to %1 below. Matching cookies will be captured automatically in this isolated session.")
                .arg(m_targetDomain)
        );
        m_statusBanner->setStyleSheet(QStringLiteral(
            "QLabel {"
            "  background-color: palette(alternate-base);"
            "  border: 1px solid palette(mid);"
            "  border-radius: 4px;"
            "}"
        ));
    }
}

} // namespace btsearcher
