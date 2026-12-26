// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <gumbo.h>

#include <memory>

namespace btsearcher {

class HtmlNode {
public:
    HtmlNode() = default;
    HtmlNode(std::shared_ptr<GumboOutput> doc, const GumboNode* node) noexcept;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] QString tag() const;
    [[nodiscard]] QString attr(const QString& name) const;
    [[nodiscard]] bool hasAttr(const QString& name) const;
    [[nodiscard]] bool hasClass(const QString& cls) const;
    [[nodiscard]] QString innerText() const;
    [[nodiscard]] QString trimmedText() const;
    [[nodiscard]] QList<HtmlNode> children() const;

    [[nodiscard]] QList<HtmlNode> findByTag(const QString& tag) const;
    [[nodiscard]] QList<HtmlNode> findByClass(const QString& cls) const;
    [[nodiscard]] HtmlNode findById(const QString& id) const;
    [[nodiscard]] HtmlNode findFirstByTag(const QString& tag) const;
    [[nodiscard]] HtmlNode findFirstByClass(const QString& cls) const;

private:
    std::shared_ptr<GumboOutput> m_doc;
    const GumboNode* m_node = nullptr;
};

class HtmlDocument {
public:
    HtmlDocument() = default;

    [[nodiscard]] static HtmlDocument parse(const QByteArray& utf8Html);
    [[nodiscard]] static HtmlDocument parse(const QString& html);
    [[nodiscard]] static HtmlDocument parse(const char* utf8Html);

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] HtmlNode root() const;

    [[nodiscard]] QList<HtmlNode> findByTag(const QString& tag) const;
    [[nodiscard]] QList<HtmlNode> findByClass(const QString& cls) const;
    [[nodiscard]] HtmlNode findById(const QString& id) const;
    [[nodiscard]] HtmlNode findFirstByTag(const QString& tag) const;
    [[nodiscard]] HtmlNode findFirstByClass(const QString& cls) const;

private:
    explicit HtmlDocument(std::shared_ptr<GumboOutput> output) noexcept;

    std::shared_ptr<GumboOutput> m_output;
};

} // namespace btsearcher
