// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/Category.h"
#include "shared/domain/TorrentResult.h"
#include "shared/logging/Logger.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"
#include "shared/net/SiteCookieJar.h"
#include "shared/security/CredentialStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QNetworkCookie>
#include <QTemporaryDir>

#include <gtest/gtest.h>

using namespace btsearcher;

TEST(LoggerTest, InitializesAndLogsWithoutThrowing) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString logPath = QDir(tempDir.path()).filePath(QStringLiteral("test.log"));
    Logger::initialize(logPath, true);
    ASSERT_NE(Logger::instance(), nullptr);
    Logger::info(QStringLiteral("Test"), QStringLiteral("Logger smoke message"));
    Logger::warn(QStringLiteral("Test"), QStringLiteral("Logger warning message"));
    EXPECT_TRUE(QFile::exists(logPath));
}

TEST(HttpClientTest, DefaultTimeoutClampsAndPropagates) {
    HttpClient client;
    EXPECT_EQ(client.defaultTimeoutMs(), 15000);
    client.setDefaultTimeoutMs(30000);
    EXPECT_EQ(client.defaultTimeoutMs(), 30000);
    client.setDefaultTimeoutMs(100);
    EXPECT_EQ(client.defaultTimeoutMs(), 1000);
    client.setDefaultTimeoutMs(999999);
    EXPECT_EQ(client.defaultTimeoutMs(), 120000);
}

TEST(HtmlDocumentTest, ExtractsTagsClassesIdsAttrsAndText) {
    const QByteArray html = R"(
        <!DOCTYPE html>
        <html>
          <body>
            <div id="main-box" class="card featured">
              <a class="tLink bold" href="viewtopic.php?t=42" data-topic="42">  Sample   Title </a>
              <span class="size">1.5 GB</span>
            </div>
          </body>
        </html>
    )";

    const HtmlDocument doc = HtmlDocument::parse(html);
    ASSERT_TRUE(doc.isValid());

    const HtmlNode mainBox = doc.findById(QStringLiteral("main-box"));
    ASSERT_TRUE(mainBox.isValid());
    EXPECT_EQ(mainBox.tag(), QStringLiteral("div"));
    EXPECT_TRUE(mainBox.hasClass(QStringLiteral("card")));
    EXPECT_TRUE(mainBox.hasClass(QStringLiteral("featured")));
    EXPECT_FALSE(mainBox.hasClass(QStringLiteral("missing")));

    const HtmlNode link = mainBox.findFirstByClass(QStringLiteral("tLink"));
    ASSERT_TRUE(link.isValid());
    EXPECT_TRUE(link.hasAttr(QStringLiteral("href")));
    EXPECT_EQ(link.attr(QStringLiteral("href")), QStringLiteral("viewtopic.php?t=42"));
    EXPECT_EQ(link.attr(QStringLiteral("data-topic")), QStringLiteral("42"));
    EXPECT_EQ(link.trimmedText(), QStringLiteral("Sample   Title"));

    const auto spans = doc.findByTag(QStringLiteral("span"));
    ASSERT_EQ(spans.size(), 1);
    EXPECT_EQ(spans.first().trimmedText(), QStringLiteral("1.5 GB"));

    const HtmlNode cssHit = doc.selectFirst(QStringLiteral(R"(div#main-box > a.tLink[data-topic="42"])"));
    ASSERT_TRUE(cssHit.isValid());
    EXPECT_EQ(cssHit.attr(QStringLiteral("href")), QStringLiteral("viewtopic.php?t=42"));
    EXPECT_EQ(doc.select(QStringLiteral("#main-box a, #main-box span")).size(), 2);
}

TEST(HtmlDocumentTest, ResilientToMalformedHtml) {
    const QByteArray broken = "<div><p class='broken'>Unclosed <b>bold <i>italic text<a href='/x'>Link</div>";
    const HtmlDocument doc = HtmlDocument::parse(broken);
    ASSERT_TRUE(doc.isValid());

    const HtmlNode p = doc.findFirstByClass(QStringLiteral("broken"));
    ASSERT_TRUE(p.isValid());
    EXPECT_TRUE(p.innerText().contains(QStringLiteral("Unclosed")));

    const HtmlNode a = doc.findFirstByTag(QStringLiteral("a"));
    ASSERT_TRUE(a.isValid());
    EXPECT_EQ(a.attr(QStringLiteral("href")), QStringLiteral("/x"));
    EXPECT_EQ(a.trimmedText(), QStringLiteral("Link"));
}

