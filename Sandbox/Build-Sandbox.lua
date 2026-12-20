project "Sandbox"
   kind "ConsoleApp"
   language "C++"
   cppdialect "C++23"
   targetdir "Binaries/%{cfg.buildcfg}"
   staticruntime "off"

   files { "Source/**.h", "Source/**.cpp" }

   includedirs
   {
		"Source",
		"../Frostnux/Source",
		"../Frostnux/vendor/GLFW/include",
		"../Frostnux/vendor/Glad/include",
		"../Frostnux/vendor/glm",
		"../Frostnux/vendor/stb_image",
		"../Frostnux/vendor/spdlog/include",
		"../Frostnux/vendor/nlohmann_json/include",
		"../Frostnux/vendor"
   }

   links { "Frostnux" }

   targetdir ("../Binaries/" .. OutputDir)
   objdir ("../Binaries-Intermediates/" .. OutputDir)

   multiprocessorcompile "On"

   filter "system:windows"
	   systemversion "latest"
	   defines { "WINDOWS", "FX_PLATFORM_WINDOWS" }
	   files { "Sandbox.rc" }

   filter { "system:windows", "configurations:Release" }
	   kind "WindowedApp"
	   entrypoint "wmainCRTStartup"

   filter { "system:windows", "configurations:Dist" }
	   kind "WindowedApp"
	   entrypoint "wmainCRTStartup"

   filter "system:linux"
	   defines { "LINUX", "FX_PLATFORM_LINUX" }
	   links {
		   "Frostnux",
		   "GLFW", "Glad", "GLM", "stb_image",
		   "GL", "dl",
		   "X11", "Xrandr", "Xi", "Xcursor", "Xinerama",
		   "pthread", "m"
	   }

   filter "configurations:Debug"
	   defines { "DEBUG", "FX_ENABLE_ASSERTS" }
	   runtime "Debug"
	   symbols "On"

   filter "configurations:Release"
	   defines { "RELEASE", "NDEBUG" }
	   runtime "Release"
	   optimize "On"
	   symbols "On"

   filter { "configurations:Release", "system:windows" }
	   buildoptions { "/Oi", "/Ot", "/Gy", "/Gw", "/guard:cf" }
	   linkoptions { "/guard:cf" }
	   linktimeoptimization "On"

   filter { "configurations:Release", "system:linux" }
	   buildoptions { "-ffunction-sections", "-fdata-sections" }
	   linkoptions { "-Wl,--gc-sections" }

   filter "configurations:Dist"
	   defines { "DIST", "NDEBUG" }
	   runtime "Release"
	   optimize "On"
	   symbols "Off"

   filter { "configurations:Dist", "system:windows" }
	   buildoptions { "/Oi", "/Ot", "/Gy", "/Gw", "/guard:cf" }
	   linkoptions { "/guard:cf" }
	   linktimeoptimization "On"

   filter { "configurations:Dist", "system:linux" }
	   buildoptions { "-ffunction-sections", "-fdata-sections" }
	   linkoptions { "-Wl,--gc-sections" }
