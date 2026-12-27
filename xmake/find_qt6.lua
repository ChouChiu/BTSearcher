-- SPDX-License-Identifier: AGPL-3.0-or-later

import("core.base.global")
import("core.base.semver")
import("core.cache.memcache")
import("core.project.config")
import("detect.sdks.find_qt")

local function _is_qt6(qt)
    if not qt or not qt.sdkver then
        return false
    end
    local ver = semver.try_parse(qt.sdkver)
    return ver ~= nil and ver:ge("6.0.0")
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
        qt = find_qt(nil, {verbose = false, force = opt.force})
        if not _is_qt6(qt) then
            qt = find_qt(nil, {version = "6.0.0", force = true, verbose = opt.verbose})
        elseif opt.verbose then
            cprint("checking for Qt6 SDK ... ${color.success}%s (%s)", qt.sdkdir, qt.sdkver)
        end
    end

    if not _is_qt6(qt) then
        local found = qt and (tostring(qt.sdkdir) .. " (" .. tostring(qt.sdkver) .. ")") or "none"
        raise("Qt 6 SDK is required, but found: %s. Pass `xmake f --qt=/path/to/qt6` or install Qt 6.", found)
    end

    memcache.set("btsearcher.qt6", "sdk", qt)
    return qt
end
