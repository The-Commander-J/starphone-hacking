-- StarPhone Hacking ("Override"): a hacking mini game for locks, as an app for StarPhone Pro Max (Starfield), as an
-- SFSE plugin built on CommonLibSF
includes("lib/commonlibsf")

set_project("StarPhoneHacking")
set_version("0.9.0")
set_languages("c++23")
set_warnings("allextra")

add_rules("mode.debug", "mode.releasedbg")

add_requires("stb")            -- stb_truetype: text on the canvas pages
add_requires("nlohmann_json")  -- the phone's answers (inventory)

-- the core: game rules, drawing, the app (no game or Windows headers; also used by the test)
local core_files = { "src/core/util.cpp", "src/core/canvas.cpp", "src/core/style.cpp", "src/core/codegrid.cpp",
                     "src/core/codegrid_game.cpp", "src/core/memdump.cpp", "src/core/memdump_game.cpp", "src/core/pipes.cpp", "src/core/pipes_game.cpp", "src/core/datastream.cpp", "src/core/datastream_game.cpp", "src/core/wire.cpp", "src/core/draw.cpp", "src/core/app.cpp" }

target("StarPhoneHacking")
    add_rules("commonlibsf.plugin", {
        name = "StarPhoneHacking",
        author = "The-Commander-J",
        description = "Hacking mini game for locks, an app for StarPhone Pro Max"
    })
    add_files("src/plugin.cpp", "src/game.cpp", "src/win/phonemouse.cpp", core_files)
    add_includedirs("src", "include")
    add_packages("stb", "nlohmann_json")
    add_cxflags("/utf-8")

-- HackTest: plays the code grid and drives the app through a fake phone and game; writes pictures of every view
--   xmake run HackTest <scratch folder> [font file]
target("HackTest")
    set_kind("binary")
    set_default(false)
    add_files("test/hack_test.cpp", core_files)
    add_includedirs("src")
    add_packages("stb", "nlohmann_json")
    add_cxflags("/utf-8")

-- MouseTest: src/win/phonemouse.cpp with real raw input against a stand-in for PhoneTest.dll
target("PhoneTest")
    set_kind("shared")
    set_default(false)
    add_files("test/fakephone.cpp")
    add_syslinks("user32")

target("MouseTest")
    set_kind("binary")
    set_default(false)
    add_deps("PhoneTest", { inherit = false })
    add_files("test/mouse_test.cpp", "src/win/phonemouse.cpp")
    add_includedirs("src")
    add_syslinks("user32")
    add_cxflags("/utf-8")
