// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/HtmlDocument.h"

#include <QSet>
#include <QStringList>

#include <lexbor/css/css.h>
#include <lexbor/html/html.h>
#include <lexbor/selectors/selectors.h>

#include <cstddef>
#include <cstring>
#include <utility>

namespace btsearcher {

namespace detail {

struct HtmlDocumentState {
    lxb_html_document_t* doc = nullptr;
    lxb_css_parser_t* cssParser = nullptr;
    lxb_css_memory_t* cssMemory = nullptr;
    lxb_selectors_t* selectors = nullptr;

    explicit HtmlDocumentState(lxb_html_document_t* d) noexcept : doc(d) {}

    HtmlDocumentState(const HtmlDocumentState&) = delete;
    HtmlDocumentState& operator=(const HtmlDocumentState&) = delete;

    ~HtmlDocumentState() {
        if (selectors != nullptr) {
            lxb_selectors_destroy(selectors, true);
            selectors = nullptr;
        }
        if (cssParser != nullptr) {
            lxb_css_parser_memory_set(cssParser, nullptr);
            lxb_css_parser_destroy(cssParser, true);
            cssParser = nullptr;
        }
        if (cssMemory != nullptr) {
            lxb_css_memory_destroy(cssMemory, true);
            cssMemory = nullptr;
        }
        if (doc != nullptr) {
            lxb_html_document_destroy(doc);
            doc = nullptr;
        }
    }

