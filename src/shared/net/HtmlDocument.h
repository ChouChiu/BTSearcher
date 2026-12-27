// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringView>

#include <memory>

struct lxb_dom_node;
struct lxb_html_document;

namespace btsearcher {

class HtmlNode {
public:
    HtmlNode() = default;
    HtmlNode(std::shared_ptr<lxb_html_document> doc, lxb_dom_node* node) noexcept;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] QString tag() const;
    [[nodiscard]] QString attr(QStringView name) const;
    [[nodiscard]] bool hasAttr(QStringView name) const;
    [[nodiscard]] bool hasClass(QStringView cls) const;
    [[nodiscard]] QString innerText() const;
    [[nodiscard]] QString trimmedText() const;
    [[nodiscard]] QList<HtmlNode> children() const;

    [[nodiscard]] QList<HtmlNode> select(QStringView cssSelector) const;
    [[nodiscard]] HtmlNode selectFirst(QStringView cssSelector) const;

    [[nodiscard]] QList<HtmlNode> findByTag(QStringView tag) const;
    [[nodiscard]] QList<HtmlNode> findByClass(QStringView cls) const;
    [[nodiscard]] HtmlNode findById(QStringView id) const;
    [[nodiscard]] HtmlNode findFirstByTag(QStringView tag) const;
    [[nodiscard]] HtmlNode findFirstByClass(QStringView cls) const;

private:
    std::shared_ptr<lxb_html_document> m_doc;
    lxb_dom_node* m_node = nullptr;
};

class HtmlDocument {
public:
    HtmlDocument() = default;

    [[nodiscard]] static HtmlDocument parse(const QByteArray& utf8Html);
    [[nodiscard]] static HtmlDocument parse(const QString& html);
    [[nodiscard]] static HtmlDocument parse(const char* utf8Html);

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] HtmlNode root() const;

    [[nodiscard]] QList<HtmlNode> select(QStringView cssSelector) const;
    [[nodiscard]] HtmlNode selectFirst(QStringView cssSelector) const;

    [[nodiscard]] QList<HtmlNode> findByTag(QStringView tag) const;
    [[nodiscard]] QList<HtmlNode> findByClass(QStringView cls) const;
    [[nodiscard]] HtmlNode findById(QStringView id) const;
    [[nodiscard]] HtmlNode findFirstByTag(QStringView tag) const;
    [[nodiscard]] HtmlNode findFirstByClass(QStringView cls) const;

private:
    explicit HtmlDocument(std::shared_ptr<lxb_html_document> doc) noexcept;

    std::shared_ptr<lxb_html_document> m_doc;
};

} // namespace btsearcher
