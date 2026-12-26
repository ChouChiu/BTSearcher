// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/HtmlDocument.h"

#include <QStringList>

#include <cctype>

namespace btsearcher {
namespace {

QString extractTagName(const GumboNode* node) {
    if (!node || node->type != GUMBO_NODE_ELEMENT) {
        return {};
    }
    if (node->v.element.tag != GUMBO_TAG_UNKNOWN) {
        return QString::fromUtf8(gumbo_normalized_tagname(node->v.element.tag));
    }

    const GumboStringPiece& orig = node->v.element.original_tag;
    if (!orig.data || orig.length == 0) {
        return {};
    }

    std::size_t pos = 0;
    while (pos < orig.length && (orig.data[pos] == '<' || orig.data[pos] == '/')) {
        ++pos;
    }
    const std::size_t start = pos;
    while (pos < orig.length
           && !std::isspace(static_cast<unsigned char>(orig.data[pos]))
           && orig.data[pos] != '>'
           && orig.data[pos] != '/') {
        ++pos;
    }
    if (pos <= start) {
        return {};
    }
    return QString::fromUtf8(orig.data + start, static_cast<qsizetype>(pos - start)).toLower();
}

void collectInnerText(const GumboNode* node, QString& out) {
    if (!node) {
        return;
    }
    switch (node->type) {
    case GUMBO_NODE_TEXT:
    case GUMBO_NODE_WHITESPACE:
    case GUMBO_NODE_CDATA:
        if (node->v.text.text) {
            out.append(QString::fromUtf8(node->v.text.text));
        }
        break;
    case GUMBO_NODE_ELEMENT:
    case GUMBO_NODE_TEMPLATE: {
        const GumboVector& children = node->v.element.children;
        for (unsigned int i = 0; i < children.length; ++i) {
            collectInnerText(static_cast<const GumboNode*>(children.data[i]), out);
        }
        break;
    }
    default:
        break;
    }
}

bool nodeHasClass(const GumboNode* node, const QString& cls) {
    if (!node || node->type != GUMBO_NODE_ELEMENT || cls.isEmpty()) {
        return false;
    }
    const GumboAttribute* attr = gumbo_get_attribute(&node->v.element.attributes, "class");
    if (!attr || !attr->value) {
        return false;
    }
    const QString classList = QString::fromUtf8(attr->value);
    const QStringList tokens = classList.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        if (token.trimmed() == cls) {
            return true;
        }
    }
    // Also handle tabs/newlines as whitespace separators
    const auto parts = classList.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return parts.contains(cls);
}

void findByTagImpl(
    const std::shared_ptr<GumboOutput>& doc,
    const GumboNode* node,
    const QString& lowerTag,
    QList<HtmlNode>& out,
    bool stopAtFirst
) {
    if (!node || (node->type != GUMBO_NODE_ELEMENT && node->type != GUMBO_NODE_DOCUMENT)) {
        return;
    }
    const GumboVector& children = (node->type == GUMBO_NODE_DOCUMENT)
        ? node->v.document.children
        : node->v.element.children;

    for (unsigned int i = 0; i < children.length; ++i) {
        const auto* child = static_cast<const GumboNode*>(children.data[i]);
        if (!child || child->type != GUMBO_NODE_ELEMENT) {
            continue;
        }
        if (extractTagName(child) == lowerTag) {
            out.append(HtmlNode(doc, child));
            if (stopAtFirst) {
                return;
            }
        }
        findByTagImpl(doc, child, lowerTag, out, stopAtFirst);
        if (stopAtFirst && !out.isEmpty()) {
            return;
        }
    }
}

void findByClassImpl(
    const std::shared_ptr<GumboOutput>& doc,
    const GumboNode* node,
    const QString& cls,
    QList<HtmlNode>& out,
    bool stopAtFirst
) {
    if (!node || (node->type != GUMBO_NODE_ELEMENT && node->type != GUMBO_NODE_DOCUMENT)) {
        return;
    }
    const GumboVector& children = (node->type == GUMBO_NODE_DOCUMENT)
        ? node->v.document.children
        : node->v.element.children;

    for (unsigned int i = 0; i < children.length; ++i) {
        const auto* child = static_cast<const GumboNode*>(children.data[i]);
        if (!child || child->type != GUMBO_NODE_ELEMENT) {
            continue;
        }
        if (nodeHasClass(child, cls)) {
            out.append(HtmlNode(doc, child));
            if (stopAtFirst) {
                return;
            }
        }
        findByClassImpl(doc, child, cls, out, stopAtFirst);
        if (stopAtFirst && !out.isEmpty()) {
            return;
        }
    }
}

const GumboNode* findByIdImpl(const GumboNode* node, const QByteArray& targetId) {
    if (!node || (node->type != GUMBO_NODE_ELEMENT && node->type != GUMBO_NODE_DOCUMENT)) {
        return nullptr;
    }
    const GumboVector& children = (node->type == GUMBO_NODE_DOCUMENT)
        ? node->v.document.children
        : node->v.element.children;

    for (unsigned int i = 0; i < children.length; ++i) {
        const auto* child = static_cast<const GumboNode*>(children.data[i]);
        if (!child || child->type != GUMBO_NODE_ELEMENT) {
            continue;
        }
        const GumboAttribute* attr = gumbo_get_attribute(&child->v.element.attributes, "id");
        if (attr && attr->value && targetId == attr->value) {
            return child;
        }
        if (const GumboNode* found = findByIdImpl(child, targetId)) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

HtmlNode::HtmlNode(std::shared_ptr<GumboOutput> doc, const GumboNode* node) noexcept
    : m_doc(std::move(doc))
    , m_node(node) {}

bool HtmlNode::isValid() const noexcept {
    return m_doc != nullptr && m_node != nullptr;
}

QString HtmlNode::tag() const {
    return isValid() ? extractTagName(m_node) : QString{};
}

QString HtmlNode::attr(const QString& name) const {
    if (!isValid() || m_node->type != GUMBO_NODE_ELEMENT || name.isEmpty()) {
        return {};
    }
    const QByteArray utf8Name = name.toUtf8();
    const GumboAttribute* attribute = gumbo_get_attribute(&m_node->v.element.attributes, utf8Name.constData());
    if (!attribute || !attribute->value) {
        return {};
    }
    return QString::fromUtf8(attribute->value);
}

bool HtmlNode::hasAttr(const QString& name) const {
    if (!isValid() || m_node->type != GUMBO_NODE_ELEMENT || name.isEmpty()) {
        return false;
    }
    const QByteArray utf8Name = name.toUtf8();
    return gumbo_get_attribute(&m_node->v.element.attributes, utf8Name.constData()) != nullptr;
}

bool HtmlNode::hasClass(const QString& cls) const {
    return isValid() && nodeHasClass(m_node, cls);
}

QString HtmlNode::innerText() const {
    if (!isValid()) {
        return {};
    }
    QString out;
    collectInnerText(m_node, out);
    return out;
}

QString HtmlNode::trimmedText() const {
    return innerText().trimmed();
}

QList<HtmlNode> HtmlNode::children() const {
    QList<HtmlNode> result;
    if (!isValid() || m_node->type != GUMBO_NODE_ELEMENT) {
        return result;
    }
    const GumboVector& kids = m_node->v.element.children;
    for (unsigned int i = 0; i < kids.length; ++i) {
        const auto* child = static_cast<const GumboNode*>(kids.data[i]);
        if (child && child->type == GUMBO_NODE_ELEMENT) {
            result.append(HtmlNode(m_doc, child));
        }
    }
    return result;
}

QList<HtmlNode> HtmlNode::findByTag(const QString& tag) const {
    QList<HtmlNode> result;
    if (!isValid() || tag.isEmpty()) {
        return result;
    }
    findByTagImpl(m_doc, m_node, tag.trimmed().toLower(), result, false);
    return result;
}

QList<HtmlNode> HtmlNode::findByClass(const QString& cls) const {
    QList<HtmlNode> result;
    if (!isValid() || cls.isEmpty()) {
        return result;
    }
    findByClassImpl(m_doc, m_node, cls.trimmed(), result, false);
    return result;
}

HtmlNode HtmlNode::findById(const QString& id) const {
    if (!isValid() || id.isEmpty()) {
        return {};
    }
    const QByteArray targetId = id.toUtf8();
    if (m_node->type == GUMBO_NODE_ELEMENT) {
        const GumboAttribute* selfAttr = gumbo_get_attribute(&m_node->v.element.attributes, "id");
        if (selfAttr && selfAttr->value && targetId == selfAttr->value) {
            return *this;
        }
    }
    const GumboNode* found = findByIdImpl(m_node, targetId);
    return found ? HtmlNode(m_doc, found) : HtmlNode{};
}

HtmlNode HtmlNode::findFirstByTag(const QString& tag) const {
    QList<HtmlNode> result;
    if (!isValid() || tag.isEmpty()) {
        return {};
    }
    findByTagImpl(m_doc, m_node, tag.trimmed().toLower(), result, true);
    return result.isEmpty() ? HtmlNode{} : result.first();
}

HtmlNode HtmlNode::findFirstByClass(const QString& cls) const {
    QList<HtmlNode> result;
    if (!isValid() || cls.isEmpty()) {
        return {};
    }
    findByClassImpl(m_doc, m_node, cls.trimmed(), result, true);
    return result.isEmpty() ? HtmlNode{} : result.first();
}

HtmlDocument::HtmlDocument(std::shared_ptr<GumboOutput> output) noexcept
    : m_output(std::move(output)) {}

HtmlDocument HtmlDocument::parse(const QByteArray& utf8Html) {
    GumboOutput* raw = gumbo_parse_with_options(
        &kGumboDefaultOptions,
        utf8Html.constData(),
        static_cast<std::size_t>(utf8Html.size())
    );
    if (!raw) {
        return {};
    }
    std::shared_ptr<GumboOutput> output(raw, [](GumboOutput* ptr) {
        if (ptr) {
            gumbo_destroy_output(&kGumboDefaultOptions, ptr);
        }
    });
    return HtmlDocument(std::move(output));
}

HtmlDocument HtmlDocument::parse(const QString& html) {
    return parse(html.toUtf8());
}

HtmlDocument HtmlDocument::parse(const char* utf8Html) {
    return utf8Html ? parse(QByteArray(utf8Html)) : HtmlDocument{};
}

bool HtmlDocument::isValid() const noexcept {
    return m_output != nullptr && m_output->root != nullptr;
}

HtmlNode HtmlDocument::root() const {
    if (!isValid()) {
        return {};
    }
    return HtmlNode(m_output, m_output->root);
}

QList<HtmlNode> HtmlDocument::findByTag(const QString& tag) const {
    return root().findByTag(tag);
}

QList<HtmlNode> HtmlDocument::findByClass(const QString& cls) const {
    return root().findByClass(cls);
}

HtmlNode HtmlDocument::findById(const QString& id) const {
    return root().findById(id);
}

HtmlNode HtmlDocument::findFirstByTag(const QString& tag) const {
    return root().findFirstByTag(tag);
}

HtmlNode HtmlDocument::findFirstByClass(const QString& cls) const {
    return root().findFirstByClass(cls);
}

} // namespace btsearcher