    bool ensureCssEngine() noexcept {
        if (cssParser == nullptr) {
            cssParser = lxb_css_parser_create();
            if (cssParser == nullptr || lxb_css_parser_init(cssParser, nullptr) != LXB_STATUS_OK) {
                if (cssParser != nullptr) {
                    lxb_css_parser_destroy(cssParser, true);
                    cssParser = nullptr;
                }
                return false;
            }
        }
        if (cssMemory == nullptr) {
            cssMemory = lxb_css_memory_create();
            if (cssMemory == nullptr || lxb_css_memory_init(cssMemory, 128) != LXB_STATUS_OK) {
                if (cssMemory != nullptr) {
                    lxb_css_memory_destroy(cssMemory, true);
                    cssMemory = nullptr;
                }
                return false;
            }
        }
        if (selectors == nullptr) {
            selectors = lxb_selectors_create();
            if (selectors == nullptr || lxb_selectors_init(selectors) != LXB_STATUS_OK) {
                if (selectors != nullptr) {
                    lxb_selectors_destroy(selectors, true);
                    selectors = nullptr;
                }
                return false;
            }
        }
        return true;
    }
};

} // namespace detail

namespace {

struct SelectContext {
    std::shared_ptr<detail::HtmlDocumentState> state;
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
    ctx->matches.append(HtmlNode(ctx->state, node));
    return ctx->stopAtFirst ? LXB_STATUS_STOP : LXB_STATUS_OK;
}

QList<HtmlNode> runCssSelect(const std::shared_ptr<detail::HtmlDocumentState>& state, lxb_dom_node* root,
                             QStringView cssSelector, bool stopAtFirst) {
    if (!state || state->doc == nullptr || root == nullptr) {
        return {};
    }
    const QByteArray selectorUtf8 = cssSelector.toString().trimmed().toUtf8();
    if (selectorUtf8.isEmpty()) {
        return {};
    }
    if (!state->ensureCssEngine()) {
        return {};
    }

    lxb_css_parser_clean(state->cssParser);
    lxb_css_memory_clean(state->cssMemory);
    lxb_css_parser_memory_set(state->cssParser, state->cssMemory);

    lxb_css_selector_list_t* list =
        lxb_css_selectors_parse(state->cssParser, reinterpret_cast<const lxb_char_t*>(selectorUtf8.constData()),
                                static_cast<std::size_t>(selectorUtf8.size()));
    if (list == nullptr || state->cssParser->status != LXB_STATUS_OK) {
        return {};
    }

    SelectContext ctx;
    ctx.state = state;
    ctx.stopAtFirst = stopAtFirst;

    (void)lxb_selectors_find(state->selectors, root, list, onSelectorMatch, &ctx);
    return ctx.matches;
}

template <typename Callback> void walkDescendantElements(lxb_dom_node_t* root, Callback&& onElement) {
    if (root == nullptr) {
        return;
    }
    lxb_dom_node_t* node = root->first_child;
    while (node != nullptr && node != root) {
        if (node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            if (!onElement(lxb_dom_interface_element(node), node)) {
                return;
            }
        }
        if (node->first_child != nullptr) {
            node = node->first_child;
        } else {
            while (node != root && node->next == nullptr) {
                node = node->parent;
            }
            if (node == root || node == nullptr) {
                break;
            }
            node = node->next;
        }
    }
}

bool isAsciiWhitespace(unsigned char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f';
}

bool classListContains(const lxb_char_t* classAttr, std::size_t attrLen, const char* target,
                       std::size_t targetLen) noexcept {
    if (classAttr == nullptr || attrLen < targetLen || targetLen == 0) {
        return false;
    }
    std::size_t i = 0;
    while (i < attrLen) {
        while (i < attrLen && isAsciiWhitespace(classAttr[i])) {
            ++i;
        }
        const std::size_t tokenStart = i;
        while (i < attrLen && !isAsciiWhitespace(classAttr[i])) {
            ++i;
        }
        const std::size_t tokenLen = i - tokenStart;
        if (tokenLen == targetLen && std::memcmp(classAttr + tokenStart, target, targetLen) == 0) {
            return true;
        }
    }
    return false;
}

bool isSkippedTextTag(const char* name, std::size_t len) noexcept {
    return (len == 6 && std::memcmp(name, "script", 6) == 0) || (len == 5 && std::memcmp(name, "style", 5) == 0) ||
           (len == 8 && std::memcmp(name, "noscript", 8) == 0);
}

bool isBlockBreakTag(const char* name, std::size_t len) noexcept {
    if (len == 1) {
        return name[0] == 'p';
    }
    if (len == 2) {
        return std::memcmp(name, "br", 2) == 0 || std::memcmp(name, "li", 2) == 0 || std::memcmp(name, "tr", 2) == 0 ||
               std::memcmp(name, "hr", 2) == 0 || std::memcmp(name, "dt", 2) == 0 || std::memcmp(name, "dd", 2) == 0 ||
               (name[0] == 'h' && name[1] >= '1' && name[1] <= '6');
    }
    if (len == 3) {
        return std::memcmp(name, "div", 3) == 0 || std::memcmp(name, "pre", 3) == 0;
    }
    return (len == 10 && std::memcmp(name, "blockquote", 10) == 0) ||
           (len == 7 && std::memcmp(name, "section", 7) == 0) || (len == 7 && std::memcmp(name, "article", 7) == 0);
}

void collectPlainText(lxb_dom_node_t* node, QString& out) {
    for (lxb_dom_node_t* child = node->first_child; child != nullptr; child = child->next) {
        if (child->type == LXB_DOM_NODE_TYPE_TEXT) {
            const auto* textNode = lxb_dom_interface_text(child);
            const lexbor_str_t& data = textNode->char_data.data;
            if (data.data != nullptr && data.length > 0) {
                out.append(
                    QString::fromUtf8(reinterpret_cast<const char*>(data.data), static_cast<qsizetype>(data.length)));
            }
            continue;
        }
        if (child->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            std::size_t nameLen = 0;
            const lxb_char_t* rawName = lxb_dom_element_local_name(lxb_dom_interface_element(child), &nameLen);
            const auto* name = reinterpret_cast<const char*>(rawName);
            if (name != nullptr && isSkippedTextTag(name, nameLen)) {
                continue;
            }
            const bool blockBreak = (name != nullptr && isBlockBreakTag(name, nameLen));
            if (blockBreak && !out.isEmpty() && !out.back().isSpace()) {
                out.append(QLatin1Char(' '));
            }
            collectPlainText(child, out);
            if (blockBreak && !out.isEmpty() && !out.back().isSpace()) {
                out.append(QLatin1Char(' '));
            }
        }
    }
}

} // namespace

HtmlNode::HtmlNode(std::shared_ptr<detail::HtmlDocumentState> state, lxb_dom_node* node) noexcept
    : m_state(std::move(state)), m_node(node) {}

bool HtmlNode::isValid() const noexcept {
    return m_state != nullptr && m_state->doc != nullptr && m_node != nullptr;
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
    if (!isValid() || m_node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
        return false;
    }
    const QByteArray target = cls.toString().trimmed().toUtf8();
    if (target.isEmpty()) {
        return false;
    }
    std::size_t attrLen = 0;
    const lxb_char_t* attrVal = lxb_dom_element_get_attribute(
        lxb_dom_interface_element(m_node), reinterpret_cast<const lxb_char_t*>("class"), 5, &attrLen);
    return classListContains(attrVal, attrLen, target.constData(), static_cast<std::size_t>(target.size()));
}

QString HtmlNode::innerText() const {
    if (!isValid()) {
        return {};
    }
    lxb_dom_node_t* target = m_node;
    if (target->type == LXB_DOM_NODE_TYPE_DOCUMENT) {
        lxb_dom_element_t* docElem = m_state->doc->dom_document.element;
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
            result.append(HtmlNode(m_state, child));
        }
    }
    return result;
}