TEST(SiteCookieJarTest, ImportExportAndDomainIsolation) {
    SiteCookieJar jar;
    jar.importCookieHeader(QStringLiteral("https://rutracker.org/forum/index.php"),
                           QStringLiteral("bb_session=0-12345-abcdef; bb_ssl=1"));
    jar.importCookieHeader(QStringLiteral("https://example.org"), QStringLiteral("other_tok=xyz"));

    EXPECT_TRUE(jar.hasCookie(QStringLiteral("rutracker.org"), QStringLiteral("bb_session")));
    EXPECT_TRUE(jar.hasCookie(QStringLiteral("rutracker.org"), QStringLiteral("bb_ssl")));
    EXPECT_FALSE(jar.hasCookie(QStringLiteral("rutracker.org"), QStringLiteral("other_tok")));

    EXPECT_TRUE(jar.hasCookie(QStringLiteral("example.org"), QStringLiteral("other_tok")));
    EXPECT_FALSE(jar.hasCookie(QStringLiteral("example.org"), QStringLiteral("bb_session")));

    const QString exported = jar.exportCookieHeader(QStringLiteral("rutracker.org"));
    EXPECT_TRUE(exported.contains(QStringLiteral("bb_session=0-12345-abcdef")));
    EXPECT_TRUE(exported.contains(QStringLiteral("bb_ssl=1")));
    EXPECT_FALSE(exported.contains(QStringLiteral("other_tok")));

    jar.clearDomain(QStringLiteral("rutracker.org"));
    EXPECT_FALSE(jar.hasCookie(QStringLiteral("rutracker.org"), QStringLiteral("bb_session")));
    EXPECT_TRUE(jar.hasCookie(QStringLiteral("example.org"), QStringLiteral("other_tok")));
}

TEST(CredentialStoreTest, FallbackFileReadWriteDeleteAndPermissions) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    const QString secretsPath = QDir(tempDir.path()).filePath(QStringLiteral("secrets.json"));
    CredentialStore store(QStringLiteral("io.github.btsearcher.test"));
    store.setFallbackPath(secretsPath);
    store.setForceFallback(true);

    const auto missing = store.readSecret(QStringLiteral("api/tmdb"));
    EXPECT_FALSE(missing.has_value());

    const auto written = store.writeSecret(QStringLiteral("api/tmdb"), QStringLiteral("secret-token-123"));
    ASSERT_TRUE(written.has_value()) << written.error().toStdString();

    const QFileDevice::Permissions perms = QFile::permissions(secretsPath);
    EXPECT_TRUE(perms.testFlag(QFileDevice::ReadOwner));
    EXPECT_TRUE(perms.testFlag(QFileDevice::WriteOwner));
    EXPECT_FALSE(perms.testFlag(QFileDevice::ReadGroup));
    EXPECT_FALSE(perms.testFlag(QFileDevice::WriteGroup));
    EXPECT_FALSE(perms.testFlag(QFileDevice::ReadOther));
    EXPECT_FALSE(perms.testFlag(QFileDevice::WriteOther));

    const auto readBack = store.readSecret(QStringLiteral("api/tmdb"));
    ASSERT_TRUE(readBack.has_value());
    EXPECT_EQ(*readBack, QStringLiteral("secret-token-123"));

    const auto deleted = store.deleteSecret(QStringLiteral("api/tmdb"));
    ASSERT_TRUE(deleted.has_value());
    EXPECT_FALSE(store.readSecret(QStringLiteral("api/tmdb")).has_value());
}

TEST(TorrentResultHelpersTest, FormatSizeBytesAndBuildMagnetUri) {
    EXPECT_EQ(formatSizeBytes(-1), QStringLiteral("-"));
    EXPECT_EQ(formatSizeBytes(512), QStringLiteral("512 B"));
    EXPECT_EQ(formatSizeBytes(1024LL * 1024LL), QStringLiteral("1.00 MB"));
    EXPECT_EQ(formatSizeBytes(2LL * 1024LL * 1024LL * 1024LL), QStringLiteral("2.00 GB"));

    const QString magnet =
        buildMagnetUri(QStringLiteral("0123456789ABCDEF0123456789ABCDEF01234567"), QStringLiteral("Test Release 1080p"),
                       {QStringLiteral("udp://tracker.opentrackr.org:1337/announce")});
    EXPECT_TRUE(magnet.startsWith(QStringLiteral("magnet:?xt=urn:btih:0123456789abcdef0123456789abcdef01234567")));
    EXPECT_TRUE(magnet.contains(QStringLiteral("&dn=Test%20Release%201080p")));
    EXPECT_TRUE(magnet.contains(QStringLiteral("&tr=udp%3A%2F%2Ftracker.opentrackr.org%3A1337%2Fannounce")));

    EXPECT_TRUE(buildMagnetUri(QStringLiteral("   ")).isEmpty());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
