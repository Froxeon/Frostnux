#include <fxpch.h>
#include "Frostnux/Language/Cpp/CppFrontend.h"
#include "Frostnux/Language/Cpp/DeclarationParser.h"
#include "Frostnux/Language/Cpp/Lexer.h"
#include "Frostnux/Language/Cpp/Preprocessor.h"
#include "Frostnux/Language/FileTable.h"

#include <algorithm>
#include <filesystem>

namespace Frostnux::Language::Cpp
{
	namespace
	{
		struct CppLineState
		{
			enum class Mode : uint8_t { Normal = 0, BlockComment, RawString };

			static constexpr uint8_t kMaxDelim = 16;

			Mode	mode = Mode::Normal;
			bool	lineContinuation = false;
			uint8_t	delimLen = 0;
			char	delim[kMaxDelim] = {};

			[[nodiscard]] std::string_view Delim() const noexcept
			{
				return std::string_view(delim, delimLen);
			}

			void SetDelim(std::string_view d) noexcept
			{
				delimLen = static_cast<uint8_t>(std::min<std::size_t>(d.size(), kMaxDelim));
				std::copy_n(d.begin(), delimLen, delim);
			}

			void ClearDelim() noexcept
			{
				delimLen = 0;
				std::fill(std::begin(delim), std::end(delim), '\0');
			}
		};

		static_assert(sizeof(CppLineState) <= HighlightState::kInlineBytes, "cpp highlight state exceeds inline storage");

		constexpr uint8_t kCppStateKind = 1;

		[[nodiscard]] constexpr bool IsControlKw(std::u32string_view w) noexcept
		{
			return w == U"if" || w == U"else" || w == U"for" || w == U"while"
				|| w == U"do" || w == U"switch" || w == U"case" || w == U"default"
				|| w == U"break" || w == U"continue" || w == U"return" || w == U"goto"
				|| w == U"try" || w == U"catch" || w == U"throw"
				|| w == U"co_await" || w == U"co_return" || w == U"co_yield";
		}

		[[nodiscard]] constexpr bool IsTypeKw(std::u32string_view w) noexcept
		{
			return w == U"int" || w == U"long" || w == U"short" || w == U"char"
				|| w == U"bool" || w == U"float" || w == U"double" || w == U"void"
				|| w == U"wchar_t" || w == U"char8_t" || w == U"char16_t" || w == U"char32_t"
				|| w == U"signed" || w == U"unsigned" || w == U"size_t" || w == U"ptrdiff_t"
				|| w == U"nullptr_t" || w == U"string" || w == U"vector" || w == U"map"
				|| w == U"unordered_map" || w == U"set" || w == U"unordered_set"
				|| w == U"pair" || w == U"tuple" || w == U"array"
				|| w == U"shared_ptr" || w == U"unique_ptr" || w == U"weak_ptr"
				|| w == U"optional" || w == U"variant" || w == U"string_view"
				|| w == U"span" || w == U"function" || w == U"atomic"
				|| w == U"thread" || w == U"mutex";
		}

		[[nodiscard]] constexpr bool IsKeywordKw(std::u32string_view w) noexcept
		{
			return w == U"class" || w == U"struct" || w == U"union" || w == U"enum"
				|| w == U"namespace" || w == U"template" || w == U"typename" || w == U"using"
				|| w == U"public" || w == U"private" || w == U"protected" || w == U"virtual"
				|| w == U"override" || w == U"final" || w == U"static" || w == U"extern"
				|| w == U"inline" || w == U"constexpr" || w == U"consteval" || w == U"constinit"
				|| w == U"const" || w == U"volatile" || w == U"mutable" || w == U"friend"
				|| w == U"explicit" || w == U"operator" || w == U"new" || w == U"delete"
				|| w == U"this" || w == U"sizeof" || w == U"alignof" || w == U"decltype"
				|| w == U"noexcept" || w == U"static_assert" || w == U"concept"
				|| w == U"requires" || w == U"auto";
		}

		[[nodiscard]] constexpr bool IsMacroKw(std::u32string_view w) noexcept
		{
			return w == U"NULL" || w == U"true" || w == U"false"
				|| w == U"TRUE" || w == U"FALSE" || w == U"EOF";
		}

		[[nodiscard]] constexpr bool IsDigit(char32_t c) noexcept
		{
			return c >= U'0' && c <= U'9';
		}

