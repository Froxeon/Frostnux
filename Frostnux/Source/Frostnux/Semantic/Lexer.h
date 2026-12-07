#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Frostnux::Semantic {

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

	struct Token
	{
		uint32_t		offset = 0;
		uint32_t		length = 0;
		uint16_t		line = 0;
		uint16_t		column = 0;
		TokenKind		kind = TokenKind::EndOfFile;
	};

	static_assert(sizeof(Token) == 16, "Token must stay 16 bytes");

	class Lexer
	{
	public:
		static std::vector<Token> Tokenize(std::u32string_view source);

		[[nodiscard]] static bool IsKeyword(std::u32string_view text);

		[[nodiscard]] static std::u32string_view TextOf(std::u32string_view source, const Token& token)
		{
			if (token.offset >= source.size())
				return {};
			const size_t len = std::min<size_t>(token.length, source.size() - token.offset);
			return source.substr(token.offset, len);
		}
	};

}