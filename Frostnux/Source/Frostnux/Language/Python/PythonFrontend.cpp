#include <fxpch.h>
#include "Frostnux/Language/Python/PythonFrontend.h"

#include <algorithm>

namespace Frostnux::Language::Python
{
	namespace
	{
		struct PyLineState
		{
			enum class Mode : uint8_t { Normal = 0, TripleSingle, TripleDouble };

			Mode mode = Mode::Normal;
		};

		constexpr uint8_t kPyStateKind = 2;

		[[nodiscard]] constexpr bool IsControlKw(std::u32string_view w) noexcept
		{
			return w == U"if" || w == U"elif" || w == U"else" || w == U"for" || w == U"while"
				|| w == U"break" || w == U"continue" || w == U"return" || w == U"yield"
				|| w == U"try" || w == U"except" || w == U"finally" || w == U"raise"
				|| w == U"with" || w == U"as" || w == U"pass" || w == U"assert"
				|| w == U"import" || w == U"from" || w == U"global" || w == U"nonlocal"
				|| w == U"del" || w == U"await" || w == U"async";
		}

		[[nodiscard]] constexpr bool IsKeywordKw(std::u32string_view w) noexcept
		{
			return w == U"def" || w == U"class" || w == U"lambda"
				|| w == U"in" || w == U"is" || w == U"not" || w == U"and" || w == U"or";
		}

		[[nodiscard]] constexpr bool IsTypeKw(std::u32string_view w) noexcept
		{
			return w == U"int" || w == U"float" || w == U"complex" || w == U"bool"
				|| w == U"str" || w == U"bytes" || w == U"bytearray" || w == U"memoryview"
				|| w == U"list" || w == U"dict" || w == U"set" || w == U"frozenset"
				|| w == U"tuple" || w == U"range" || w == U"object" || w == U"type" || w == U"super"
				|| w == U"Exception" || w == U"ValueError" || w == U"TypeError"
				|| w == U"KeyError" || w == U"IndexError" || w == U"RuntimeError"
				|| w == U"AttributeError" || w == U"OSError" || w == U"StopIteration";
		}

		[[nodiscard]] constexpr bool IsConstantKw(std::u32string_view w) noexcept
		{
			return w == U"True" || w == U"False" || w == U"None" || w == U"NotImplemented";
		}

		[[nodiscard]] constexpr bool IsDigit(char32_t c) noexcept
		{
			return c >= U'0' && c <= U'9';
		}

		[[nodiscard]] constexpr bool IsIdentifierStart(char32_t c) noexcept
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c >= 0x80;
		}

		[[nodiscard]] constexpr bool IsIdentifierChar(char32_t c) noexcept
		{
			return IsIdentifierStart(c) || IsDigit(c);
		}

		[[nodiscard]] constexpr bool IsOpChar(char32_t c) noexcept
		{
			constexpr std::u32string_view ops = U"+-*/%=<>!&|^~?:;,.()[]{}@";
			for (char32_t o : ops)
			{
				if (o == c)
					return true;
			}

			return false;
		}