		[[nodiscard]] constexpr bool IsOpChar(char32_t c) noexcept
		{
			constexpr std::u32string_view ops = U"+-*/%=<>!&|^~?:;,.()[]{}";
			for (char32_t o : ops)
			{
				if (o == c)
					return true;
			}

			return false;
		}
	}

	std::vector<std::string_view> CppFrontend::Extensions() const
	{
		static const std::vector<std::string_view> extensions =
		{
			"cpp", "cc", "cxx", "c++", "c", "hpp", "hh", "hxx", "h++", "h", "inl", "ipp", "ixx", "cppm"
		};

		return extensions;
	}

	std::vector<Token> CppFrontend::Tokenize(std::u32string_view text) const
	{
		return Lexer::Tokenize(text);
	}

	void CppFrontend::IndexFile(const IndexRequest& request, std::vector<Definition>& out)
	{
		FileTable files;
		const FileId id = files.Add(request.path, std::u32string(request.text));

		if (!id)
			return;

		PPConfig cfg;
		cfg.mode = PPMode::Full;
		cfg.expandTokens = true;
		cfg.followIncludes = false;

		for (const auto& dir : request.includeDirs)
			cfg.includeDirs.emplace_back(dir);

		for (const auto& dir : request.systemDirs)
			cfg.systemDirs.emplace_back(dir);

		Preprocessor pp(files, cfg);
		const PPResult result = pp.Run(id);

		if (request.includesOut)
		{
			for (const auto& include : result.includes)
			{
				if (include.first.value != id.value)
					continue;

				const std::filesystem::path included = files.Path(include.second);
				request.includesOut->push_back(included.generic_string());
			}
		}

		std::vector<ExpandedToken> stream;
		stream.reserve(result.tokens.size());

		for (const auto& entry : result.tokens)
		{
			if (entry.token.fileId != id.value)
				continue;
			if ((entry.token.flags & TokFromMacroExpansion) != 0)
				continue;
			stream.push_back(entry);
		}

		DeclOptions options;
		options.indexBodies = request.indexBodies;

		ParseDeclarations(id, stream, out, nullptr, options);
	}

