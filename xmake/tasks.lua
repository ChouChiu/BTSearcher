-- SPDX-License-Identifier: AGPL-3.0-or-later

local function _collect_cpp_sources()
    local files = {}
    for _, pattern in ipairs({"src/**.h", "src/**.cpp", "tests/**.h", "tests/**.cpp"}) do
        for _, f in ipairs(os.files(pattern)) do
            table.insert(files, f)
        end
    end
    table.sort(files)
    return files
end

task("format")
    set_category("plugin")
    set_menu {
        usage = "xmake format",
        description = "Format C++ sources in src/ and tests/ with clang-format"
    }
    on_run(function ()
        import("lib.detect.find_program")
        local cf = find_program("clang-format")
        assert(cf, "clang-format not found in PATH")
        local files = _collect_cpp_sources()
        assert(#files > 0, "No C++ source files found")
        local argv = {"-i"}
        table.join2(argv, files)
        os.execv(cf, argv)
        print("Formatted %d files.", #files)
    end)

task("format-check")
    set_category("plugin")
    set_menu {
        usage = "xmake format-check",
        description = "Verify C++ formatting in src/ and tests/ with clang-format"
    }
    on_run(function ()
        import("lib.detect.find_program")
        local cf = find_program("clang-format")
        assert(cf, "clang-format not found in PATH")
        local files = _collect_cpp_sources()
        assert(#files > 0, "No C++ source files found")
        local argv = {"--dry-run", "--Werror"}
        table.join2(argv, files)
        os.execv(cf, argv)
        print("clang-format check passed for %d files.", #files)
    end)

task("spdx-check")
    set_category("plugin")
    set_menu {
        usage = "xmake spdx-check",
        description = "Verify SPDX-License-Identifier: AGPL-3.0-or-later headers"
    }
    on_run(function ()
        local patterns = {
            "xmake.lua",
            "xmake/**.lua",
            "src/**.h",
            "src/**.cpp",
            "src/**.lua",
            "tests/**.h",
            "tests/**.cpp",
            "tests/**.lua"
        }
        local files = {}
        for _, pat in ipairs(patterns) do
            for _, f in ipairs(os.files(pat)) do
                if not f:find("tests/fixtures/", 1, true) and not f:find("tests\\fixtures\\", 1, true) then
                    table.insert(files, f)
                end
            end
        end
        table.sort(files)

        local missing = {}
        for _, f in ipairs(files) do
            local content = io.readfile(f) or ""
            local lines = content:split("\n", {plain = true})
            local header = table.concat({lines[1] or "", lines[2] or "", lines[3] or ""}, "\n")
            if not header:find("SPDX-License-Identifier: AGPL-3.0-or-later", 1, true) then
                table.insert(missing, f)
            end
        end

        if #missing > 0 then
            cprint("${color.error}Missing SPDX-License-Identifier: AGPL-3.0-or-later in:")
            for _, f in ipairs(missing) do
                print("  - " .. f)
            end
            raise("SPDX header check failed (%d files missing header).", #missing)
        end
        print("SPDX check passed for %d files.", #files)
    end)

task("lint")
    set_category("plugin")
    set_menu {
        usage = "xmake lint",
        description = "Run clang-tidy static analysis across src/ using build/compile_commands.json"
    }
    on_run(function ()
        import("core.base.task")
        import("lib.detect.find_program")

        local clang_tidy = nil
        local env_ct = os.getenv("CLANG_TIDY")
        if env_ct and #env_ct > 0 then
            clang_tidy = find_program(env_ct)
            assert(clang_tidy, "CLANG_TIDY binary not found: " .. env_ct)
        else
            for _, candidate in ipairs({"clang-tidy-21", "clang-tidy-20", "clang-tidy-19", "clang-tidy"}) do
                clang_tidy = find_program(candidate)
                if clang_tidy then
                    break
                end
            end
            assert(clang_tidy, "clang-tidy not found in PATH (tried clang-tidy-21, clang-tidy-20, clang-tidy-19, clang-tidy)")
        end

        local compdb = path.join("build", "compile_commands.json")
        task.run("project", {kind = "compile_commands", outputdir = "build", lsp = "clangd"})
        assert(os.isfile(compdb), "build/compile_commands.json not found; run `xmake config` first")

        local run_clang_tidy = nil
        local env_rct = os.getenv("RUN_CLANG_TIDY")
        if env_rct and #env_rct > 0 then
            run_clang_tidy = find_program(env_rct, {check = "--help"})
            assert(run_clang_tidy, "RUN_CLANG_TIDY binary not found: " .. env_rct)
        else
            local rct_candidates = {}
            local ct_ver = path.basename(clang_tidy):match("clang%-tidy%-(%d+)$")
            if ct_ver then
                table.insert(rct_candidates, "run-clang-tidy-" .. ct_ver)
                table.join2(rct_candidates, {"run-clang-tidy-21", "run-clang-tidy-20", "run-clang-tidy-19", "run-clang-tidy"})
            else
                table.join2(rct_candidates, {"run-clang-tidy", "run-clang-tidy-21", "run-clang-tidy-20", "run-clang-tidy-19"})
            end
            local seen = {}
            for _, candidate in ipairs(rct_candidates) do
                if not seen[candidate] then
                    seen[candidate] = true
                    run_clang_tidy = find_program(candidate, {check = "--help"})
                    if run_clang_tidy then
                        break
                    end
                end
            end
        end

        print("Using clang-tidy: %s", clang_tidy)
        if run_clang_tidy then
            print("Using run-clang-tidy: %s", run_clang_tidy)
            local help_out = try { function () return os.iorunv(run_clang_tidy, {"--help"}) end } or ""
            local jobs = tostring(math.max(1, os.cpuinfo("ncpu") or 4))
            local argv = {
                "-clang-tidy-binary", clang_tidy,
                "-p", "build",
                "-j", jobs,
                "-warnings-as-errors=*",
                "-quiet"
            }
            if help_out:find("-removed-arg", 1, true) then
                table.insert(argv, "-removed-arg=-mno-direct-extern-access")
            end
            local escaped_abs_src = path.absolute("src"):gsub("([%^%$%(%)%%%.%[%]%*%+%-%?])", "\\%1")
            table.insert(argv, "^(?:" .. escaped_abs_src .. "|src)/.*\\.cpp$")
            os.execv(run_clang_tidy, argv)
        else
            local help_out = try { function () return os.iorunv(clang_tidy, {"--help"}) end } or ""
            local argv = {
                "-p", "build",
                "--config-file=.clang-tidy",
                "--warnings-as-errors=*",
                "--quiet"
            }
            if help_out:find("--removed-arg", 1, true) then
                table.insert(argv, "--removed-arg=-mno-direct-extern-access")
            end
            for _, f in ipairs(os.files("src/**.cpp")) do
                table.insert(argv, f)
            end
            os.execv(clang_tidy, argv)
        end
        print("clang-tidy lint passed.")
    end)
