#pragma once
#include <string>
#include <vector>
#include <functional>

namespace Frostnux {

	class ProcessRunner
	{
	public:
		static void Run(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput, std::function<void(int)> onExit);

		static int RunSync(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput);

		static void TerminateAll();
	};

}