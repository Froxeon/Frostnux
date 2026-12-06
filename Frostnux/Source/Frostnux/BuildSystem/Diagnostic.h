#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>

namespace Frostnux {

	enum class DiagnosticSeverity : uint8_t
	{
		Error, Warning, Note
	};

	struct Diagnostic
	{
		std::filesystem::path	file;
		int						line = 0;
		int						column = 0;
		DiagnosticSeverity		severity = DiagnosticSeverity::Error;
		std::string				message;
		std::string				project;
	};

	bool ParseDiagnosticLine(const std::string& line, Diagnostic& out);

}