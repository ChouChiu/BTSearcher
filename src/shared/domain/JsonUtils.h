// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QString>
#include <QtTypes>

#include <nlohmann/json.hpp>

#include <cmath>
#include <concepts>
#include <limits>
#include <string>
#include <string_view>

namespace btsearcher {

[[nodiscard]] inline QString jsonString(const nlohmann::json& value) {
    if (value.is_string()) {
        return QString::fromStdString(value.get<std::string>());
    }
    if (value.is_number_integer()) {
        return QString::number(value.get<qint64>());
    }
    if (value.is_number_unsigned()) {
        return QString::number(value.get<quint64>());
    }
    if (value.is_number_float()) {
        return QString::number(value.get<double>());
    }
    if (value.is_boolean()) {
        return value.get<bool>() ? QStringLiteral("true") : QStringLiteral("false");
    }
    return {};
}

[[nodiscard]] inline QString jsonString(const nlohmann::json& obj, std::string_view key, const QString& fallback = {}) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    const QString extracted = jsonString(*it);
    return (!extracted.isEmpty() || it->is_string()) ? extracted : fallback;
}

[[nodiscard]] inline qint64 jsonInt64(const nlohmann::json& value, qint64 fallback = 0) {
    if (value.is_number_integer()) {
        return value.get<qint64>();
    }
    if (value.is_number_unsigned()) {
        const auto u = value.get<quint64>();
        if (u > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
            return fallback;
        }
        return static_cast<qint64>(u);
    }
    if (value.is_number_float()) {
        const double d = value.get<double>();
        if (!std::isfinite(d)) {
            return fallback;
        }
        return static_cast<qint64>(std::llround(d));
    }
    if (value.is_string()) {
        bool ok = false;
        const qint64 parsed = QString::fromStdString(value.get<std::string>()).trimmed().toLongLong(&ok);
        return ok ? parsed : fallback;
    }
    return fallback;
}

[[nodiscard]] inline qint64 jsonInt64(const nlohmann::json& obj, std::string_view key, qint64 fallback = 0) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    return jsonInt64(*it, fallback);
}

[[nodiscard]] inline int jsonInt(const nlohmann::json& value, int fallback = 0) {
    const qint64 v = jsonInt64(value, static_cast<qint64>(fallback));
    if (v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max()) {
        return fallback;
    }
    return static_cast<int>(v);
}

[[nodiscard]] inline int jsonInt(const nlohmann::json& obj, std::string_view key, int fallback = 0) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    return jsonInt(*it, fallback);
}

[[nodiscard]] inline double jsonDouble(const nlohmann::json& value, double fallback = 0.0) {
    if (value.is_number()) {
        const double d = value.get<double>();
        return std::isfinite(d) ? d : fallback;
    }
    if (value.is_string()) {
        bool ok = false;
        const double parsed = QString::fromStdString(value.get<std::string>()).trimmed().toDouble(&ok);
        return (ok && std::isfinite(parsed)) ? parsed : fallback;
    }
    return fallback;
}

[[nodiscard]] inline double jsonDouble(const nlohmann::json& obj, std::string_view key, double fallback = 0.0) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    return jsonDouble(*it, fallback);
}

template <std::same_as<bool> Bool = bool>
[[nodiscard]] inline bool jsonBool(const nlohmann::json& value, Bool fallback = false) {
    if (value.is_boolean()) {
        return value.get<bool>();
    }
    if (value.is_number_integer()) {
        return value.get<qint64>() != 0;
    }
    if (value.is_number_unsigned()) {
        return value.get<quint64>() != 0;
    }
    if (value.is_string()) {
        const QString s = QString::fromStdString(value.get<std::string>()).trimmed().toLower();
        if (s == QLatin1String("true") || s == QLatin1String("1") || s == QLatin1String("yes")) {
            return true;
        }
        if (s == QLatin1String("false") || s == QLatin1String("0") || s == QLatin1String("no")) {
            return false;
        }
    }
    return fallback;
}

[[nodiscard]] inline bool jsonBool(const nlohmann::json& obj, std::string_view key, bool fallback = false) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    return jsonBool(*it, fallback);
}

} // namespace btsearcher
