#pragma once

#include "Frostnux/Language/SourceLocation.h"
#include "Frostnux/Language/SymbolKind.h"
#include "Frostnux/Language/Token.h"
#include "Frostnux/Language/Highlight.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Language
{
	struct Definition
	{
		std::u32string	usr;
		std::u32string	parentUsr;
		std::u32string	qualifiedName;
		std::u32string	signature;
		std::u32string	typeText;
		std::vector<std::u32string> bases;
		FileId			file;
		uint32_t		offset = 0;
		uint32_t		line = 0;
		uint32_t		column = 0;
		SymbolKind		kind = SymbolKind::Unknown;
		uint8_t			flags = 0;
		bool			isScope = false;
		bool			hasBody = false;
	};

	struct ImportSpec
	{
		std::string	module;
		bool			star = false;
	};

	struct IndexRequest
	{
		std::string				path;
		std::string				moduleName;
		std::u32string_view		text;
		std::vector<std::string>	includeDirs;
		std::vector<std::string>	systemDirs;
		bool					indexBodies = true;
		std::vector<std::string>*	includesOut = nullptr;
		std::vector<ImportSpec>*	importsOut = nullptr;
	};

	class IFrontend
	{
	public:
		virtual ~IFrontend() = default;

		[[nodiscard]] virtual LangId Id() const = 0;
		[[nodiscard]] virtual std::vector<std::string_view> Extensions() const = 0;

		virtual void IndexFile(const IndexRequest& request, std::vector<Definition>& out) = 0;

		[[nodiscard]] virtual bool SupportsIndex() const = 0;

		[[nodiscard]] virtual std::vector<Token> Tokenize(std::u32string_view text) const = 0;

		virtual void HighlightLine(std::u32string_view line, const HighlightState& in, HighlightState& out, std::vector<HighlightSpan>& spans) const = 0;
	};
}
