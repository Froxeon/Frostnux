#pragma once

#include "Frostnux/Language/SourceLocation.h"

#include <string>
#include <string_view>

namespace Frostnux::Language
{
	namespace UsrSigil
	{
		inline constexpr char32_t Namespace	= U'N';
		inline constexpr char32_t Type		= U'S';
		inline constexpr char32_t Union		= U'U';
		inline constexpr char32_t Enum		= U'E';
		inline constexpr char32_t Alias		= U'T';
		inline constexpr char32_t Function	= U'F';
		inline constexpr char32_t Variable	= U'V';
		inline constexpr char32_t Block		= U'B';
	}

	[[nodiscard]] char32_t		UsrPrefixOf(LangId lang);
	[[nodiscard]] std::u32string UsrRoot(LangId lang);
	[[nodiscard]] std::u32string UsrAppend(std::u32string_view parent, char32_t sigil, std::u32string_view name);
}