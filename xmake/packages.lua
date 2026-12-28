-- SPDX-License-Identifier: AGPL-3.0-or-later

-- Custom local package definitions for libraries built from source or matched
-- against the active Qt 6 SDK without relying on CMake or vcpkg.

package("lexbor")
    set_homepage("https://lexbor.com")
    set_description("Fast HTML5/CSS/DOM/Selectors engine in pure C")
    set_license("Apache-2.0")

    add_urls("https://github.com/lexbor/lexbor/archive/refs/tags/v$(version).tar.gz")
    add_versions("3.0.0", "eafaa79ef9871f0bbb1978eda8677d184f7ecdcaa203d7cd25b3f86e32c014c2")

    add_extsources("pkgconfig::lexbor")

    on_install(function (package)
        local xmake_src = [[
add_rules("mode.debug", "mode.release")
set_languages("c99")

target("lexbor")
    set_kind("static")
    add_defines("LEXBOR_STATIC", "LEXBOR_WITHOUT_THREADS")
    if not is_plat("windows", "mingw") then
        add_defines("_POSIX_C_SOURCE=199309L")
        add_cxflags("-fPIC")
    end
    add_includedirs("source")
    add_files("source/lexbor/**.c|ports/**.c")
    if is_plat("windows", "mingw") then
        add_files("source/lexbor/ports/windows_nt/**.c")
    else
        add_files("source/lexbor/ports/posix/**.c")
    end
    add_headerfiles("source/(lexbor/**.h)")
]]
        io.writefile("xmake.lua", xmake_src)
        import("package.tools.xmake").install(package)
        package:add("defines", "LEXBOR_STATIC")
    end)

    on_test(function (package)
        assert(package:has_cfuncs("lxb_html_document_create", {includes = "lexbor/html/html.h"}))
    end)
package_end()

package("rapidfuzz")
    set_kind("library", {headeronly = true})
    set_homepage("https://github.com/rapidfuzz/rapidfuzz-cpp")
    set_description("Rapid fuzzy string matching in C++")
    set_license("MIT")

    add_urls("https://github.com/rapidfuzz/rapidfuzz-cpp/archive/refs/tags/v$(version).tar.gz")
    add_versions("4.1.0", "7bee32eb3bc342c5ecedd877eb853cc46aa0d3dff1e1bb62571da61f70f3eaeb")

    on_install(function (package)
        os.cp("rapidfuzz", package:installdir("include"))
    end)

    on_test(function (package)
        assert(package:check_cxxsnippets({test = [[
            #include <rapidfuzz/fuzz.hpp>
            void test() {
                (void)rapidfuzz::fuzz::ratio("abc", "abc");
            }
        ]]}, {configs = {languages = "c++17"}}))
    end)
package_end()

