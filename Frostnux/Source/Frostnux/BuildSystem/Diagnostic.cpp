#include <fxpch.h>
#include "Diagnostic.h"

namespace Frostnux {

	namespace
	{
		bool IsAllDigits(const std::string& s)
		{
			if (s.empty()) return false;
			for (char c : s)
			{
				if (c < '0' || c > '9') return false;
			}
			return true;
		}
	}

	bool ParseDiagnosticLine(const std::string& line, Diagnostic& out)
	{
		struct Tag
		{
			std::string			text;
			DiagnosticSeverity	severity;
		};

		static const Tag kTags[] =
		{
			{ ": fatal error: ",	DiagnosticSeverity::Error   },
			{ ": error: ",			DiagnosticSeverity::Error   },
			{ ": warning: ",		DiagnosticSeverity::Warning },
			{ ": note: ",			DiagnosticSeverity::Note    },
		};

		for (const auto& tag : kTags)
		{
			const size_t pos = line.find(tag.text);
			if (pos == std::string::npos) continue;

			std::string head = line.substr(0, pos);

			const size_t colSep = head.rfind(':');
			if (colSep == std::string::npos) continue;

			const std::string colText = head.substr(colSep + 1);
			if (!IsAllDigits(colText)) continue;

			const std::string fileAndLine = head.substr(0, colSep);

			const size_t lineSep = fileAndLine.rfind(':');
			if (lineSep == std::string::npos) continue;

			const std::string lineText = fileAndLine.substr(lineSep + 1);
			if (!IsAllDigits(lineText)) continue;

			out.file = fileAndLine.substr(0, lineSep);
			out.line = std::stoi(lineText);
			out.column = std::stoi(colText);
			out.severity = tag.severity;
			out.message = line.substr(pos + tag.text.size());
			return true;
		}

		return false;
	}

}