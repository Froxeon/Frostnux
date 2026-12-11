#include "fxpch.h"
#include "Lexer.h"

#include <algorithm>
#include <unordered_map>

namespace Frostnux::Language::Cpp {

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

		[[nodiscard]] bool IsEncodingPrefix(std::u32string_view t)
		{
			return IsAsciiEqual(t, "L") || IsAsciiEqual(t, "u") || IsAsciiEqual(t, "U") || IsAsciiEqual(t, "u8");
		}

		[[nodiscard]] bool IsRawPrefix(std::u32string_view t)
		{
			return IsAsciiEqual(t, "R") || IsAsciiEqual(t, "LR") || IsAsciiEqual(t, "uR") || IsAsciiEqual(t, "UR") || IsAsciiEqual(t, "u8R");
		}

		[[nodiscard]] size_t ScanNumber(std::u32string_view s, size_t i)
		{
			const size_t n = s.size();
			auto dig = [](char32_t c) { return c >= U'0' && c <= U'9'; };
			auto hxd = [&](char32_t c) { return dig(c) || (c >= U'a' && c <= U'f') || (c >= U'A' && c <= U'F'); };

			if (i + 1 < n && s[i] == U'0' && (s[i + 1] == U'x' || s[i + 1] == U'X'))
			{
				i += 2;
				while (i < n && (hxd(s[i]) || s[i] == U'\'')) ++i;
				if (i < n && s[i] == U'.') { ++i; while (i < n && (hxd(s[i]) || s[i] == U'\'')) ++i; }
				if (i < n && (s[i] == U'p' || s[i] == U'P'))
				{
					const size_t save = i++;
					if (i < n && (s[i] == U'+' || s[i] == U'-')) ++i;
					if (i < n && dig(s[i])) { while (i < n && dig(s[i])) ++i; }
					else i = save;
				}
			}
			else if (i + 1 < n && s[i] == U'0' && (s[i + 1] == U'b' || s[i + 1] == U'B'))
			{
				i += 2;
				while (i < n && (s[i] == U'0' || s[i] == U'1' || s[i] == U'\'')) ++i;
			}
			else
			{
				while (i < n && (dig(s[i]) || s[i] == U'\'')) ++i;
				if (i < n && s[i] == U'.' && !(i + 1 < n && s[i + 1] == U'.'))
				{
					++i;
					while (i < n && (dig(s[i]) || s[i] == U'\'')) ++i;
				}
				if (i < n && (s[i] == U'e' || s[i] == U'E'))
				{
					const size_t save = i++;
					if (i < n && (s[i] == U'+' || s[i] == U'-')) ++i;
					if (i < n && dig(s[i])) { while (i < n && dig(s[i])) ++i; }
					else i = save;
				}
			}

			while (i < n && Lexer::IsIdentifierChar(s[i]) && s[i] < 0x80) ++i;
			return i;
		}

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
		bool lineStart = true;
		bool hadSpace = false;

		auto take = [&]() -> char32_t
			{
				const char32_t c = source[i++];
				if (c == U'\n') { ++line; column = 0; lineStart = true; }
				else ++column;
				return c;
			};

		auto push = [&](TokenKind kind, size_t start, int sline, int scol, bool atStart, bool adjacent, uint8_t extra)
			{
				Token t{};
				t.kind = kind;
				t.offset = static_cast<uint32_t>(start);
				t.length = static_cast<uint32_t>(i - start);
				t.line = static_cast<uint16_t>(std::min(sline, 0xFFFF));
				t.column = static_cast<uint16_t>(std::min(scol, 0xFFFF));
				t.flags = static_cast<uint8_t>(extra | (atStart ? TokAtLineStart : 0) | (adjacent ? TokAdjacentToPrev : 0));
				out.push_back(t);
				lineStart = false;
				hadSpace = false;
			};

		auto scanQuoted = [&](char32_t quote) -> bool
			{
				take();
				while (i < source.size())
				{
					const char32_t ch = source[i];
					if (ch == U'\\' && i + 1 < source.size()) { take(); take(); continue; }
					take();
					if (ch == quote) return true;
					if (ch == U'\n') return false;
				}
				return false;
			};