		[[nodiscard]] std::u32string_view TripleQuoteOf(PyLineState::Mode mode) noexcept
		{
			return mode == PyLineState::Mode::TripleSingle ? std::u32string_view(U"'''") : std::u32string_view(U"\"\"\"");
		}
	}

	std::vector<std::string_view> PythonFrontend::Extensions() const
	{
		static const std::vector<std::string_view> extensions =
		{
			"py", "pyi", "pyw"
		};

		return extensions;
	}

	void PythonFrontend::IndexFile(const IndexRequest& request, std::vector<Definition>& out)
	{
		(void)request;
		(void)out;
	}

	std::vector<Token> PythonFrontend::Tokenize(std::u32string_view text) const
	{
		(void)text;
		return {};
	}

	void PythonFrontend::HighlightLine(std::u32string_view s, const HighlightState& in, HighlightState& out, std::vector<HighlightSpan>& spans) const
	{
		spans.clear();

		PyLineState st;
		if (!ReadHighlightState(in, kPyStateKind, st))
			st = PyLineState{};

		const int n = static_cast<int>(s.size());
		int i = 0;

		auto push = [&](int a, int b, HighlightRole role)
			{
				if (b > a)
					spans.push_back({ static_cast<uint32_t>(a), static_cast<uint32_t>(b - a), role });
			};

		if (st.mode != PyLineState::Mode::Normal) [[unlikely]]
		{
			const std::u32string_view closer = TripleQuoteOf(st.mode);
			const std::size_t pos = s.find(closer);

			if (pos != std::u32string_view::npos)
			{
				push(0, static_cast<int>(pos + closer.size()), HighlightRole::String);
				i = static_cast<int>(pos + closer.size());
				st.mode = PyLineState::Mode::Normal;
			}
			else
			{
				push(0, n, HighlightRole::String);
				WriteHighlightState(out, kPyStateKind, st);
				return;
			}
		}

		while (i < n)
		{
			const char32_t c = s[(size_t)i];

			if (c == U'#') [[unlikely]]
			{
				push(i, n, HighlightRole::Comment);
				break;
			}

			if (c == U'"' || c == U'\'')
			{
				const bool triple = i + 2 < n && s[(size_t)i + 1] == c && s[(size_t)i + 2] == c;

				if (triple)
				{
					const std::u32string_view closer = TripleQuoteOf(
						c == U'\'' ? PyLineState::Mode::TripleSingle : PyLineState::Mode::TripleDouble);

					const std::size_t pos = s.find(closer, static_cast<size_t>(i) + 3);

					if (pos != std::u32string_view::npos)
					{
						push(i, static_cast<int>(pos + closer.size()), HighlightRole::String);
						i = static_cast<int>(pos + closer.size());
					}
					else
					{
						push(i, n, HighlightRole::String);
						st.mode = c == U'\'' ? PyLineState::Mode::TripleSingle : PyLineState::Mode::TripleDouble;
						WriteHighlightState(out, kPyStateKind, st);
						return;
					}

					continue;
				}

				int p = i + 1;
				while (p < n)
				{
					if (s[(size_t)p] == U'\\' && p + 1 < n)
					{
						p += 2;
						continue;
					}

					if (s[(size_t)p] == c)
					{
						++p;
						break;
					}

					++p;
				}

				push(i, p, HighlightRole::String);
				i = p;
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < n && IsDigit(s[(size_t)i + 1])))
			{
				int p = i;
				while (p < n && (IsIdentifierChar(s[(size_t)p]) || s[(size_t)p] == U'.'))
					++p;

				push(i, p, HighlightRole::Number);
				i = p;
				continue;
			}

			if (IsIdentifierStart(c)) [[likely]]
			{
				int p = i;
				while (p < n && IsIdentifierChar(s[(size_t)p]))
					++p;

				const std::u32string_view w = s.substr((size_t)i, (size_t)(p - i));

				HighlightRole role = HighlightRole::Identifier;
				if (IsControlKw(w))				role = HighlightRole::Control;
				else if (IsKeywordKw(w))		role = HighlightRole::Keyword;
				else if (IsTypeKw(w))			role = HighlightRole::Type;
				else if (IsConstantKw(w))		role = HighlightRole::Macro;
				else
				{
					int q = p;
					while (q < n && (s[(size_t)q] == U' ' || s[(size_t)q] == U'\t'))
						++q;

					if (q < n && s[(size_t)q] == U'(')
						role = HighlightRole::Function;
				}

				push(i, p, role);
				i = p;
				continue;
			}

			if (IsOpChar(c))
			{
				int p = i;
				while (p < n && IsOpChar(s[(size_t)p]))
					++p;

				push(i, p, HighlightRole::Operator);
				i = p;
				continue;
			}

			++i;
		}

		WriteHighlightState(out, kPyStateKind, PyLineState{});
	}
}