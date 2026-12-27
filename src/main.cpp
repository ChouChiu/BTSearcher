// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AccessibilityHelper.h"
#include "app/AppContext.h"
#include "app/MainWindow.h"
#include "app/ThemeManager.h"
#include "features/disclaimer/DisclaimerDialog.h"

#include <QApplication>
#include <QIcon>
#include <QTranslator>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("BTSearcher"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("BTSearcher"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));

    btsearcher::ThemeManager::ensureResourcesInitialized();
    btsearcher::AccessibilityHelper::installKeyboardFocusRing(app);

    btsearcher::AppContext context;
    const btsearcher::AppSettings settings = context.settings();

    btsearcher::ThemeManager::applyTheme(app, settings.theme);

    QTranslator startupTranslator;
    const QString initialLang =
        !settings.language.trimmed().isEmpty() ? settings.language.trimmed() : QStringLiteral("zh_CN");
    if (startupTranslator.load(QStringLiteral(":/i18n/btsearcher_%1.qm").arg(initialLang))) {
        QCoreApplication::installTranslator(&startupTranslator);
    }

    if (!btsearcher::DisclaimerDialog::ensureAccepted(context.disclaimerService())) {
        return 0;
    }

    QCoreApplication::removeTranslator(&startupTranslator);

    btsearcher::MainWindow window(context);
    window.show();
    return QApplication::exec();
}
