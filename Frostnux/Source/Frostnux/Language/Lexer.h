#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux {

	enum class TokenKind : uint8_t
	{
		EndOfFile,
		Identifier,
		Keyword,
		Number,
		String,
		Character,
		Comment,
		Preprocessor,
		Punctuation
	};

	struct Token
	{
		TokenKind kind = TokenKind::EndOfFile;
		uint32_t  begin = 0;
		uint32_t  end = 0;
		uint32_t  line = 1;
		uint32_t  column = 1;
	};

	class Lexer
	{
	public:
		static std::vector<Token> Tokenize(std::string_view source);
		static bool IsKeyword(std::string_view text);
		static std::string_view Text(std::string_view source, const Token& token);
	};

}