#pragma once

#include <cstdint>

namespace Frostnux::Language::Cpp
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
		TokFromMacroExpansion	= 1u << 5,		// P2 预留：由宏展开产生
		TokFromInclude			= 1u << 6,		// P2 预留：来自被包含的文件
	};

	struct Token
	{
		uint32_t		offset = 0;
		uint32_t		length = 0;
		uint16_t		line = 0;
		uint16_t		column = 0;
		TokenKind		kind = TokenKind::EndOfFile;
		uint8_t			flags = 0;
		uint16_t		fileId = 0;			// P2 预留：0 = 未盖章

		[[nodiscard]] bool Has(uint8_t f) const noexcept { return (flags & f) != 0; }
	};

	static_assert(sizeof(Token) == 16, "Token must stay 16 bytes");
}