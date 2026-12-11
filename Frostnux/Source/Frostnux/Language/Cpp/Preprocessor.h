#pragma once

#include "Frostnux/Language/Cpp/MacroTable.h"
#include "Frostnux/Language/FileTable.h"

#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Frostnux::Language::Cpp
{
	enum class PPMode
	{
		Full,
		IncludesOnly,
	};

	struct PPConfig
	{
		std::vector<std::filesystem::path>	includeDirs;
		std::vector<std::filesystem::path>	systemDirs;
		std::size_t							maxIncludeDepth = 200;
		bool								installBuiltins = true;
		bool								expandTokens = true;
		bool								followIncludes = true;
		PPMode								mode = PPMode::Full;
	};

	struct PPStats
	{
		std::size_t filesRead = 0;
		std::size_t filesSkipped = 0;
		std::size_t includes = 0;
		std::size_t systemIncludes = 0;
		std::size_t directives = 0;
	};

	struct PPResult
	{
		std::vector<ExpandedToken>				tokens;
		std::vector<PPNote>						notes;
		std::vector<FileId>						files;
		std::vector<std::pair<FileId, FileId>>	includes;
		PPStats									stats;
	};

	class Preprocessor
	{
	public:
		Preprocessor(FileTable& files, PPConfig config);

		PPResult Run(FileId root);

		[[nodiscard]] MacroTable&		Macros() noexcept { return m_Macros; }
		[[nodiscard]] const MacroTable&	Macros() const noexcept { return m_Macros; }

	private:
		struct CondState
		{
			bool parentActive = false;
			bool active = false;
			bool taken = false;
		};

		struct FileState
		{
			bool			once = false;
			std::u32string	guard;
		};

		void	InstallBuiltins();
		void	ProcessFile(FileId id, int depth, PPResult& out);
		void	HandleInclude(FileId from, const Directive& d, int depth, PPResult& out);
		void	ScanGuard(const std::vector<Token>& toks, std::u32string_view text, FileState& state) const;
		bool	EvalDirective(const Directive& d, PPResult& out);
		FileId	ResolveInclude(FileId from, std::u32string_view spec, bool system, bool& isSystemDir);

		[[nodiscard]] static bool Active(const std::vector<CondState>& conds)
		{
			return conds.empty() ? true : conds.back().active;
		}

		FileTable&						m_Files;
		PPConfig						m_Config;
		MacroTable						m_Macros;
		std::map<uint16_t, FileState>	m_FileState;
		std::vector<FileId>				m_Stack;
	};
}