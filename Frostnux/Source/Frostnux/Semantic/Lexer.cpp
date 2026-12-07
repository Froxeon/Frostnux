#include "fxpch.h"
#include "Lexer.h"

#include <algorithm>
#include <unordered_map>

namespace Frostnux::Semantic {

	namespace {

		constexpr uint64_t kFnvOffset = 14695981039346656037ull;
		constexpr uint64_t kFnvPrime = 1099511628211ull;

		[[nodiscard]] uint64_t HashAscii(std::u32string_view text)
		{
			uint64_t h = kFnvOffset;
			for (char32_t c : text)
			{
				h ^= static_cast<uint64_t>(c & 0xFF);
				h *= kFnvPrime;
			}
			return h;
		}

		const std::unordered_map<uint64_t, const char*>& KeywordTable()
		{
			static const std::unordered_map<uint64_t, const char*> table = []
				{
					static const char* const words[] =
					{
						"alignas", "alignof", "and", "asm", "auto", "bool", "break", "case", "catch", "char",
						"char8_t", "char16_t", "char32_t", "class", "co_await", "co_return", "co_yield", "concept", "const", "consteval",
						"constexpr", "constinit", "const_cast", "continue", "decltype", "default", "delete", "do", "double", "dynamic_cast",
						"else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto",
						"if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "nullptr",
						"operator", "or", "private", "protected", "public", "register", "reinterpret_cast", "requires", "return", "short",
						"signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local",
						"throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual",
						"void", "volatile", "wchar_t", "while", "xor",
					};

					std::unordered_map<uint64_t, const char*> map;
					map.reserve(128);
					for (const char* w : words)
					{
						uint64_t h = kFnvOffset;
						for (const char* p = w; *p; ++p)
						{
							h ^= static_cast<uint64_t>(static_cast<unsigned char>(*p));
							h *= kFnvPrime;
						}
						map.emplace(h, w);
					}
					return map;
				}();
			return table;
		}

		[[nodiscard]] bool IsAsciiEqual(std::u32string_view text, const char* ascii)
		{
			size_t i = 0;
			for (; i < text.size() && ascii[i] != '\0'; ++i)
			{
				if (text[i] > 0x7F || static_cast<unsigned char>(ascii[i]) != static_cast<unsigned char>(text[i]))
					return false;
			}
			return i == text.size() && ascii[i] == '\0';
		}

		[[nodiscard]] bool IsDigit(char32_t c) { return c >= U'0' && c <= U'9'; }
		[[nodiscard]] bool IsSpace(char32_t c) { return c == U' ' || c == U'\t' || c == U'\r' || c == U'\v' || c == U'\f'; }
		[[nodiscard]] bool IsIdentStart(char32_t c)
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c >= 0x80;
		}
		[[nodiscard]] bool IsIdentChar(char32_t c) { return IsIdentStart(c) || IsDigit(c); }

		struct MultiPunct { const char* text; size_t len; };

		const MultiPunct kMultiPuncts[] =
		{
			{ "->*", 3 }, { "<<=", 3 }, { ">>=", 3 }, { "...", 3 }, { "<=>", 3 },
			{ "::", 2 }, { "->", 2 }, { "++", 2 }, { "--", 2 }, { "<<", 2 }, { ">>", 2 },
			{ "<=", 2 }, { ">=", 2 }, { "==", 2 }, { "!=", 2 }, { "&&", 2 }, { "||", 2 },
			{ "+=", 2 }, { "-=", 2 }, { "*=", 2 }, { "/=", 2 }, { "%=", 2 }, { "&=", 2 },
			{ "|=", 2 }, { "^=", 2 }, { ".*", 2 }, { "##", 2 },
		};

		[[nodiscard]] size_t MatchPunct(std::u32string_view src, size_t pos)
		{
			for (const auto& mp : kMultiPuncts)
			{
				if (pos + mp.len > src.size())
					continue;

				bool ok = true;
				for (size_t k = 0; k < mp.len; ++k)
				{
					if (static_cast<char32_t>(static_cast<unsigned char>(mp.text[k])) != src[pos + k])
					{
						ok = false;
						break;
					}
				}
				if (ok)
					return mp.len;
			}
			return 1;
		}

