#pragma once
#include <filesystem>

namespace Frostnux {

	class CrashHandler
	{
	public:
		static void Install(const std::filesystem::path& reportDir);
		static const std::filesystem::path& ReportDirectory();
	private:
		static std::filesystem::path s_Dir;
	};

}