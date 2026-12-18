#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Frostnux::Language
{
	enum class TokenKind : uint8_t
	{
		EndOfFile,
		Identifier,
		Keyword,
		Number,
		String,
		Character,
		Punct,
		Comment,
		Preprocessor,
	};

	enum TokenFlags : uint8_t
	{
		TokAtLineStart			= 1u << 0,
		TokAdjacentToPrev		= 1u << 1,
		TokUnterminated			= 1u << 3,
		TokSpliceEncountered	= 1u << 4,
		TokFromMacroExpansion	= 1u << 5,
		TokFromInclude			= 1u << 6,
	};

	struct Token
	{
		uint32_t		offset = 0;
		uint32_t		length = 0;
		uint32_t		line = 0;
		uint32_t		column = 0;
		TokenKind		kind = TokenKind::EndOfFile;
		uint8_t			flags = 0;
		uint16_t		fileId = 0;

		[[nodiscard]] bool Has(uint8_t f) const noexcept { return (flags & f) != 0; }
	};

	static_assert(sizeof(Token) == 20, "Token layout");

	[[nodiscard]] inline std::u32string_view TextOf(std::u32string_view source, const Token& token)
	{
		if (token.offset >= source.size())
			return {};

		const std::size_t len = std::min<std::size_t>(token.length, source.size() - token.offset);
		return source.substr(token.offset, len);
	}

	[[nodiscard]] constexpr bool IsIdentifierStart(char32_t c) noexcept
	{
		return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c >= 0x80;
	}

	[[nodiscard]] constexpr bool IsIdentifierChar(char32_t c) noexcept
	{
		return IsIdentifierStart(c) || (c >= U'0' && c <= U'9');
	}
}