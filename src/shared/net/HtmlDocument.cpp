// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/HtmlDocument.h"

#include <QSet>
#include <QStringList>

#include <cstring>
#include <lexbor/css/css.h>
#include <lexbor/html/html.h>
#include <lexbor/selectors/selectors.h>
#include <utility>

namespace btsearcher {
namespace {

struct SelectContext {
    std::shared_ptr<lxb_html_document> doc;
    QList<HtmlNode> matches;
    QSet<const lxb_dom_node*> seen;
    bool stopAtFirst = false;
};

lxb_status_t onSelectorMatch(lxb_dom_node_t* node, lxb_css_selector_specificity_t, void* rawCtx) {
    auto* ctx = static_cast<SelectContext*>(rawCtx);
    if (node == nullptr || ctx->seen.contains(node)) {
        return LXB_STATUS_OK;
    }
    ctx->seen.insert(node);
    ctx->matches.append(HtmlNode(ctx->doc, node));
    return ctx->stopAtFirst ? LXB_STATUS_STOP : LXB_STATUS_OK;
}

QList<HtmlNode> runCssSelect(const std::shared_ptr<lxb_html_document>& doc, lxb_dom_node* root, QStringView cssSelector,
                             bool stopAtFirst) {
    if (!doc || root == nullptr) {
        return {};
    }
    const QByteArray selectorUtf8 = cssSelector.toString().trimmed().toUtf8();
    if (selectorUtf8.isEmpty()) {
        return {};
    }

    lxb_css_parser_t* parser = lxb_css_parser_create();
    if (parser == nullptr || lxb_css_parser_init(parser, nullptr) != LXB_STATUS_OK) {
        if (parser != nullptr) {
            lxb_css_parser_destroy(parser, true);
        }
        return {};
    }

    lxb_css_selector_list_t* list =
        lxb_css_selectors_parse(parser, reinterpret_cast<const lxb_char_t*>(selectorUtf8.constData()),
                                static_cast<std::size_t>(selectorUtf8.size()));
    if (list == nullptr || parser->status != LXB_STATUS_OK) {
        if (list != nullptr) {
            lxb_css_selector_list_destroy_memory(list);
        }
        lxb_css_parser_destroy(parser, true);
        return {};
    }

    lxb_selectors_t* selectors = lxb_selectors_create();
    SelectContext ctx;
    ctx.doc = doc;
    ctx.stopAtFirst = stopAtFirst;

    if (selectors != nullptr && lxb_selectors_init(selectors) == LXB_STATUS_OK) {
        (void)lxb_selectors_find(selectors, root, list, onSelectorMatch, &ctx);
    }

    if (selectors != nullptr) {
        lxb_selectors_destroy(selectors, true);
    }
    lxb_css_selector_list_destroy_memory(list);
    lxb_css_parser_destroy(parser, true);
    return ctx.matches;
}

QString escapeCssAttrValue(QStringView raw) {
    QString out;
    out.reserve(raw.size() + 4);
    for (const QChar ch : raw) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

} // namespace

HtmlNode::HtmlNode(std::shared_ptr<lxb_html_document> doc, lxb_dom_node* node) noexcept
    : m_doc(std::move(doc)), m_node(node) {}

bool HtmlNode::isValid() const noexcept {
    return m_doc != nullptr && m_node != nullptr;
}

QString HtmlNode::tag() const {
    if (!isValid() || m_node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
        return {};
    }
    std::size_t len = 0;
    const lxb_char_t* name = lxb_dom_element_local_name(lxb_dom_interface_element(m_node), &len);
    if (name == nullptr || len == 0) {
        return {};
    }
    return QString::fromUtf8(reinterpret_cast<const char*>(name), static_cast<qsizetype>(len)).toLower();
}

QString HtmlNode::attr(QStringView name) const {
    if (!isValid() || m_node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
        return {};
    }
    const QByteArray key = name.toString().trimmed().toLower().toUtf8();
    if (key.isEmpty()) {
        return {};
    }
    std::size_t valLen = 0;
    const lxb_char_t* val = lxb_dom_element_get_attribute(lxb_dom_interface_element(m_node),
                                                          reinterpret_cast<const lxb_char_t*>(key.constData()),
                                                          static_cast<std::size_t>(key.size()), &valLen);
    if (val == nullptr) {
        return {};
    }
    return QString::fromUtf8(reinterpret_cast<const char*>(val), static_cast<qsizetype>(valLen));
}

bool HtmlNode::hasAttr(QStringView name) const {
    if (!isValid() || m_node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
        return false;
    }
    const QByteArray key = name.toString().trimmed().toLower().toUtf8();
    if (key.isEmpty()) {
        return false;
    }
    return lxb_dom_element_has_attribute(lxb_dom_interface_element(m_node),
                                         reinterpret_cast<const lxb_char_t*>(key.constData()),
                                         static_cast<std::size_t>(key.size()));
}

bool HtmlNode::hasClass(QStringView cls) const {
    const QString target = cls.toString().trimmed();
    if (target.isEmpty()) {
        return false;
    }
    const QString classAttr = attr(QStringLiteral("class"));
    if (classAttr.isEmpty()) {
        return false;
    }
    return classAttr.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts).contains(target);
}

QString HtmlNode::innerText() const {
    if (!isValid()) {
        return {};
    }
    lxb_dom_node_t* target = m_node;
    if (target->type == LXB_DOM_NODE_TYPE_DOCUMENT) {
        lxb_dom_element_t* docElem = m_doc->dom_document.element;
        if (docElem == nullptr) {
            return {};
        }
        target = lxb_dom_interface_node(docElem);
    }
    std::size_t len = 0;
    lxb_char_t* text = lxb_dom_node_text_content(target, &len);
    if (text == nullptr) {
        return {};
    }
    QString out = QString::fromUtf8(reinterpret_cast<const char*>(text), static_cast<qsizetype>(len));
    lxb_dom_document_destroy_text(target->owner_document, text);
    return out;
}

QString HtmlNode::trimmedText() const {
    return innerText().trimmed();
}

QList<HtmlNode> HtmlNode::children() const {
    QList<HtmlNode> result;
    if (!isValid()) {
        return result;
    }
    for (lxb_dom_node_t* child = m_node->first_child; child != nullptr; child = child->next) {
        if (child->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            result.append(HtmlNode(m_doc, child));
        }
    }
    return result;
}

QList<HtmlNode> HtmlNode::select(QStringView cssSelector) const {
    return runCssSelect(m_doc, m_node, cssSelector, false);
}

HtmlNode HtmlNode::selectFirst(QStringView cssSelector) const {
    const QList<HtmlNode> matches = runCssSelect(m_doc, m_node, cssSelector, true);
    return matches.isEmpty() ? HtmlNode{} : matches.first();
}

QList<HtmlNode> HtmlNode::findByTag(QStringView tag) const {
    const QString cleaned = tag.toString().trimmed().toLower();
    if (cleaned.isEmpty()) {
        return {};
    }
    return select(cleaned);
}

QList<HtmlNode> HtmlNode::findByClass(QStringView cls) const {
    const QString cleaned = cls.toString().trimmed();
    if (cleaned.isEmpty()) {
        return {};
    }
    return select(QStringLiteral(R"([class~="%1"])").arg(escapeCssAttrValue(cleaned)));
}

HtmlNode HtmlNode::findById(QStringView id) const {
    const QString cleaned = id.toString().trimmed();
    if (cleaned.isEmpty()) {
        return {};
    }
    return selectFirst(QStringLiteral(R"([id="%1"])").arg(escapeCssAttrValue(cleaned)));
}

HtmlNode HtmlNode::findFirstByTag(QStringView tag) const {
    const QString cleaned = tag.toString().trimmed().toLower();
    if (cleaned.isEmpty()) {
        return {};
    }
    return selectFirst(cleaned);
}

HtmlNode HtmlNode::findFirstByClass(QStringView cls) const {
    const QString cleaned = cls.toString().trimmed();
    if (cleaned.isEmpty()) {
        return {};
    }
    return selectFirst(QStringLiteral(R"([class~="%1"])").arg(escapeCssAttrValue(cleaned)));
}

HtmlDocument::HtmlDocument(std::shared_ptr<lxb_html_document> doc) noexcept : m_doc(std::move(doc)) {}

HtmlDocument HtmlDocument::parse(const QByteArray& utf8Html) {
    lxb_html_document_t* raw = lxb_html_document_create();
    if (raw == nullptr) {
        return {};
    }
    const auto* data = reinterpret_cast<const lxb_char_t*>(utf8Html.constData());
    const auto len = static_cast<std::size_t>(utf8Html.size());
    if (lxb_html_document_parse(raw, data != nullptr ? data : reinterpret_cast<const lxb_char_t*>(""), len) !=
        LXB_STATUS_OK) {
        lxb_html_document_destroy(raw);
        return {};
    }
    std::shared_ptr<lxb_html_document> owned(raw, [](lxb_html_document* doc) {
        if (doc != nullptr) {
            lxb_html_document_destroy(doc);
        }
    });
    return HtmlDocument(std::move(owned));
}

HtmlDocument HtmlDocument::parse(const QString& html) {
    return parse(html.toUtf8());
}

HtmlDocument HtmlDocument::parse(const char* utf8Html) {
    if (utf8Html == nullptr) {
        return parse(QByteArray{});
    }
    return parse(QByteArray(utf8Html, static_cast<qsizetype>(std::strlen(utf8Html))));
}

bool HtmlDocument::isValid() const noexcept {
    return m_doc != nullptr;
}

HtmlNode HtmlDocument::root() const {
    if (!m_doc) {
        return {};
    }
    return HtmlNode(m_doc, lxb_dom_interface_node(m_doc.get()));
}

QList<HtmlNode> HtmlDocument::select(QStringView cssSelector) const {
    return root().select(cssSelector);
}

HtmlNode HtmlDocument::selectFirst(QStringView cssSelector) const {
    return root().selectFirst(cssSelector);
}

QList<HtmlNode> HtmlDocument::findByTag(QStringView tag) const {
    return root().findByTag(tag);
}

QList<HtmlNode> HtmlDocument::findByClass(QStringView cls) const {
    return root().findByClass(cls);
}

HtmlNode HtmlDocument::findById(QStringView id) const {
    return root().findById(id);
}

HtmlNode HtmlDocument::findFirstByTag(QStringView tag) const {
    return root().findFirstByTag(tag);
}

HtmlNode HtmlDocument::findFirstByClass(QStringView cls) const {
    return root().findFirstByClass(cls);
}

} // namespace btsearcher
