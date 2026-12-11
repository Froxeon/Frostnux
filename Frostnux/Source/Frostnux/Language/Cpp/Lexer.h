#pragma once

#include "Frostnux/Language/Cpp/Token.h"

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
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c >= 0x80;
		}

		[[nodiscard]] static constexpr bool IsIdentifierChar(char32_t c) noexcept
		{
			return IsIdentifierStart(c) || (c >= U'0' && c <= U'9');
		}

		[[nodiscard]] static constexpr bool IsSpace(char32_t c) noexcept
		{
			return c == U' ' || c == U'\t' || c == U'\r' || c == U'\v' || c == U'\f';
		}

		[[nodiscard]] static std::u32string_view TextOf(std::u32string_view source, const Token& token)
		{
			if (token.offset >= source.size())
				return {};
			const size_t len = std::min<size_t>(token.length, source.size() - token.offset);
			return source.substr(token.offset, len);
		}
	};
}