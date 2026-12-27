// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/Category.h"
#include "shared/domain/JsonUtils.h"
#include "shared/domain/TorrentResult.h"
#include "shared/logging/Logger.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/HttpClient.h"
#include "shared/security/CredentialStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDevice>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <memory>
#include <nlohmann/json.hpp>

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

TEST(HttpClientTest, MockTransportDeliversAsyncResponsesAndDetectsCloudflare) {
    HttpClient client;
    EXPECT_FALSE(client.hasMockTransport());

    client.setMockTransport([](const QUrl& url, const RequestOptions& opts) -> std::optional<HttpResponse> {
        if (url.path() == QLatin1String("/ok")) {
            HttpResponse resp;
            resp.statusCode = 200;
            resp.body = QByteArrayLiteral("{\"ok\":true}");
            resp.headers.insert("Content-Type", "application/json");
            if (opts.headers.contains("X-Test")) {
                resp.headers.insert("X-Echo", opts.headers.value("X-Test"));
            }
            return resp;
        }
        if (url.path() == QLatin1String("/cf")) {
            HttpResponse resp;
            resp.statusCode = 403;
            resp.headers.insert("Server", "cloudflare");
            resp.body = QByteArrayLiteral("<html><title>Just a moment...</title></html>");
            return resp;
        }
        if (url.path() == QLatin1String("/timeout")) {
            HttpResponse resp;
            resp.statusCode = 0;
            resp.errorString = QStringLiteral("Request timed out");
            return resp;
        }
        return std::nullopt;
    });
    EXPECT_TRUE(client.hasMockTransport());

    // 1. Success response is delivered asynchronously (not synchronously inside get()).
    bool syncFired = false;
    std::optional<std::expected<HttpResponse, QString>> okResult;
    RequestOptions opts;
    opts.headers.insert("X-Test", "abc");
    QObject ctx;
    QNetworkReply* reply = client.get(QUrl(QStringLiteral("https://mock.test/ok")), opts, &ctx,
                                      [&](std::expected<HttpResponse, QString> res) {
                                          syncFired = true;
                                          okResult = std::move(res);
                                      });
    EXPECT_EQ(reply, nullptr);
    EXPECT_FALSE(syncFired);
    QCoreApplication::processEvents();
    ASSERT_TRUE(okResult.has_value());
    ASSERT_TRUE(okResult->has_value());
    EXPECT_TRUE((*okResult)->isSuccess());
    EXPECT_EQ((*okResult)->body, QByteArrayLiteral("{\"ok\":true}"));
    EXPECT_EQ((*okResult)->header("content-type"), QByteArrayLiteral("application/json"));
    EXPECT_EQ((*okResult)->header("x-echo"), QByteArrayLiteral("abc"));
    EXPECT_EQ((*okResult)->finalUrl, QUrl(QStringLiteral("https://mock.test/ok")));

    // 2. Cloudflare challenge detection runs on mocked responses.
    std::optional<std::expected<HttpResponse, QString>> cfResult;
    client.get(QUrl(QStringLiteral("https://mock.test/cf")), {}, &ctx,
               [&](std::expected<HttpResponse, QString> res) { cfResult = std::move(res); });
    QCoreApplication::processEvents();
    ASSERT_TRUE(cfResult.has_value());
    ASSERT_TRUE(cfResult->has_value());
    EXPECT_TRUE((*cfResult)->isCloudflareOrBlocked);
    EXPECT_FALSE((*cfResult)->isSuccess());

    // 3. Transport-level error (statusCode == 0 with errorString) becomes std::unexpected.
    std::optional<std::expected<HttpResponse, QString>> errResult;
    client.get(QUrl(QStringLiteral("https://mock.test/timeout")), {}, &ctx,
               [&](std::expected<HttpResponse, QString> res) { errResult = std::move(res); });
    QCoreApplication::processEvents();
    ASSERT_TRUE(errResult.has_value());
    ASSERT_FALSE(errResult->has_value());
    EXPECT_EQ(errResult->error(), QStringLiteral("Request timed out"));

    // 4. Unmatched URL (std::nullopt) becomes std::unexpected.
    std::optional<std::expected<HttpResponse, QString>> missingResult;
    client.get(QUrl(QStringLiteral("https://mock.test/unmatched")), {}, &ctx,
               [&](std::expected<HttpResponse, QString> res) { missingResult = std::move(res); });
    QCoreApplication::processEvents();
    ASSERT_TRUE(missingResult.has_value());
    ASSERT_FALSE(missingResult->has_value());
    EXPECT_TRUE(missingResult->error().contains(QStringLiteral("No mock response")));

    // 5. Destroying context before event loop ticks cancels callback delivery cleanly.
    bool cancelledCallbackCalled = false;
    {
        auto transientCtx = std::make_unique<QObject>();
        client.get(QUrl(QStringLiteral("https://mock.test/ok")), {}, transientCtx.get(),
                   [&](std::expected<HttpResponse, QString>) { cancelledCallbackCalled = true; });
    }
    QCoreApplication::processEvents();
    EXPECT_FALSE(cancelledCallbackCalled);
}