		[[nodiscard]] bool IsRawStringPrefix(std::u32string_view text)
		{
			return IsAsciiEqual(text, "R") || IsAsciiEqual(text, "LR") || IsAsciiEqual(text, "uR")
				|| IsAsciiEqual(text, "UR") || IsAsciiEqual(text, "u8R");
		}

	}

	bool Lexer::IsKeyword(std::u32string_view text)
	{
		if (text.empty() || text.size() > 20)
			return false;

		for (char32_t c : text)
			if (c > 0x7F)
				return false;

		const auto& table = KeywordTable();
		const auto it = table.find(HashAscii(text));
		if (it == table.end())
			return false;

		return IsAsciiEqual(text, it->second);
	}

	std::vector<Token> Lexer::Tokenize(std::u32string_view source)
	{
		std::vector<Token> out;
		out.reserve(source.size() / 4 + 16);

		size_t i = 0;
		int line = 0;
		int column = 0;
		bool atLineStart = true;

		auto take = [&]() -> char32_t
			{
				const char32_t c = source[i++];
				if (c == U'\n') { ++line; column = 0; }
				else ++column;
				return c;
			};

		auto push = [&](TokenKind kind, size_t start, int startLine, int startColumn)
			{
				Token token{};
				token.kind = kind;
				token.offset = static_cast<uint32_t>(start);
				token.length = static_cast<uint32_t>(i - start);
				token.line = static_cast<uint16_t>(std::min(startLine, 0xFFFF));
				token.column = static_cast<uint16_t>(std::min(startColumn, 0xFFFF));
				out.push_back(token);
			};

		while (i < source.size())
		{
			const char32_t c = source[i];

			if (c == U'\n')
			{
				take();
				atLineStart = true;
				continue;
			}

			if (IsSpace(c))
			{
				take();
				continue;
			}

			const size_t start = i;
			const int startLine = line;
			const int startColumn = column;

			if (c == U'/' && i + 1 < source.size() && source[i + 1] == U'/')
			{
				while (i < source.size() && source[i] != U'\n')
					take();
				push(TokenKind::Comment, start, startLine, startColumn);
				continue;
			}

			if (c == U'/' && i + 1 < source.size() && source[i + 1] == U'*')
			{
				take();
				take();
				while (i < source.size())
				{
					if (source[i] == U'*' && i + 1 < source.size() && source[i + 1] == U'/')
					{
						take();
						take();
						break;
					}
					take();
				}
				push(TokenKind::Comment, start, startLine, startColumn);
				continue;
			}

			if (c == U'#' && atLineStart)
			{
				while (i < source.size() && source[i] != U'\n')
				{
					if (source[i] == U'\\' && i + 1 < source.size() && source[i + 1] == U'\n')
					{
						take();
						take();
						continue;
					}
					take();
				}
				push(TokenKind::Preprocessor, start, startLine, startColumn);
				continue;
			}

			if (c == U'"')
			{
				take();
				while (i < source.size())
				{
					const char32_t ch = source[i];
					if (ch == U'\\' && i + 1 < source.size())
					{
						take();
						take();
						continue;
					}
					take();
					if (ch == U'"')
						break;
					if (ch == U'\n')
						break;
				}
				push(TokenKind::String, start, startLine, startColumn);
				atLineStart = false;
				continue;
			}

			if (c == U'\'')
			{
				take();
				while (i < source.size())
				{
					const char32_t ch = source[i];
					if (ch == U'\\' && i + 1 < source.size())
					{
						take();
						take();
						continue;
					}
					take();
					if (ch == U'\'')
						break;
					if (ch == U'\n')
						break;
				}
				push(TokenKind::Character, start, startLine, startColumn);
				atLineStart = false;
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < source.size() && IsDigit(source[i + 1])))
			{
				while (i < source.size())
				{
					const char32_t ch = source[i];
					if (IsIdentChar(ch) || ch == U'.' || ch == U'\'')
					{
						const bool prevIsExp = (ch == U'e' || ch == U'E' || ch == U'p' || ch == U'P');
						take();
						if (prevIsExp && i < source.size() && (source[i] == U'+' || source[i] == U'-'))
							take();
						continue;
					}
					break;
				}
				push(TokenKind::Number, start, startLine, startColumn);
				atLineStart = false;
				continue;
			}

			if (IsIdentStart(c))
			{
				while (i < source.size() && IsIdentChar(source[i]))
					take();

				const std::u32string_view text = source.substr(start, i - start);

				if (IsRawStringPrefix(text) && i < source.size() && source[i] == U'"')
				{
					take();
					std::u32string delimiter;
					while (i < source.size() && source[i] != U'(' && delimiter.size() < 16)
					{
						delimiter.push_back(take());
					}
					if (i < source.size() && source[i] == U'(')
						take();

					while (i < source.size())
					{
						if (source[i] == U')')
						{
							size_t k = 0;
							for (; k < delimiter.size(); ++k)
							{
								if (i + 1 + k >= source.size() || source[i + 1 + k] != delimiter[k])
									break;
							}
							if (k == delimiter.size() && i + 1 + k < source.size() && source[i + 1 + k] == U'"')
							{
								take();
								for (size_t d = 0; d < delimiter.size(); ++d)
									take();
								take();
								break;
							}
						}
						take();
					}

					push(TokenKind::String, start, startLine, startColumn);
					atLineStart = false;
					continue;
				}

				push(IsKeyword(text) ? TokenKind::Keyword : TokenKind::Identifier, start, startLine, startColumn);
				atLineStart = false;
				continue;
			}

			const size_t punctLen = MatchPunct(source, i);
			for (size_t k = 0; k < punctLen; ++k)
				take();

			push(TokenKind::Punct, start, startLine, startColumn);
			atLineStart = false;
		}

		Token eof{};
		eof.kind = TokenKind::EndOfFile;
		eof.offset = static_cast<uint32_t>(source.size());
		eof.length = 0;
		eof.line = static_cast<uint16_t>(std::min(line, 0xFFFF));
		eof.column = static_cast<uint16_t>(std::min(column, 0xFFFF));
		out.push_back(eof);

		return out;
	}

}