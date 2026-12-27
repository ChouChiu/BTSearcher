-- SPDX-License-Identifier: AGPL-3.0-or-later

-- Ensure Qt 6.9+ is selected even on Linux hosts where older Qt 5 (qmake) or Qt 6 (< 6.9) exists.
rule("btsearcher.qt6")
    add_orders("btsearcher.qt6", "qt.env")
    on_config(function (target)
        import("find_qt6", {rootdir = path.join(os.projectdir(), "xmake")})
        local qt = find_qt6({verbose = true})
        target:data_set("qt", qt)
    end)

-- Strict warnings on project sources (matching previous CMake -Wall -Wextra -Wpedantic).
rule("btsearcher.warnings")
    on_config(function (target)
        if target:has_tool("cxx", "gcc", "gxx", "clang", "clangxx") then
            target:add("cxxflags", "-Wall", "-Wextra", "-Wpedantic")
        end
    end)

-- Compile .ts translations with lrelease and embed them + LICENSE into btsearcher_app_assets qrc.
-- Passed via `set_values("btsearcher.ts_files", ...)` so xmake's built-in qt.ts rule never
-- runs lupdate and mutates checked-in .ts files.
rule("btsearcher.app_assets")
    add_deps("btsearcher.qt6", "qt.env")
    on_config(function (target)
        import("lib.detect.find_file")
        import("lib.detect.find_program")
        local qt = assert(target:data("qt"), "Qt 6.9+ SDK not found!")
        local search_dirs = {}
        if qt.bindir_host then table.insert(search_dirs, qt.bindir_host) end
        if qt.bindir then table.insert(search_dirs, qt.bindir) end
        if qt.libexecdir_host then table.insert(search_dirs, qt.libexecdir_host) end
        if qt.libexecdir then table.insert(search_dirs, qt.libexecdir) end

        local lrelease = find_file(is_host("windows") and "lrelease.exe" or "lrelease", search_dirs) or find_program("lrelease")
        assert(lrelease and os.isexec(lrelease), "Qt6 lrelease not found!")
        local rcc = find_file(is_host("windows") and "rcc.exe" or "rcc", search_dirs) or find_program("rcc")
        assert(rcc and os.isexec(rcc), "Qt6 rcc not found!")

        local autogendir = path.join(target:autogendir(), "btsearcher_app_assets")
        local qrc_cpp = path.join(autogendir, "qrc_btsearcher_app_assets.cpp")

        target:data_set("btsearcher.lrelease", lrelease)
        target:data_set("btsearcher.rcc", rcc)
        target:data_set("btsearcher.app_assets_dir", autogendir)
        target:data_set("btsearcher.app_assets_cpp", qrc_cpp)

        target:add("files", qrc_cpp, {always_added = true})
    end)

    before_build(function (target)
        import("core.project.depend")

        local lrelease = assert(target:data("btsearcher.lrelease"), "Qt6 lrelease not configured!")
        local rcc = assert(target:data("btsearcher.rcc"), "Qt6 rcc not configured!")
        local autogendir = assert(target:data("btsearcher.app_assets_dir"))
        local qrc_cpp = assert(target:data("btsearcher.app_assets_cpp"))
        local i18ndir = path.join(autogendir, "i18n")
        local qrcfile = path.join(autogendir, "btsearcher_app_assets.qrc")
        local licensefile = path.join(os.projectdir(), "LICENSE")
        local tsfiles = table.wrap(target:values("btsearcher.ts_files"))

        local depfiles = {licensefile}
        for _, tsfile in ipairs(tsfiles) do
            table.insert(depfiles, tsfile)
        end

        depend.on_changed(function ()
            os.mkdir(i18ndir)
            local qrc_lines = {
                '<!DOCTYPE RCC>',
                '<RCC version="1.0">',
                '    <qresource prefix="/i18n">'
            }
            for _, tsfile in ipairs(tsfiles) do
                local qmname = path.basename(tsfile) .. ".qm"
                local qmfile = path.join(i18ndir, qmname)
                os.vrunv(lrelease, {"-silent", tsfile, "-qm", qmfile})
                table.insert(qrc_lines, string.format('        <file alias="%s">%s</file>', qmname, path.absolute(qmfile)))
            end
            table.insert(qrc_lines, '    </qresource>')
            table.insert(qrc_lines, '    <qresource prefix="/legal">')
            table.insert(qrc_lines, string.format('        <file alias="LICENSE">%s</file>', path.absolute(licensefile)))
            table.insert(qrc_lines, '    </qresource>')
            table.insert(qrc_lines, '</RCC>')

            io.writefile(qrcfile, table.concat(qrc_lines, "\n") .. "\n")
            os.vrunv(rcc, {"-name", "btsearcher_app_assets", "-o", qrc_cpp, qrcfile})
        end, {
            files = depfiles,
            dependfile = target:dependfile(qrc_cpp),
            changed = not os.isfile(qrc_cpp)
        })
    end)
