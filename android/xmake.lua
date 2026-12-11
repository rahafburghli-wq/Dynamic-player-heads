add_rules("mode.debug", "mode.release")

package("preloader")
    set_homepage("https://github.com/LiteLDev/preloader-android")
    set_description("LeviLauncher Android native mod preloader")
    add_urls("https://github.com/LiteLDev/preloader-android.git")
    add_versions("main", "main")
    add_deps("cmake")
    on_install("android", function (package)
        import("package.tools.cmake").install(package)
    end)
package_end()

add_requires("preloader")

target("dynamic-player-heads-android")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    set_prefix("lib")
    set_basename("dynamic_player_heads")
    add_packages("preloader")
    add_files("../src/android/AndroidMod.cpp")
    add_headerfiles("../src/shared/**.hpp")
    add_includedirs("../src")
    if is_plat("android") then
        set_runtimes("c++_shared")
        add_cxflags("-fPIC", "-O2", "-ffunction-sections", "-fdata-sections", "-fexceptions")
        add_cxxflags("-fno-rtti")
        add_shflags("-Wl,--gc-sections", "-Wl,--hash-style=gnu",
                    "-Wl,-z,max-page-size=16384")
        add_links("android", "log")
    end
