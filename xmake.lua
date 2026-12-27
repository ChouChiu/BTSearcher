-- SPDX-License-Identifier: AGPL-3.0-or-later

set_project("BTSearcher")
set_version("1.0.0")
set_xmakever("2.9.0")

set_languages("c17", "cxx23")
add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "build", lsp = "clangd"})

option("tests")
    set_default(true)
    set_showmenu(true)
    set_description("Build automated unit and GUI smoke tests")
option_end()

option("system_deps")
    set_default(is_plat("linux"))
    set_showmenu(true)
    set_description("Prefer system pkg-config packages for third-party libraries")
option_end()

option("ccache")
    set_default(true)
    set_showmenu(true)
    set_description("Enable ccache compiler launcher when available")
option_end()

if get_config("ccache") == false then
    set_policy("build.ccache", false)
end

includes("xmake/qt6.lua")
includes("xmake/packages.lua")
includes("xmake/tasks.lua")
includes("src/xmake.lua")
if get_config("tests") ~= false then
    includes("tests/xmake.lua")
end