package("qt6keychain")
    set_homepage("https://github.com/frankosterfeld/qtkeychain")
    set_description("Platform-independent Qt 6 API for storing passwords securely")
    set_license("BSD-3-Clause")

    add_urls("https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/$(version).tar.gz")
    add_versions("0.18.0", "837af59f2b950760a73eff81ccae817f7d3051183b447438dc610bb984a41691")

    add_configs("qt_ver", {description = "Active Qt 6 SDK version for cache keying", default = "6", type = "string"})

    on_fetch("linux", function (package, opt)
        if opt.system == false then
            return
        end
        import("find_qt6", {rootdir = path.join(os.projectdir(), "xmake")})
        import("lib.detect.find_path")
        import("lib.detect.find_library")

        local qt = find_qt6()
        -- Only reuse system libqt6keychain when Qt 6 itself is the system Qt,
        -- avoiding ABI mismatches against a standalone Qt 6.12 SDK (e.g. aqtinstall in CI).
        local sdkdir = path.normalize(qt.sdkdir or "")
        if sdkdir ~= "/usr" and sdkdir ~= "/usr/local" then
            return
        end

        local incdir = find_path("qt6keychain/keychain.h", {"/usr/include", "/usr/local/include"})
        local libinfo = find_library("qt6keychain", {
            qt.libdir,
            "/usr/lib",
            "/usr/lib64",
            "/usr/lib/x86_64-linux-gnu",
            "/usr/lib/aarch64-linux-gnu",
            "/usr/local/lib"
        })
        if incdir and libinfo then
            return {
                sysincludedirs = {incdir},
                linkdirs = {libinfo.linkdir},
                links = {libinfo.link}
            }
        end
    end)

    on_install(function (package)
        import("find_qt6", {rootdir = path.join(os.projectdir(), "xmake")})
        import("lib.detect.find_file")
        import("lib.detect.find_package")

        local qt = find_qt6()

        -- Static export header
        io.writefile("qtkeychain/qkeychain_export.h", [[#ifndef QKEYCHAIN_EXPORT_H
#define QKEYCHAIN_EXPORT_H

#define QKEYCHAIN_EXPORT
#define QKEYCHAIN_NO_EXPORT

#endif // QKEYCHAIN_EXPORT_H
]])

        local libsecret_info = nil
        local kwallet_extra = ""
        if package:is_plat("linux") then
            local search_dirs = {}
            if qt.bindir_host then table.insert(search_dirs, qt.bindir_host) end
            if qt.bindir then table.insert(search_dirs, qt.bindir) end
            if qt.libexecdir_host then table.insert(search_dirs, qt.libexecdir_host) end
            if qt.libexecdir then table.insert(search_dirs, qt.libexecdir) end

            local qdbusxml2cpp = find_file("qdbusxml2cpp", search_dirs)
            assert(qdbusxml2cpp and os.isexec(qdbusxml2cpp), "Qt6 qdbusxml2cpp not found!")
            os.vrunv(qdbusxml2cpp, {
                "-c", "KWalletInterface",
                "-p", "qtkeychain/kwallet_interface",
                "qtkeychain/org.kde.KWallet.xml"
            })

            libsecret_info = find_package("pkgconfig::libsecret-1")
            if libsecret_info then
                local incs = {}
                for _, d in ipairs(libsecret_info.sysincludedirs or libsecret_info.includedirs or {}) do
                    table.insert(incs, string.format("%q", d))
                end
                kwallet_extra = string.format([[
    add_defines("HAVE_LIBSECRET=1")
    add_sysincludedirs(%s)
]], table.concat(incs, ", "))
            end
        end

        local xmake_src = string.format([[
add_rules("mode.debug", "mode.release")
set_languages("cxx17")

target("qt6keychain")
    add_rules("qt.static")
    add_frameworks("QtCore")
    add_includedirs(".", "qtkeychain")
    add_files("qtkeychain/keychain.cpp", "qtkeychain/keychain.h", "qtkeychain/keychain_p.h")
    if is_plat("linux") then
        add_frameworks("QtDBus")
        add_defines("KEYCHAIN_DBUS=1")
        add_files(
            "qtkeychain/keychain_unix.cpp",
            "qtkeychain/gnomekeyring.cpp",
            "qtkeychain/gnomekeyring_p.h",
            "qtkeychain/libsecret.cpp",
            "qtkeychain/plaintextstore.cpp",
            "qtkeychain/kwallet_interface.cpp",
            "qtkeychain/kwallet_interface.h"
        )
%s
    elseif is_plat("windows", "mingw") then
        add_defines("USE_CREDENTIAL_STORE=1", "UNICODE")
        add_files("qtkeychain/keychain_win.cpp")
        add_syslinks("crypt32")
    elseif is_plat("macosx") then
        add_files("qtkeychain/keychain_apple.mm")
        add_frameworks("Foundation", "Security")
    end
    add_headerfiles("qtkeychain/keychain.h", "qtkeychain/qkeychain_export.h", {prefixdir = "qt6keychain"})
]], kwallet_extra)

        io.writefile("xmake.lua", xmake_src)
        import("package.tools.xmake").install(package, {
            "--qt=" .. qt.sdkdir,
            "--qt_sdkver=" .. qt.sdkver
        })

        if package:is_plat("linux") then
            package:add("syslinks", "Qt6DBus")
            if libsecret_info then
                if libsecret_info.linkdirs then
                    package:add("linkdirs", table.unpack(table.wrap(libsecret_info.linkdirs)))
                end
                if libsecret_info.links then
                    package:add("syslinks", table.unpack(table.wrap(libsecret_info.links)))
                end
            end
        elseif package:is_plat("windows", "mingw") then
            package:add("syslinks", "crypt32")
        elseif package:is_plat("macosx") then
            package:add("frameworks", "Foundation", "Security")
        end
    end)
package_end()

