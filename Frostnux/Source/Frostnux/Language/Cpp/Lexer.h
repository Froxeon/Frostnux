#pragma once

#include "Frostnux/Language/Token.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Frostnux::Language::Cpp
{
	class Lexer
	{
	public:
		static std::vector<Token> Tokenize(std::u32string_view source);

		[[nodiscard]] static bool IsKeyword(std::u32string_view text);

		[[nodiscard]] static constexpr bool IsIdentifierStart(char32_t c) noexcept
		{
			return Frostnux::Language::IsIdentifierStart(c);
		}

		[[nodiscard]] static constexpr bool IsIdentifierChar(char32_t c) noexcept
		{
			return Frostnux::Language::IsIdentifierChar(c);
		}

		[[nodiscard]] static constexpr bool IsSpace(char32_t c) noexcept
		{
			return c == U' ' || c == U'\t' || c == U'\r' || c == U'\v' || c == U'\f';
		}

		[[nodiscard]] static std::u32string_view TextOf(std::u32string_view source, const Token& token)
		{
			return Frostnux::Language::TextOf(source, token);
		}
	};
}