	void CppFrontend::HighlightLine(std::u32string_view s, const HighlightState& in, HighlightState& out, std::vector<HighlightSpan>& spans) const
	{
		spans.clear();

		CppLineState st;
		if (!ReadHighlightState(in, kCppStateKind, st))
			st = CppLineState{};

		const int n = static_cast<int>(s.size());
		int i = 0;

		auto push = [&](int a, int b, HighlightRole role)
			{
				if (b > a)
					spans.push_back({ static_cast<uint32_t>(a), static_cast<uint32_t>(b - a), role });
			};

		if (st.mode == CppLineState::Mode::BlockComment) [[unlikely]]
		{
			int p = 0;
			while (p + 1 < n && !(s[(size_t)p] == U'*' && s[(size_t)p + 1] == U'/'))
				++p;

			if (p + 1 < n)
			{
				push(0, p + 2, HighlightRole::Comment);
				i = p + 2;
				st.mode = CppLineState::Mode::Normal;
			}
			else
			{
				push(0, n, HighlightRole::Comment);
				WriteHighlightState(out, kCppStateKind, st);
				return;
			}
		}
		else if (st.mode == CppLineState::Mode::RawString) [[unlikely]]
		{
			std::string closer;
			closer.reserve(static_cast<size_t>(st.delimLen) + 2);
			closer += ')';
			closer.append(st.Delim());
			closer += '"';

			const std::u32string cu(closer.begin(), closer.end());
			const std::size_t pos = s.find(std::u32string_view(cu));

			if (pos != std::u32string_view::npos)
			{
				push(0, static_cast<int>(pos + cu.size()), HighlightRole::String);
				i = static_cast<int>(pos + cu.size());
				st.mode = CppLineState::Mode::Normal;
				st.ClearDelim();
			}
			else
			{
				push(0, n, HighlightRole::String);
				WriteHighlightState(out, kCppStateKind, st);
				return;
			}
		}

		if (st.lineContinuation) [[unlikely]]
		{
			push(0, n, HighlightRole::Preprocessor);

			CppLineState next;
			int last = n - 1;
			while (last >= 0 && (s[(size_t)last] == U' ' || s[(size_t)last] == U'\t'))
				--last;

			if (last >= 0 && s[(size_t)last] == U'\\')
				next.lineContinuation = true;

			WriteHighlightState(out, kCppStateKind, next);
			return;
		}

		int firstNonSpace = 0;
		while (firstNonSpace < n && (s[(size_t)firstNonSpace] == U' ' || s[(size_t)firstNonSpace] == U'\t'))
			++firstNonSpace;

		bool continuation = false;

		while (i < n)
		{
			const char32_t c = s[(size_t)i];

			if (c == U'#' && i == firstNonSpace) [[unlikely]]
			{
				push(i, n, HighlightRole::Preprocessor);

				int last = n - 1;
				while (last >= 0 && (s[(size_t)last] == U' ' || s[(size_t)last] == U'\t'))
					--last;

				if (last >= 0 && s[(size_t)last] == U'\\')
					continuation = true;

				break;
			}

			if (c == U'/' && i + 1 < n && s[(size_t)i + 1] == U'/') [[unlikely]]
			{
				push(i, n, HighlightRole::Comment);
				break;
			}

			if (c == U'/' && i + 1 < n && s[(size_t)i + 1] == U'*') [[unlikely]]
			{
				int p = i + 2;
				while (p + 1 < n && !(s[(size_t)p] == U'*' && s[(size_t)p + 1] == U'/'))
					++p;

				if (p + 1 < n)
				{
					push(i, p + 2, HighlightRole::Comment);
					i = p + 2;
				}
				else
				{
					push(i, n, HighlightRole::Comment);
					st.mode = CppLineState::Mode::BlockComment;
					WriteHighlightState(out, kCppStateKind, st);
					return;
				}

				continue;
			}

			if (c == U'R' && i + 1 < n && s[(size_t)i + 1] == U'"'
				&& (i == 0 || !Lexer::IsIdentifierChar(s[(size_t)i - 1]))) [[unlikely]]
			{
				int p = i + 2;
				std::string delim;
				while (p < n && s[(size_t)p] != U'(' && delim.size() < CppLineState::kMaxDelim)
					delim += static_cast<char>(s[(size_t)p++]);

				if (p < n && s[(size_t)p] == U'(')
				{
					++p;

					const std::string closer = ")" + delim + "\"";
					const std::u32string cu(closer.begin(), closer.end());
					const std::size_t pos = s.find(std::u32string_view(cu), static_cast<size_t>(p));

					if (pos != std::u32string_view::npos)
					{
						push(i, static_cast<int>(pos + cu.size()), HighlightRole::String);
						i = static_cast<int>(pos + cu.size());
					}
					else
					{
						push(i, n, HighlightRole::String);
						st.mode = CppLineState::Mode::RawString;
						st.SetDelim(delim);
						WriteHighlightState(out, kCppStateKind, st);
						return;
					}

					continue;
				}
			}

			if (c == U'"' || c == U'\'')
			{
				const char32_t quote = c;
				int p = i + 1;

				while (p < n)
				{
					if (s[(size_t)p] == U'\\' && p + 1 < n)
					{
						p += 2;
						continue;
					}

					if (s[(size_t)p] == quote)
					{
						++p;
						break;
					}

					++p;
				}

				push(i, p, quote == U'"' ? HighlightRole::String : HighlightRole::Char);
				i = p;
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < n && IsDigit(s[(size_t)i + 1])))
			{
				int p = i;
				while (p < n && (Lexer::IsIdentifierChar(s[(size_t)p]) || s[(size_t)p] == U'.' || s[(size_t)p] == U'\''))
					++p;

				push(i, p, HighlightRole::Number);
				i = p;
				continue;
			}

			if (Lexer::IsIdentifierStart(c)) [[likely]]
			{
				int p = i;
				while (p < n && Lexer::IsIdentifierChar(s[(size_t)p]))
					++p;

				const std::u32string_view w = s.substr((size_t)i, (size_t)(p - i));

				HighlightRole role = HighlightRole::Identifier;
				if (IsControlKw(w))				role = HighlightRole::Control;
				else if (IsKeywordKw(w))		role = HighlightRole::Keyword;
				else if (IsTypeKw(w))			role = HighlightRole::Type;
				else if (IsMacroKw(w))			role = HighlightRole::Macro;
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

		CppLineState next;
		next.lineContinuation = continuation;
		WriteHighlightState(out, kCppStateKind, next);
	}
}