		auto scanRawBody = [&](std::u32string& delim) -> bool
			{
				delim.clear();
				while (i < source.size() && source[i] != U'(')
				{
					if (source[i] == U'\n' || source[i] == U'"' || delim.size() >= 16)
						return false;
					delim.push_back(take());
				}
				if (i >= source.size() || source[i] != U'(')
					return false;
				take();

				while (i < source.size())
				{
					if (source[i] == U')')
					{
						size_t k = 0;
						while (k < delim.size() && i + 1 + k < source.size() && source[i + 1 + k] == delim[k]) ++k;
						if (k == delim.size() && i + 1 + k < source.size() && source[i + 1 + k] == U'"')
						{
							take();
							for (size_t d = 0; d < delim.size(); ++d) take();
							take();
							return true;
						}
					}
					take();
				}
				return false;
			};

		while (i < source.size())
		{
			const char32_t c = source[i];

			if (c == U'\n') { take(); hadSpace = true; continue; }
			if (IsSpace(c)) { take(); hadSpace = true; continue; }

			const size_t	start = i;
			const int		sline = line;
			const int		scol = column;
			const bool		atStart = lineStart;
			const bool		adjacent = !hadSpace;

			if (c == U'/' && i + 1 < source.size() && source[i + 1] == U'/')
			{
				while (i < source.size() && source[i] != U'\n') take();
				push(TokenKind::Comment, start, sline, scol, atStart, adjacent, 0);
				if (atStart) lineStart = true;
				continue;
			}

			if (c == U'/' && i + 1 < source.size() && source[i + 1] == U'*')
			{
				take(); take();
				bool closed = false;
				while (i < source.size())
				{
					if (source[i] == U'*' && i + 1 < source.size() && source[i + 1] == U'/')
					{
						take(); take(); closed = true; break;
					}
					take();
				}
				push(TokenKind::Comment, start, sline, scol, atStart, adjacent, closed ? 0 : TokUnterminated);
				if (atStart) lineStart = true;
				continue;
			}

			if (c == U'#' && atStart)
			{
				uint8_t extra = 0;
				while (i < source.size() && source[i] != U'\n')
				{
					if (source[i] == U'\\' && i + 1 < source.size() && source[i + 1] == U'\n')
					{
						take(); take();
						extra |= TokSpliceEncountered;
						continue;
					}
					take();
				}
				push(TokenKind::Preprocessor, start, sline, scol, atStart, adjacent, extra);
				continue;
			}

			if (c == U'"' || c == U'\'')
			{
				const bool closed = scanQuoted(c);
				push(c == U'"' ? TokenKind::String : TokenKind::Character,
					start, sline, scol, atStart, adjacent, closed ? 0 : TokUnterminated);
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < source.size() && IsDigit(source[i + 1])))
			{
				const size_t end = ScanNumber(source, i);
				while (i < end) take();
				push(TokenKind::Number, start, sline, scol, atStart, adjacent, 0);
				continue;
			}

			if (IsIdentifierStart(c))
			{
				while (i < source.size() && IsIdentifierChar(source[i])) take();
				const std::u32string_view text = source.substr(start, i - start);

				if (i < source.size() && (source[i] == U'"' || source[i] == U'\''))
				{
					if (IsRawPrefix(text) && source[i] == U'"')
					{
						const size_t	savedI = i;
						const int		savedCol = column;
						take();

						std::u32string delim;
						if (scanRawBody(delim))
						{
							push(TokenKind::String, start, sline, scol, atStart, adjacent, 0);
							continue;
						}

						i = savedI;
						column = savedCol;
					}
					else if (IsEncodingPrefix(text))
					{
						const char32_t quote = source[i];
						const bool closed = scanQuoted(quote);
						push(quote == U'"' ? TokenKind::String : TokenKind::Character,
							start, sline, scol, atStart, adjacent, closed ? 0 : TokUnterminated);
						continue;
					}
				}

				push(IsKeyword(text) ? TokenKind::Keyword : TokenKind::Identifier, start, sline, scol, atStart, adjacent, 0);
				continue;
			}

			const size_t punctLen = MatchPunct(source, i);
			for (size_t k = 0; k < punctLen; ++k) take();
			push(TokenKind::Punct, start, sline, scol, atStart, adjacent, 0);
		}

		Token eof{};
		eof.kind = TokenKind::EndOfFile;
		eof.offset = static_cast<uint32_t>(source.size());
		eof.flags = TokAtLineStart;
		out.push_back(eof);
		return out;
	}

}