#include <fxpch.h>
#include "Frostnux/Language/Cpp/CppFrontend.h"
#include "Frostnux/Language/Cpp/DeclarationParser.h"
#include "Frostnux/Language/Cpp/Lexer.h"
#include "Frostnux/Language/Cpp/Preprocessor.h"
#include "Frostnux/Language/FileTable.h"

#include <filesystem>

namespace Frostnux::Language::Cpp
{
	std::vector<std::string_view> CppFrontend::Extensions() const
	{
		static const std::vector<std::string_view> extensions =
		{
			"cpp", "cc", "cxx", "c++", "hpp", "hh", "hxx", "h++", "h", "inl", "ipp", "ixx", "cppm"
		};

		return extensions;
	}

	std::vector<Token> CppFrontend::Tokenize(std::u32string_view text) const
	{
		return Lexer::Tokenize(text);
	}

	void CppFrontend::IndexFile(const IndexRequest& request, std::vector<Definition>& out)
	{
		FileTable files;
		const FileId id = files.Add(request.path, std::u32string(request.text));

		if (!id)
			return;

		PPConfig cfg;
		cfg.mode = PPMode::Full;
		cfg.expandTokens = true;
		cfg.followIncludes = false;

		for (const auto& dir : request.includeDirs)
			cfg.includeDirs.emplace_back(dir);

		for (const auto& dir : request.systemDirs)
			cfg.systemDirs.emplace_back(dir);

		Preprocessor pp(files, cfg);
		const PPResult result = pp.Run(id);

		if (request.includesOut)
		{
			for (const auto& include : result.includes)
			{
				if (include.first.value != id.value)
					continue;

				const std::filesystem::path included = files.Path(include.second);
				request.includesOut->push_back(included.generic_string());
			}
		}

		std::vector<ExpandedToken> stream;
		stream.reserve(result.tokens.size());

		for (const auto& entry : result.tokens)
		{
			if (entry.token.fileId != id.value)
				continue;
			if ((entry.token.flags & TokFromMacroExpansion) != 0)
				continue;
			stream.push_back(entry);
		}

		DeclOptions options;
		options.indexBodies = request.indexBodies;

		ParseDeclarations(id, stream, out, nullptr, options);
	}
}