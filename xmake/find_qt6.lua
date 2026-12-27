-- SPDX-License-Identifier: AGPL-3.0-or-later

import("core.base.global")
import("core.base.semver")
import("core.cache.memcache")
import("core.project.config")
import("detect.sdks.find_qt")

local MIN_QT_VERSION = "6.9.0"

local function _is_supported_qt6(qt)
    if not qt or not qt.sdkver then
        return false
    end
    local ver = semver.try_parse(qt.sdkver)
    return ver ~= nil and ver:major() == 6 and ver:ge(MIN_QT_VERSION)
end

local function _candidate_env_sdkdir()
    local root = os.getenv("QT_ROOT_DIR")
    if root and #root > 0 and os.isdir(root) then
        return root
    end
    local qt6_dir = os.getenv("Qt6_DIR")
    if qt6_dir and #qt6_dir > 0 and os.isdir(qt6_dir) then
        -- Typical layout: <prefix>/lib/cmake/Qt6 -> <prefix>
        local p = path.normalize(qt6_dir)
        local candidate = path.directory(path.directory(path.directory(p)))
        if os.isdir(path.join(candidate, "bin")) then
            return candidate
        end
    end
    local qtdir = os.getenv("QTDIR")
    if qtdir and #qtdir > 0 and os.isdir(qtdir) then
        return qtdir
    end
    return nil
end

function main(opt)
    opt = opt or {}
    if not opt.force then
        local cached = memcache.get("btsearcher.qt6", "sdk")
        if cached then
            return cached
        end
    end

    local explicit_sdk = opt.sdkdir or config.get("qt") or global.get("qt")
    local env_sdk = _candidate_env_sdkdir()
    local qt = nil

    if explicit_sdk and #explicit_sdk > 0 then
        qt = find_qt(explicit_sdk, {verbose = opt.verbose, force = opt.force})
    elseif env_sdk then
        qt = find_qt(env_sdk, {verbose = opt.verbose, force = true})
    else
        local first_qt = find_qt(nil, {verbose = false, force = opt.force})
        if _is_supported_qt6(first_qt) then
            qt = first_qt
            if opt.verbose then
                cprint("checking for Qt6 SDK ... ${color.success}%s (%s)", qt.sdkdir, qt.sdkver)
            end
        else
            qt = find_qt(nil, {version = MIN_QT_VERSION, force = true, verbose = opt.verbose}) or first_qt
        end
    end

    if not _is_supported_qt6(qt) then
        if qt and qt.sdkver then
            raise("Qt %s+ is required, but detected Qt %s at %s. Pass `xmake f --qt=/path/to/qt6` or set QT_ROOT_DIR to a Qt %s+ SDK.",
                MIN_QT_VERSION, tostring(qt.sdkver), tostring(qt.sdkdir), MIN_QT_VERSION)
        end
        raise("Qt %s+ SDK is required, but none was found. Pass `xmake f --qt=/path/to/qt6` or set QT_ROOT_DIR to a Qt %s+ SDK.",
            MIN_QT_VERSION, MIN_QT_VERSION)
    end

    memcache.set("btsearcher.qt6", "sdk", qt)
    return qt
end
