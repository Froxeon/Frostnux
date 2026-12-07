project "Frostnux"
	kind "StaticLib"
	language "C++"
	cppdialect "C++20"
	targetdir "Binaries/%{cfg.buildcfg}"
	staticruntime "off"

	files { "Source/**.h", "Source/**.cpp" }

	pchheader ( "fxpch.h" )
	pchsource ( "Source/fxpch.cpp" )

	includedirs
	{
		"Source",
		"vendor/GLFW/include",
		"vendor/Glad/include",
		"vendor/glm",
		"vendor/stb_image",
		"vendor/spdlog/include",
		"vendor/nlohmann_json/include",
		"vendor"
	}

	defines
	{
		"GLFW_INCLUDE_NONE"
	}

	multiprocessorcompile "On"

	filter "system:windows"
		removefiles { "Source/Platform/Linux/**" }
		links { "GLFW", "Glad", "GLM", "stb_image", "opengl32.lib" }
		defines { "FX_PLATFORM_WINDOWS" }
		systemversion "latest"
		buildoptions { "/utf-8" }

	filter "system:linux"
		removefiles { "Source/Platform/Windows/**" }
		links {
			"GLFW", "Glad", "GLM", "stb_image",
			"GL", "dl",
			"X11", "Xrandr", "Xi", "Xcursor", "Xinerama",
			"pthread", "m"
		}
		defines { "FX_PLATFORM_LINUX" }

	filter {}

	targetdir ("%{wks.location}/Binaries/" .. OutputDir)
	objdir ("%{wks.location}/Binaries-Intermediates/" .. OutputDir)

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
		flags { "LinkTimeCodeGeneration" }

	filter { "configurations:Release", "system:linux" }
		buildoptions { "-ffunction-sections", "-fdata-sections", "-pipe", "-flto=auto" }
		linkoptions { "-Wl,--gc-sections", "-flto=auto" }

	filter "configurations:Dist"
		defines { "DIST", "NDEBUG" }
		runtime "Release"
		optimize "On"
		symbols "Off"

	filter { "configurations:Dist", "system:windows" }
		buildoptions { "/Oi", "/Ot", "/Gy", "/Gw", "/guard:cf" }
		flags { "LinkTimeCodeGeneration" }

	filter { "configurations:Dist", "system:linux" }
		buildoptions { "-ffunction-sections", "-fdata-sections", "-pipe", "-flto=auto" }
		linkoptions { "-Wl,--gc-sections", "-flto=auto" }
