// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/encoding/Cp1251Codec.h"

#include <array>
#include <cstdint>

namespace btsearcher {
namespace {

constexpr std::array<char16_t, 128> kCp1251ToUnicode = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A,
    0x040C, 0x040B, 0x040F, 0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0xFFFD, 0x2122,
    0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F, 0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6,
    0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407, 0x00B0, 0x00B1, 0x0406, 0x0456,
    0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457, 0x0410,
    0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D,
    0x041E, 0x041F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A,
    0x042B, 0x042C, 0x042D, 0x042E, 0x042F, 0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
    0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0444,
    0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
};

constexpr char unicodeToCp1251(char16_t cp) noexcept {
    if (cp < 0x80) {
        return static_cast<char>(cp);
    }
    // Fast path for standard Cyrillic А-Я, а-я (0x0410..0x044F -> 0xC0..0xFF)
    if (cp >= 0x0410 && cp <= 0x044F) {
        return static_cast<char>(0xC0 + (cp - 0x0410));
    }
    if (cp == 0x0401) {
        return static_cast<char>(0xA8);
    }
    if (cp == 0x0451) {
        return static_cast<char>(0xB8);
    }
    for (std::size_t i = 0; i < 64; ++i) {
        if (kCp1251ToUnicode[i] == cp && cp != 0xFFFD) {
            return static_cast<char>(0x80 + i);
        }
    }
    return '?';
}

constexpr bool isUnreservedUriByte(std::uint8_t byte) noexcept {
    return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') ||
           byte == '-' || byte == '_' || byte == '.' || byte == '~';
}

} // namespace

QString Cp1251Codec::decode(const QByteArray& cp1251Bytes) {
    QString result;
    result.reserve(cp1251Bytes.size());

    for (const char raw : cp1251Bytes) {
        const auto byte = static_cast<std::uint8_t>(raw);
        if (byte < 0x80) {
            result.append(QChar(byte));
        } else {
            result.append(QChar(kCp1251ToUnicode[byte - 0x80]));
        }
    }
    return result;
}

QByteArray Cp1251Codec::encode(const QString& text) {
    QByteArray result;
    result.reserve(text.size());

    for (const QChar ch : text) {
        result.append(unicodeToCp1251(ch.unicode()));
    }
    return result;
}

QByteArray Cp1251Codec::decodeToUtf8(const QByteArray& cp1251Bytes) {
    return decode(cp1251Bytes).toUtf8();
}

QByteArray Cp1251Codec::encodeFromUtf8(const QByteArray& utf8Bytes) {
    return encode(QString::fromUtf8(utf8Bytes));
}

QByteArray Cp1251Codec::percentEncodeCp1251(const QString& text, bool spaceAsPlus) {
    static constexpr char kHexDigits[] = "0123456789ABCDEF";
    const QByteArray encoded = encode(text);

    QByteArray out;
    out.reserve(encoded.size() * 3);

    for (const char raw : encoded) {
        const auto byte = static_cast<std::uint8_t>(raw);
        if (isUnreservedUriByte(byte)) {
            out.append(static_cast<char>(byte));
        } else if (byte == ' ' && spaceAsPlus) {
            out.append('+');
        } else {
            const auto ubyte = static_cast<unsigned int>(byte);
            out.append('%');
            out.append(kHexDigits[(ubyte >> 4U) & 0x0FU]);
            out.append(kHexDigits[ubyte & 0x0FU]);
        }
    }
    return out;
}

} // namespace btsearcher
