// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

namespace btsearcher {

class Cp1251Codec {
public:
    [[nodiscard]] static QString decode(const QByteArray& cp1251Bytes);
    [[nodiscard]] static QByteArray encode(const QString& text);
    [[nodiscard]] static QByteArray decodeToUtf8(const QByteArray& cp1251Bytes);
    [[nodiscard]] static QByteArray encodeFromUtf8(const QByteArray& utf8Bytes);
    [[nodiscard]] static QByteArray percentEncodeCp1251(const QString& text, bool spaceAsPlus = false);
};

} // namespace btsearcher