QList<HtmlNode> HtmlNode::select(QStringView cssSelector) const {
    return runCssSelect(m_state, m_node, cssSelector, false);
}

HtmlNode HtmlNode::selectFirst(QStringView cssSelector) const {
    const QList<HtmlNode> matches = runCssSelect(m_state, m_node, cssSelector, true);
    return matches.isEmpty() ? HtmlNode{} : matches.first();
}

QList<HtmlNode> HtmlNode::findByTag(QStringView tag) const {
    if (!isValid()) {
        return {};
    }
    const QByteArray target = tag.toString().trimmed().toLower().toUtf8();
    if (target.isEmpty()) {
        return {};
    }
    const auto targetLen = static_cast<std::size_t>(target.size());
    QList<HtmlNode> matches;
    walkDescendantElements(m_node, [&](lxb_dom_element_t* elem, lxb_dom_node_t* node) {
        std::size_t nameLen = 0;
        const lxb_char_t* name = lxb_dom_element_local_name(elem, &nameLen);
        if (name != nullptr && nameLen == targetLen && std::memcmp(name, target.constData(), targetLen) == 0) {
            matches.append(HtmlNode(m_state, node));
        }
        return true;
    });
    return matches;
}

QList<HtmlNode> HtmlNode::findByClass(QStringView cls) const {
    if (!isValid()) {
        return {};
    }
    const QByteArray target = cls.toString().trimmed().toUtf8();
    if (target.isEmpty()) {
        return {};
    }
    const auto targetLen = static_cast<std::size_t>(target.size());
    QList<HtmlNode> matches;
    walkDescendantElements(m_node, [&](lxb_dom_element_t* elem, lxb_dom_node_t* node) {
        std::size_t attrLen = 0;
        const lxb_char_t* attrVal =
            lxb_dom_element_get_attribute(elem, reinterpret_cast<const lxb_char_t*>("class"), 5, &attrLen);
        if (classListContains(attrVal, attrLen, target.constData(), targetLen)) {
            matches.append(HtmlNode(m_state, node));
        }
        return true;
    });
    return matches;
}

HtmlNode HtmlNode::findById(QStringView id) const {
    if (!isValid()) {
        return {};
    }
    const QByteArray target = id.toString().trimmed().toUtf8();
    if (target.isEmpty()) {
        return {};
    }
    const auto targetLen = static_cast<std::size_t>(target.size());
    HtmlNode found;
    walkDescendantElements(m_node, [&](lxb_dom_element_t* elem, lxb_dom_node_t* node) {
        std::size_t attrLen = 0;
        const lxb_char_t* attrVal =
            lxb_dom_element_get_attribute(elem, reinterpret_cast<const lxb_char_t*>("id"), 2, &attrLen);
        if (attrVal != nullptr && attrLen == targetLen && std::memcmp(attrVal, target.constData(), targetLen) == 0) {
            found = HtmlNode(m_state, node);
            return false;
        }
        return true;
    });
    return found;
}

