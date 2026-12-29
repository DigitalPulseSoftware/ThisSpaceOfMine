set_xmakever("2.9.7")

includes("xmake/actions/*.lua")
includes("xmake/rules/*.lua")

-- Options
option("commonlib_static", { default = false, defines = "TSOM_COMMONLIB_STATIC"})
option("clientlib_static", { default = false, defines = "TSOM_CLIENTLIB_STATIC"})
option("serverlib_static", { default = false, defines = "TSOM_SERVERLIB_STATIC"})
option("serveronly", { default = false })
option("dev_tools", { default = true, defines = "TSOM_DEV_TOOLS" })
option("unitybuild", { description = "Build the game using unity build", default = false })

-- Simple rule to make targets inherit their version from CommonLib version (which is extracted from git in on_config callback)
rule("inherit_version", function ()
	on_config(function (target)
		target:set("version", target:dep("CommonLib"):version())
	end)
end)

add_repositories("nazara-repo https://github.com/NazaraEngine/xmake-repo.git")
add_requires("fmt[header_only=n]")
add_requires("libcurl[shared]", { system = false })
add_requires("nazaraengine", { debug = is_mode("debug"), configs = { symbols = true, plugin_imgui = true }})
add_requires(
	"concurrentqueue",
	"cppcodec",
	"cpptrace",
	"cpp-semver",
	"fast_float",
	"frozen",
	"libsodium 1.0.20",
	"luajit",
	"lz4",
	"hopscotch-map",
	"nazarautils",
	"nzsl[shared]",
	"nlohmann_json",
	"ordered_map",
	"perlinnoise",
	"sol2[includes_lua=n]",
	"spdlog[fmt_external=y,header_only=n]",
	"sqlitecpp[sqlite3_external]",
	"tiny-process-library"
)

if has_config("serveronly") then
	add_requireconfs("nazaraengine", {
		debug = is_mode("debug"),
		override = true,
		configs = { 
			symbols = true,
			audio = true, -- required for cooker
			graphics = false,
			physics2d = false,
			platform = false,
			renderer = false,
			textrenderer = false, 
			widgets = false,
			plugin_imgui = false
		}
	})
end

if is_plat("macosx") then
	add_requires("moltenvk[shared]")
end

add_requireconfs("fmt", { debug = is_mode("debug") })
add_requireconfs("nzsl", "**.nzsl", { version = "35d2812ee6005730d493536b29fca1aa23f474ee", override = true })

-- Don't link with system-installed libs on CI
if os.getenv("CI") then
	add_requireconfs("**", { system = false })
end

add_rules("mode.debug", "mode.releasedbg", "mode.release")
add_rules("plugin.vsxmake.autoupdate")
add_rules("dbgdll", "natvis")

--set_policy("package.requires_lock", true)
set_policy("install.strip_packagelibs", false)

set_project("ThisSpaceOfMine")
set_version("0.0.0")

set_encodings("utf-8")
set_exceptions("cxx")
set_languages("cxx20")
set_rundir(".")
add_includedirs("include", "src")
set_targetdir("./bin/$(plat)_$(arch)_$(mode)")

if is_mode("debug") then
	add_defines("NAZARA_DEBUG")
	set_symbols("debug", "edit")
elseif is_mode("releasedbg") then
	add_defines("NAZARA_ENABLE_ASSERTS")
end

if is_plat("windows") then
	set_runtimes(is_mode("debug") and "MDd" or "MD")
	add_cxflags("cl::/diagnostics:caret")
end

add_rules("@nazarautils/compiler_setup")

if has_config("unitybuild") then
	add_rules("c++.unity_build", {uniqueid = "NAZARA_UNITY_ID", batchsize = 12})
end

