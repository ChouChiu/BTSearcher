// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/WebLoginDialog.h"

#include "shared/net/SiteCookieJar.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPushButton>
#include <QSet>
#include <QStyle>
#include <QVBoxLayout>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace btsearcher {
namespace {

class QuietWebEnginePage final : public QWebEnginePage {
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    void javaScriptConsoleMessage(
        JavaScriptConsoleMessageLevel,
        const QString&,
        int,
        const QString&
    ) override {}
};

QIcon themedIcon(const QString& name, QStyle::StandardPixmap fallback, const QWidget* widget) {
    QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull() && widget && widget->style()) {
        icon = widget->style()->standardIcon(fallback);
    }
    return icon;
}

void applyStatusPalette(QFrame* frame, QLabel* label, bool success) {
    if (!frame || !label) {
        return;
    }

    const QPalette base = frame->parentWidget()
        ? frame->parentWidget()->palette()
        : QApplication::palette();
    const bool isDark = base.color(QPalette::Window).lightnessF() < 0.5;

    QPalette pal = base;
    if (success) {
        const QColor bg = isDark
            ? QColor::fromHslF(135.0 / 360.0, 0.42, 0.24)
            : QColor::fromHslF(135.0 / 360.0, 0.48, 0.88);
        const QColor fg = isDark
            ? QColor::fromHslF(135.0 / 360.0, 0.55, 0.86)
            : QColor::fromHslF(135.0 / 360.0, 0.58, 0.22);
        pal.setColor(QPalette::Window, bg);
        pal.setColor(QPalette::WindowText, fg);
        pal.setColor(QPalette::Mid, fg);
    } else {
        pal.setColor(QPalette::Window, base.color(QPalette::AlternateBase));
        pal.setColor(QPalette::WindowText, base.color(QPalette::WindowText));
    }

    frame->setAutoFillBackground(true);
    frame->setPalette(pal);
    label->setPalette(pal);
}

} // namespace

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
    setWindowIcon(themedIcon(QStringLiteral("internet-web-browser"), QStyle::SP_DriveNetIcon, this));
    setModal(true);
    resize(980, 720);

    auto* mainLayout = new QVBoxLayout(this);

    auto* navLayout = new QHBoxLayout();
    m_backButton = new QPushButton(
        themedIcon(QStringLiteral("go-previous"), QStyle::SP_ArrowBack, this),
        tr("Back"),
        this
    );
    m_reloadButton = new QPushButton(
        themedIcon(QStringLiteral("view-refresh"), QStyle::SP_BrowserReload, this),
        tr("Reload"),
        this
    );
    m_urlBar = new QLineEdit(loginUrl.toString(), this);
    m_urlBar->setReadOnly(true);

    navLayout->addWidget(m_backButton);
    navLayout->addWidget(m_reloadButton);
    navLayout->addWidget(m_urlBar, 1);
    mainLayout->addLayout(navLayout);

    m_statusFrame = new QFrame(this);
    m_statusFrame->setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
    auto* statusLayout = new QHBoxLayout(m_statusFrame);
    statusLayout->setContentsMargins(10, 6, 10, 6);

    m_statusIconLabel = new QLabel(m_statusFrame);
    m_statusBanner = new QLabel(m_statusFrame);
    m_statusBanner->setWordWrap(true);
    statusLayout->addWidget(m_statusIconLabel, 0, Qt::AlignTop);
    statusLayout->addWidget(m_statusBanner, 1);
    mainLayout->addWidget(m_statusFrame);

    // Off-the-record isolated profile without QObject parent so destructor controls exact teardown order.
    m_profile = new QWebEngineProfile();
    m_capturedUserAgent = m_profile->httpUserAgent();
    m_page = new QuietWebEnginePage(m_profile);
    m_view = new QWebEngineView(this);
    m_view->setPage(m_page);
    mainLayout->addWidget(m_view, 1);

    m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_acceptButton = m_buttonBox->button(QDialogButtonBox::Ok);
    if (m_acceptButton) {
        m_acceptButton->setText(tr("Use Captured Session"));
        m_acceptButton->setIcon(themedIcon(QStringLiteral("dialog-ok-apply"), QStyle::SP_DialogApplyButton, this));
        m_acceptButton->setEnabled(false);
    }
    mainLayout->addWidget(m_buttonBox);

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
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateStatusBanner();
    m_view->load(loginUrl);
}

WebLoginDialog::~WebLoginDialog() {
    if (m_profile && m_profile->cookieStore()) {
        disconnect(m_profile->cookieStore(), nullptr, this, nullptr);
    }
    if (m_view) {
        m_view->stop();
        m_view->setPage(nullptr);
    }
    delete m_page;
    m_page = nullptr;
    delete m_profile;
    m_profile = nullptr;
}

void WebLoginDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (!event) {
        return;
    }
    const auto type = event->type();
    if (type == QEvent::PaletteChange
        || type == QEvent::ApplicationPaletteChange
        || type == QEvent::StyleChange) {
        updateStatusBanner();
    }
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

QString WebLoginDialog::capturedUserAgent() const {
    return m_capturedUserAgent;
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
    if (!m_statusBanner || !m_statusFrame) {
        return;
    }

    if (m_acceptButton) {
        m_acceptButton->setEnabled(!m_capturedCookies.isEmpty());
        m_acceptButton->setDefault(m_sessionCookieCaptured);
    }

    QFont bannerFont = font();
    bannerFont.setBold(m_sessionCookieCaptured);
    m_statusBanner->setFont(bannerFont);

    if (m_statusIconLabel) {
        const QIcon icon = m_sessionCookieCaptured
            ? themedIcon(QStringLiteral("emblem-checked"), QStyle::SP_DialogApplyButton, this)
            : themedIcon(QStringLiteral("dialog-information"), QStyle::SP_MessageBoxInformation, this);
        m_statusIconLabel->setPixmap(icon.pixmap(16, 16));
    }

    applyStatusPalette(m_statusFrame, m_statusBanner, m_sessionCookieCaptured);

    if (m_sessionCookieCaptured) {
        m_statusBanner->setText(
            tr("Session cookie (%1) captured! Captured %2 cookie(s) for %3. Click \"Use Captured Session\" to save and close.")
                .arg(m_sessionCookieHint)
                .arg(m_capturedCookies.size())
                .arg(m_targetDomain)
        );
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
    } else {
        m_statusBanner->setText(
            tr("Sign in to %1 below. Matching cookies will be captured automatically in this isolated session.")
                .arg(m_targetDomain)
        );
    }
}

} // namespace btsearcher