HtmlNode HtmlNode::findFirstByTag(QStringView tag) const {
    if (!isValid()) {
        return {};
    }
    const QByteArray target = tag.toString().trimmed().toLower().toUtf8();
    if (target.isEmpty()) {
        return {};
    }
    const auto targetLen = static_cast<std::size_t>(target.size());
    HtmlNode found;
    walkDescendantElements(m_node, [&](lxb_dom_element_t* elem, lxb_dom_node_t* node) {
        std::size_t nameLen = 0;
        const lxb_char_t* name = lxb_dom_element_local_name(elem, &nameLen);
        if (name != nullptr && nameLen == targetLen && std::memcmp(name, target.constData(), targetLen) == 0) {
            found = HtmlNode(m_state, node);
            return false;
        }
        return true;
    });
    return found;
}

HtmlNode HtmlNode::findFirstByClass(QStringView cls) const {
    if (!isValid()) {
        return {};
    }
    const QByteArray target = cls.toString().trimmed().toUtf8();
    if (target.isEmpty()) {
        return {};
    }
    const auto targetLen = static_cast<std::size_t>(target.size());
    HtmlNode found;
    walkDescendantElements(m_node, [&](lxb_dom_element_t* elem, lxb_dom_node_t* node) {
        std::size_t attrLen = 0;
        const lxb_char_t* attrVal =
            lxb_dom_element_get_attribute(elem, reinterpret_cast<const lxb_char_t*>("class"), 5, &attrLen);
        if (classListContains(attrVal, attrLen, target.constData(), targetLen)) {
            found = HtmlNode(m_state, node);
            return false;
        }
        return true;
    });
    return found;
}

HtmlDocument::HtmlDocument(std::shared_ptr<detail::HtmlDocumentState> state) noexcept : m_state(std::move(state)) {}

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
    return HtmlDocument(std::make_shared<detail::HtmlDocumentState>(raw));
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
    return m_state != nullptr && m_state->doc != nullptr;
}

HtmlNode HtmlDocument::root() const {
    if (!isValid()) {
        return {};
    }
    return HtmlNode(m_state, lxb_dom_interface_node(m_state->doc));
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

QString decodeHtmlEntities(const QString& text) {
    if (text.isEmpty() || !text.contains(QLatin1Char('&'))) {
        return text;
    }

    QString safeBody = text;
    static constexpr QLatin1StringView kCloseTextarea("</textarea");
    qsizetype searchPos = 0;
    while (true) {
        const qsizetype idx = safeBody.indexOf(kCloseTextarea, searchPos, Qt::CaseInsensitive);
        if (idx < 0) {
            break;
        }
        safeBody.replace(idx, 1, QStringLiteral("&lt;"));
        searchPos = idx + 4;
    }

    const HtmlDocument doc =
        HtmlDocument::parse(QStringLiteral("<textarea>\n") + safeBody + QStringLiteral("</textarea>"));
    if (!doc.isValid()) {
        return text;
    }
    const HtmlNode textarea = doc.findFirstByTag(QStringLiteral("textarea"));
    return textarea.isValid() ? textarea.innerText() : text;
}

QString stripHtmlToPlainText(const QString& html) {
    if (html.isEmpty()) {
        return {};
    }
    const QByteArray wrapped = (QStringLiteral("<body>") + html + QStringLiteral("</body>")).toUtf8();
    lxb_html_document_t* raw = lxb_html_document_create();
    if (raw == nullptr) {
        return html.trimmed();
    }
    if (lxb_html_document_parse(raw, reinterpret_cast<const lxb_char_t*>(wrapped.constData()),
                                static_cast<std::size_t>(wrapped.size())) != LXB_STATUS_OK) {
        lxb_html_document_destroy(raw);
        return html.trimmed();
    }

    QString out;
    out.reserve(html.size());
    lxb_dom_node_t* rootNode = nullptr;
    if (lxb_html_body_element_t* body = lxb_html_document_body_element(raw); body != nullptr) {
        rootNode = lxb_dom_interface_node(body);
    } else if (raw->dom_document.element != nullptr) {
        rootNode = lxb_dom_interface_node(raw->dom_document.element);
    }
    if (rootNode != nullptr) {
        collectPlainText(rootNode, out);
    }
    lxb_html_document_destroy(raw);
    return out.simplified();
}

} // namespace btsearcher