TEST(HtmlDocumentTest, ExtractsTagsClassesIdsAttrsAndText) {
    const QByteArray html = R"(
        <!DOCTYPE html>
        <html>
          <body>
            <div id="main-box" class="card featured">
              <a class="tLink bold" href="viewtopic.php?t=42" data-topic="42">  Sample   Title </a>
              <span class="size">1.5 GB</span>
              <span class="extra">Extra</span>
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
    EXPECT_FALSE(doc.findById(QStringLiteral("does-not-exist")).isValid());

    const HtmlNode link = mainBox.findFirstByClass(QStringLiteral("tLink"));
    ASSERT_TRUE(link.isValid());
    EXPECT_TRUE(link.hasAttr(QStringLiteral("href")));
    EXPECT_EQ(link.attr(QStringLiteral("href")), QStringLiteral("viewtopic.php?t=42"));
    EXPECT_EQ(link.attr(QStringLiteral("data-topic")), QStringLiteral("42"));
    EXPECT_EQ(link.trimmedText(), QStringLiteral("Sample   Title"));

    const auto spans = doc.findByTag(QStringLiteral("span"));
    ASSERT_EQ(spans.size(), 2);
    EXPECT_EQ(spans.first().trimmedText(), QStringLiteral("1.5 GB"));
    EXPECT_EQ(mainBox.findFirstByTag(QStringLiteral("SPAN")).trimmedText(), QStringLiteral("1.5 GB"));

    // Verify repeated CSS selector calls reuse cached parser/selectors safely (including after invalid syntax).
    EXPECT_TRUE(doc.select(QStringLiteral(":::invalid[[[")).isEmpty());
    const HtmlNode cssHit = doc.selectFirst(QStringLiteral(R"(div#main-box > a.tLink[data-topic="42"])"));
    ASSERT_TRUE(cssHit.isValid());
    EXPECT_EQ(cssHit.attr(QStringLiteral("href")), QStringLiteral("viewtopic.php?t=42"));
    EXPECT_EQ(doc.select(QStringLiteral("#main-box a, #main-box span")).size(), 3);
    EXPECT_EQ(mainBox.select(QStringLiteral("span.extra")).size(), 1);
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

TEST(HtmlDocumentTest, DecodesEntitiesAndStripsHtmlToPlainText) {
    EXPECT_EQ(decodeHtmlEntities(QStringLiteral("Plain text")), QStringLiteral("Plain text"));
    EXPECT_EQ(decodeHtmlEntities(QStringLiteral("[Group] Show &amp; Tell &lt;1080p&gt; &#39;Test&#39; &#x2605;")),
              QStringLiteral("[Group] Show & Tell <1080p> 'Test' \u2605"));
    EXPECT_EQ(decodeHtmlEntities(QStringLiteral("Keep <raw> &amp; </textarea> safe")),
              QStringLiteral("Keep <raw> & </textarea> safe"));

    EXPECT_EQ(stripHtmlToPlainText(QStringLiteral("<b>Hello</b> &amp; <i>World</i>")), QStringLiteral("Hello & World"));
    EXPECT_EQ(stripHtmlToPlainText(QStringLiteral("<p>First paragraph</p><p>Second<br>line</p>")),
              QStringLiteral("First paragraph Second line"));
    EXPECT_EQ(
        stripHtmlToPlainText(QStringLiteral("<style>body{color:red}</style><script>alert(1)</script>Safe&nbsp;text")),
        QStringLiteral("Safe text"));
    EXPECT_TRUE(stripHtmlToPlainText(QString()).isEmpty());
}

TEST(JsonUtilsTest, SafelyExtractsTypedValuesAndFallbacks) {
    const nlohmann::json obj = {
        {"str", "hello"},    {"intVal", 42},     {"bigVal", 9876543210LL}, {"strNum", " 12345 "}, {"floatVal", 8.75},
        {"strFloat", "9.5"}, {"boolTrue", true}, {"boolStr", "YES"},       {"boolZero", 0},       {"nullVal", nullptr},
    };

    EXPECT_EQ(jsonString(obj, "str"), QStringLiteral("hello"));
    EXPECT_EQ(jsonString(obj, "intVal"), QStringLiteral("42"));
    EXPECT_EQ(jsonString(obj, "boolTrue"), QStringLiteral("true"));
    EXPECT_EQ(jsonString(obj, "missing", QStringLiteral("def")), QStringLiteral("def"));
    EXPECT_EQ(jsonString(obj, "nullVal", QStringLiteral("def")), QStringLiteral("def"));

    EXPECT_EQ(jsonInt64(obj, "bigVal"), 9876543210LL);
    EXPECT_EQ(jsonInt64(obj, "strNum"), 12345LL);
    EXPECT_EQ(jsonInt64(obj, "floatVal"), 9LL);
    EXPECT_EQ(jsonInt64(obj, "str", -1), -1LL);

    EXPECT_EQ(jsonInt(obj, "intVal"), 42);
    EXPECT_EQ(jsonInt(obj, "bigVal", -7), -7); // overflows 32-bit int -> fallback
    EXPECT_EQ(jsonInt(obj, "missing", 99), 99);

    EXPECT_DOUBLE_EQ(jsonDouble(obj, "floatVal"), 8.75);
    EXPECT_DOUBLE_EQ(jsonDouble(obj, "strFloat"), 9.5);
    EXPECT_DOUBLE_EQ(jsonDouble(obj, "str", -1.0), -1.0);

    EXPECT_TRUE(jsonBool(obj, "boolTrue"));
    EXPECT_TRUE(jsonBool(obj, "boolStr"));
    EXPECT_FALSE(jsonBool(obj, "boolZero", true));
    EXPECT_FALSE(jsonBool(obj, "boolZero"));
    EXPECT_TRUE(jsonBool(obj, "missing", true));
    EXPECT_TRUE(jsonBool(nlohmann::json(true)));
    EXPECT_FALSE(jsonBool(nlohmann::json("no"), true));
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

TEST(TorrentResultHelpersTest, FormatSizeBytesBuildAndExtractMagnetInfoHash) {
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

    EXPECT_EQ(extractInfoHashFromMagnet(magnet), QStringLiteral("0123456789abcdef0123456789abcdef01234567"));
    EXPECT_EQ(
        extractInfoHashFromMagnet(QStringLiteral("magnet:?xt=urn%3Abtih%3AABCDEF0123456789ABCDEF0123456789ABCDEF01")),
        QStringLiteral("abcdef0123456789abcdef0123456789abcdef01"));
    // Base32 32-char BTIH decodes to canonical 40-char lowercase hex
    const QString base32Magnet = QStringLiteral("magnet:?xt=urn:btih:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    EXPECT_EQ(extractInfoHashFromMagnet(base32Magnet), QStringLiteral("0000000000000000000000000000000000000000"));
    EXPECT_TRUE(extractInfoHashFromMagnet(QStringLiteral("magnet:?xt=urn:btih:short")).isEmpty());
    EXPECT_TRUE(extractInfoHashFromMagnet(QStringLiteral("https://example.org")).isEmpty());

    QStringList tags;
    appendUniqueCaseInsensitive(tags, QStringLiteral("  HEVC "));
    appendUniqueCaseInsensitive(tags, QStringLiteral("hevc"));
    appendUniqueCaseInsensitive(tags, QStringLiteral("   "));
    appendUniqueCaseInsensitive(tags, QStringLiteral("10bit"));
    ASSERT_EQ(tags.size(), 2);
    EXPECT_EQ(tags.at(0), QStringLiteral("HEVC"));
    EXPECT_EQ(tags.at(1), QStringLiteral("10bit"));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