target("CommonLib", function ()
	set_group("Common")
	set_basename("TSOMCommon")
	add_headerfiles("include/(CommonLib/**.hpp)", "include/(CommonLib/**.inl)")
	add_headerfiles("src/CommonLib/**.hpp", "src/CommonLib/**.inl", { install = false })
	add_files("src/CommonLib/**.cpp")

	after_load(function (target)
		target:set("kind", target:dep("commonlib_static") and "static" or "shared")
	end)

	add_defines("TSOM_COMMONLIB_BUILD")
	add_defines("SOL_SAFE_FUNCTION_CALLS", { public = true })
	add_defines("SOL_SAFE_USERTYPE", { public = true })
	add_options("commonlib_static")
	add_options("dev_tools", { public = true })

	add_packages("nazaraengine", { components = { "physics3d", "network" }, public = true })
	add_packages("concurrentqueue", "cppcodec", "cpp-semver", "fast_float", "fmt", "luajit", "hopscotch-map", "nlohmann_json", "ordered_map", "sol2", "spdlog", { public = true })
	add_packages("libsodium", "lz4", "perlinnoise")
	add_packages("cpptrace", { public = true }) -- for some reason this needs to be public
	add_packages("frozen", { public = true })

	on_config(function (target, opt)
		import("core.base.semver")
		import("detect.tools.find_git")

		-- extract latest release from git
		local ok = try
		{
			function ()
				local git = assert(find_git(), "git not found")
				local tag = os.iorunv(git, {"describe", "--abbrev=0", "--tags"}):trim()
				local version = semver.new(tag)
				target:set("version", version:rawstr())
			end,
			catch
			{
				function (err)
					print(string.format("failed to retrieve version from git: %s", err))
				end
			}
		}
	end)

	before_build(function (target, opt)
		import("core.base.semver")
		import("core.project.depend")
		import("detect.tools.find_git")
		import("utils.progress")

		local targetfile = "src/CommonLib/VersionData.hpp"

		local host = os.host()
		local subhost = os.subhost()

		local system
		if host ~= subhost then
			system = host .. "/" .. subhost
		else
			system = host
		end

		local branch = "unknown-branch"
		local commitHash = "unknown-commit"
		local commitDate = "unknown-date"
		local ok = try
		{
			function ()
				local git = assert(find_git(), "git not found")
				branch = os.iorunv(git, {"rev-parse", "--abbrev-ref", "HEAD"}):trim()
				commitHash = os.iorunv(git, {"describe", "--always", "--tags", "--long"}):trim()
				commitDate = os.iorunv(git, {"show", "--no-patch", "--format=%ci", commitHash}):trim()

				return true
			end,

			catch
			{
				function (err)
					print(string.format("Failed to retrieve git data: %s", err))
				end
			}
		}

		local targetversion = semver.new(target:version())

		local targetplat = target:plat()
		if targetplat == "macosx" then
			targetplat = "macos"
		end
		local targetarch = target:arch()

		local dependfile = target:dependfile("versioninfo")
		depend.on_changed(function ()
			progress.show(opt.progress, "${color.build.target}updating version info (%s on %s@%s)", targetversion:rawstr(), commitHash, branch)
			local content = string.format([[
// this file was automatically generated
// no header guards

std::uint32_t GameMajorVersion = %s;
std::uint32_t GameMinorVersion = %s;
std::uint32_t GamePatchVersion = %s;
std::string_view GameSuffixVersion = "%s";
std::string_view BuildPlatform = "%s";
std::string_view BuildArch = "%s";
std::string_view BuildSystem = "%s";
std::string_view BuildBranch = "%s";
std::string_view BuildCommit = "%s";
std::string_view BuildCommitDate = "%s";
]], targetversion:major(), targetversion:minor(), targetversion:patch(), table.concat(targetversion:prerelease(), "-"), targetplat, targetarch, system, branch, commitHash, commitDate)
			if not os.isfile(targetfile) or io.readfile(targetfile) ~= content then
				io.writefile(targetfile, content)
			end
		end,
		{
			dependfile = dependfile, 
			files = targetfile,
			changed = target:is_rebuilt(),
			values = {targetversion:rawstr(), targetplat, targetarch, system, branch, commitHash, commitDate}
		})
	end)
end)

target("ServerLib", function ()
	set_group("Common")
	set_basename("TSOMServer")
	add_headerfiles("include/(ServerLib/**.hpp)", "include/(ServerLib/**.inl)")
	add_headerfiles("src/ServerLib/**.hpp", "src/ServerLib/**.inl", { install = false })
	add_files("src/ServerLib/**.cpp")

	add_deps("CommonLib", { public = true })
	add_packages("frozen", "perlinnoise")
	add_packages("libcurl", { links = {}, public = true })
	add_packages("sqlitecpp", { public = true })
	add_rules("inherit_version")

	after_load(function (target)
		target:set("kind", target:dep("serverlib_static") and "static" or "shared")
	end)

	add_defines("TSOM_SERVERLIB_BUILD")
	add_options("serverlib_static")
end)

target("Main", function ()
	set_group("Common")
	set_basename("TSOMMain")
	set_kind("static")

	add_deps("CommonLib")
	add_rules("inherit_version")

	add_defines("TSOM_MAIN_BUILD")

	add_headerfiles("include/(Main/**.hpp)", "include/(Main/**.inl)")
	add_headerfiles("src/Main/**.hpp", "src/Main/**.inl")
	add_files("src/Main/**.cpp")
	add_packages("nazaraengine", { components = { "core" }, public = true })
	add_packages("cpptrace")
end)