package("elawidgettools")
    set_homepage("https://github.com/Liniyous/ElaWidgetTools")
    set_description("Fluent-UI widget library for Qt 6 (with BTSearcher patches)")
    set_license("MIT")

    add_urls("https://github.com/Liniyous/ElaWidgetTools/archive/d4893194681999b76f03769ff5e49ffd8d17469c.tar.gz")
    add_versions("2.0.0+d489319", "980e08dae656d1dbb623a5065f72d6dcda456f60546298b1bc0e311d52035c0f")

    add_configs("patch_hash", {description = "Hash of xmake/patch_ela.lua", default = "0", type = "string"})
    add_configs("qt_ver", {description = "Active Qt 6 SDK version for cache keying", default = "6", type = "string"})

    on_install(function (package)
        import("find_qt6", {rootdir = path.join(os.projectdir(), "xmake")})
        import("patch_ela", {rootdir = path.join(os.projectdir(), "xmake")})

        local qt = find_qt6()
        patch_ela(os.curdir())

        local xmake_src = [[
add_rules("mode.debug", "mode.release")
set_languages("cxx17")

target("ElaWidgetTools")
    add_rules("qt.static")
    add_frameworks("QtCore", "QtGui", "QtWidgets", "QtCorePrivate", "QtGuiPrivate", "QtWidgetsPrivate")
    add_defines("ELAWIDGETTOOLS_LIBRARY", "ELAWIDGETTOOLS_STATIC")
    if not is_plat("windows") then
        add_cxxflags("-w")
    end
    add_includedirs(
        "ElaWidgetTools",
        "ElaWidgetTools/private",
        "ElaWidgetTools/Development",
        "ElaWidgetTools/Development/Command"
    )
    add_files(
        "ElaWidgetTools/*.cpp",
        "ElaWidgetTools/*.h",
        "ElaWidgetTools/private/*.cpp",
        "ElaWidgetTools/private/*.h",
        "ElaWidgetTools/Development/*.cpp",
        "ElaWidgetTools/Development/*.h",
        "ElaWidgetTools/Development/Command/*.cpp",
        "ElaWidgetTools/Development/Command/*.h",
        "ElaWidgetTools/ElaWidgetTools.qrc"
    )
    if is_plat("windows", "mingw") then
        add_syslinks("d3d11", "dxgi")
    end
    add_headerfiles("ElaWidgetTools/*.h")
    add_headerfiles("ElaWidgetTools/(private/*.h)")
    add_headerfiles("ElaWidgetTools/(Development/*.h)")
    add_headerfiles("ElaWidgetTools/(Development/Command/*.h)")
]]
        io.writefile("xmake.lua", xmake_src)
        import("package.tools.xmake").install(package, {
            "--qt=" .. qt.sdkdir,
            "--qt_sdkver=" .. qt.sdkver
        })

        package:add("defines", "ELAWIDGETTOOLS_STATIC")
        package:add("includedirs",
            "include",
            "include/private",
            "include/Development",
            "include/Development/Command"
        )
        if package:is_plat("windows", "mingw") then
            package:add("syslinks", "d3d11", "dxgi")
        end
    end)
package_end()

-- Resolve third-party requirements
local _patch_hash = hash.sha256(path.join(os.scriptdir(), "patch_ela.lua")):sub(1, 12)
local _qt_key = get_config("qt") or os.getenv("QT_ROOT_DIR") or os.getenv("Qt6_DIR") or "system"
_qt_key = hash.strhash32(_qt_key)

local _use_system_deps = get_config("system_deps")
if _use_system_deps == nil then
    _use_system_deps = is_plat("linux")
end
local _build_tests = (get_config("tests") ~= false)

if _use_system_deps then
    add_requires("pkgconfig::pugixml", {alias = "pugixml"})
    add_requires("pkgconfig::spdlog", {alias = "spdlog"})
    add_requires("pkgconfig::nlohmann_json", {alias = "nlohmann_json"})
    add_requires("pkgconfig::re2", {alias = "re2"})
    if _build_tests then
        add_requires("pkgconfig::gtest", {alias = "gtest"})
    end
else
    add_requires("pugixml", "spdlog", "nlohmann_json", "re2")
    if _build_tests then
        add_requires("gtest")
    end
end

add_requires("lexbor 3.0.0")
add_requires("rapidfuzz 4.1.0")
add_requires("cppcodec")
add_requires("ada")
add_requires("sqlitecpp")
add_requires("qt6keychain 0.18.0", {configs = {qt_ver = _qt_key}})
add_requires("elawidgettools 2.0.0+d489319", {configs = {patch_hash = _patch_hash, qt_ver = _qt_key}})
