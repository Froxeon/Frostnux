#pragma once

#include "Frostnux/Language/Cpp/Token.h"
#include "Frostnux/Language/SourceLocation.h"

#include <string>
#include <vector>

namespace Frostnux::Language::Cpp
{
	enum class DirectiveKind : uint8_t
	{
		Unknown,
		Define,
		Undef,
		Include,
		If,
		Ifdef,
		Ifndef,
		Elif,
		Else,
		Endif,
		Pragma,
		Error,
		Line,
	};

	struct Directive
	{
		DirectiveKind		kind = DirectiveKind::Unknown;
		FileId				file;

		uint32_t			line = 0;
		uint32_t			offset = 0;

		std::u32string		macroName;
		std::u32string		includeText;
		bool				includeIsSystem = false;

		std::u32string		text;
		std::vector<Token>	args;
	};

	[[nodiscard]] Directive ParseDirective(std::u32string_view source, const Token& ppToken, FileId file);
}