target("TSOMServer", function ()
	set_group("Executable")
	set_basename("ThisServerOfMine")
	add_deps("ServerLib", "Main")
	add_rules("inherit_version")

	add_defines("TSOM_SERVER_BUILD")

	add_headerfiles("src/Server/**.hpp", "src/Server/**.inl")
	add_files("src/Server/**.cpp")
	add_installfiles("serverconfig.lua.default", { prefixdir = "bin" })
	add_installfiles("(database/**.sql)", { prefixdir = "bin" })
	add_installfiles("(scripts/**.lua)", { prefixdir = "bin" })

	add_rpathdirs("$ORIGIN")
end)

target("TSOMAssetCooker", function ()
	set_group("Executable")
	set_basename("ThisCookerOfMine")
	add_deps("CommonLib", "Main")
	add_packages("frozen", "nzsl", "tiny-process-library")
	add_packages("nazaraengine", { components = { "audio" }, public = true })

	add_headerfiles("src/AssetCooker/**.hpp", "src/AssetCooker/**.inl")
	add_files("src/AssetCooker/**.cpp")
end)

if not has_config("serveronly") then
	target("ClientLib", function ()
		set_group("Common")
		set_basename("TSOMClient")
		add_headerfiles("include/(ClientLib/**.hpp)", "include/(ClientLib/**.inl)")
		add_headerfiles("src/ClientLib/**.hpp", "src/ClientLib/**.inl", { install = false })
		add_files("src/ClientLib/**.cpp")

		add_deps("CommonLib", { public = true })
		add_rules("inherit_version")

		after_load(function (target)
			target:set("kind", target:dep("clientlib_static") and "static" or "shared")
		end)

		add_defines("TSOM_CLIENTLIB_BUILD")
		add_options("clientlib_static")

		add_packages("nazaraengine", { components = { "audio", "graphics", "widgets" }, public = true })
	end)

	target("TSOMGame", function ()
		set_group("Executable")
		set_basename("ThisSpaceOfMine")
		add_deps("ClientLib", "Main")
		add_rules("inherit_version")

		add_defines("TSOM_GAME_BUILD")

		add_headerfiles("src/Game/**.hpp", "src/Game/**.inl")
		add_files("src/Game/**.cpp")
		add_installfiles("gameconfig.lua.default", { prefixdir = "bin" })
		add_installfiles("(scripts/**.lua)", { prefixdir = "bin" })

		if is_plat("windows", "mingw") then
			add_files("src/Game/resources.rc")
		end

		add_rpathdirs("$ORIGIN")

		add_packages("nazaraengine", { components = { "widgets" }, public = true })
		add_packages("libcurl", { links = {} })
		if is_plat("macosx") then
			add_packages("moltenvk", { links = {} })
		end

		after_install(function (target)
			local curl = target:pkg("libcurl")
			if not curl then
				return
			end

			local bin = path.join(curl:installdir(), "bin")
			os.vcp(path.join(bin, "*.dll"), target:installdir("bin"))
			os.vcp(path.join(bin, "*.so"), target:installdir("bin"))
			os.vcp(path.join(bin, "*.dynlib"), target:installdir("bin"))
		end)
	end)

	if has_config("dev_tools") then
		target("TSOMEditor", function ()
			set_group("Executable")
			set_basename("ThisEditorOfMine")
			add_deps("ClientLib", "ServerLib", "Main")
			add_rules("inherit_version")

			add_defines("TSOM_EDITOR_BUILD")

			add_headerfiles("src/Editor/**.hpp", "src/Editor/**.inl")
			add_files("src/Editor/**.cpp")
			add_installfiles("editorconfig.lua.default", { prefixdir = "bin" })
			add_installfiles("(database/**.sql)", { prefixdir = "bin" })
			add_installfiles("(scripts/**.lua)", { prefixdir = "bin" })
			set_runargs("--dev-assets")

			add_rpathdirs("$ORIGIN")

			add_packages("frozen")
			add_packages("nazaraengine", { components = { "widgets" }, public = true })
			add_packages("libcurl", { links = {} })
			if is_plat("macosx") then
				add_packages("moltenvk", { links = {} })
			end

			after_install(function (target)
				local curl = target:pkg("libcurl")
				if not curl then
					return
				end

				local bin = path.join(curl:installdir(), "bin")
				os.vcp(path.join(bin, "*.dll"), target:installdir("bin"))
				os.vcp(path.join(bin, "*.so"), target:installdir("bin"))
				os.vcp(path.join(bin, "*.dynlib"), target:installdir("bin"))
			end)
		end)
	end
end

includes("tests/xmake.lua")
