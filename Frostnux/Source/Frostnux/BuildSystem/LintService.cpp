#include "fxpch.h"
#include "LintService.h"
#include "ProcessRunner.h"

#include <filesystem>

namespace Frostnux
{
	namespace
	{
		constexpr auto kDebounce = std::chrono::milliseconds(220);
		constexpr auto kIdleTick = std::chrono::milliseconds(50);

		bool HasMissingHeader(const std::vector<Diagnostic>& diags)
		{
			for (const auto& d : diags)
			{
				if (d.message.find("No such file or directory") != std::string::npos)
					return true;

				if (d.message.find("file not found") != std::string::npos)
					return true;
			}

			return false;
		}
	}

	LintService::LintService()
		: m_Worker(&LintService::Run, this)
	{
	}

	LintService::~LintService()
	{
		Shutdown();
	}

	void LintService::SetConfig(const LintConfig& config)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Config = config;
	}

	void LintService::Schedule(const std::string& path)
	{
		if (path.empty())
			return;

		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			++m_Version[path];
			m_Pending[path] = std::chrono::steady_clock::now();
		}

		m_Cv.notify_one();
	}

	void LintService::Cancel(const std::string& path)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Pending.erase(path);
		m_Results.erase(path);
		++m_Version[path];
	}

	bool LintService::TakeUpdates(std::unordered_map<std::string, std::vector<Diagnostic>>& out)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);

		if (!m_ResultsDirty)
			return false;

		out = std::move(m_Results);
		m_Results.clear();
		m_ResultsDirty = false;

		return true;
	}

	void LintService::Clear()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Pending.clear();
		m_Results.clear();
		m_ResultsDirty = true;
	}

	void LintService::Shutdown()
	{
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			m_Stop = true;
		}

		m_Cv.notify_all();

		if (m_Worker.joinable())
			m_Worker.join();
	}

	void LintService::Run()
	{
		for (;;)
		{
			{
				std::unique_lock<std::mutex> lock(m_Mutex);

				m_Cv.wait_for(lock, kIdleTick, [this] { return m_Stop; });

				if (m_Stop)
					return;
			}

			std::string path;
			uint64_t version = 0;
			LintConfig config;

			{
				std::lock_guard<std::mutex> lock(m_Mutex);

				const auto now = std::chrono::steady_clock::now();
				bool ready = false;

				for (auto it = m_Pending.begin(); it != m_Pending.end(); ++it)
				{
					if (now - it->second < kDebounce)
						continue;

					path = it->first;
					m_Pending.erase(it);
					version = m_Version[path];
					ready = true;
					break;
				}

				if (!ready)
					continue;

				config = m_Config;
			}

			if (config.compiler.empty())
				continue;

			std::error_code ec;

			if (!std::filesystem::exists(std::filesystem::path(path), ec))
			{
				std::lock_guard<std::mutex> lock(m_Mutex);

				if (m_Version[path] == version)
				{
					std::vector<Diagnostic>& slot = m_Results[path];
					slot.clear();
					m_ResultsDirty = true;
				}

				continue;
			}

			std::vector<std::string> args;
			args.reserve(config.flags.size() + 3);
			args.push_back(config.compiler);
			args.push_back("-fsyntax-only");
			args.insert(args.end(), config.flags.begin(), config.flags.end());
			args.push_back(path);

			std::vector<Diagnostic> diags;

			ProcessRunner::RunSync(args, config.workingDir, [&diags](const std::string& line)
				{
					Diagnostic d;

					if (ParseDiagnosticLine(line, d))
						diags.push_back(std::move(d));
				});

			if (HasMissingHeader(diags))
				diags.clear();

			{
				std::lock_guard<std::mutex> lock(m_Mutex);

				if (m_Version[path] != version)
					continue;

				m_Results[path] = std::move(diags);
				m_ResultsDirty = true;
			}
		}
	}
}