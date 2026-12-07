#include <fxpch.h>

#include "Log.h"

#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/sinks/rotating_file_sink.h"
#include "spdlog/spdlog.h"
#include <spdlog/common.h>
#include <spdlog/logger.h>
#include <spdlog/sinks/stdout_color_sinks-inl.h>

namespace Frostnux {

	std::shared_ptr<spdlog::logger> Log::s_CoreLogger = nullptr;
	std::shared_ptr<spdlog::logger> Log::s_ClientLogger = nullptr;
	std::filesystem::path Log::s_LogDirectory;

	std::filesystem::path Log::LogDirectory()
	{
		if (s_LogDirectory.empty())
			s_LogDirectory = std::filesystem::current_path() / "logs";
		return s_LogDirectory;
	}

	void Log::Flush()
	{
		if (s_CoreLogger) s_CoreLogger->flush();
		if (s_ClientLogger) s_ClientLogger->flush();
	}

	void Log::Init()
	{
		s_LogDirectory = std::filesystem::current_path() / "logs";
		std::error_code ec;
		std::filesystem::create_directories(s_LogDirectory, ec);

		std::vector<spdlog::sink_ptr> sinks;

#if defined(FX_PLATFORM_WINDOWS)
		if (::GetConsoleWindow() != nullptr)
			sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
#else
		sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
#endif

		try
		{
			const auto logPath = (LogDirectory() / "Frostnux.log").string();
			sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(logPath, 5 * 1024 * 1024, 3));
		}
		catch (const std::exception& e)
		{
			std::printf("[Log] Failed to create log file: %s\n", e.what());
		}

		spdlog::set_pattern("%^[%Y-%m-%d %H:%M:%S.%e] [T%t] %n -> %v%$");

		s_CoreLogger = std::make_shared<spdlog::logger>("Frostnux", sinks.begin(), sinks.end());
		s_CoreLogger->set_level(spdlog::level::trace);
		s_CoreLogger->flush_on(spdlog::level::warn);
		spdlog::register_logger(s_CoreLogger);

		s_ClientLogger = std::make_shared<spdlog::logger>("Application", sinks.begin(), sinks.end());
		s_ClientLogger->set_level(spdlog::level::trace);
		s_ClientLogger->flush_on(spdlog::level::warn);
		spdlog::register_logger(s_ClientLogger);
	}

}