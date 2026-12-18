#pragma once

#include "Diagnostic.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Frostnux
{
	struct LintConfig
	{
		std::string					compiler;
		std::string					workingDir;
		std::vector<std::string>	flags;
	};

	class LintService
	{
	public:
		LintService();
		~LintService();

		LintService(const LintService&) = delete;
		LintService& operator=(const LintService&) = delete;

		void SetConfig(const LintConfig& config);
		void Schedule(const std::string& path);
		void Cancel(const std::string& path);

		bool TakeUpdates(std::unordered_map<std::string, std::vector<Diagnostic>>& out);
		void Clear();
		void Shutdown();

	private:
		void Run();

		std::mutex				m_Mutex;
		std::condition_variable	m_Cv;

		LintConfig				m_Config;
		std::unordered_map<std::string, std::chrono::steady_clock::time_point>	m_Pending;
		std::unordered_map<std::string, uint64_t>								m_Version;

		std::unordered_map<std::string, std::vector<Diagnostic>>	m_Results;
		bool					m_ResultsDirty = false;
		bool					m_Stop = false;

		std::thread				m_Worker;
	};
}