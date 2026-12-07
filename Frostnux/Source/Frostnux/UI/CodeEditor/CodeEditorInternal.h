#pragma once
#include "fxpch.h"
#include "CodeEditor.h"

namespace Frostnux {

	namespace detail {

		inline std::string normalizeDiagPath(const std::string& p)
		{
			std::error_code ec;
			auto abs = std::filesystem::weakly_canonical(std::filesystem::path(p), ec);
			if (ec) abs = std::filesystem::absolute(std::filesystem::path(p), ec);

			std::string s = abs.generic_string();
			for (auto& c : s)
			{
				if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			}
			return s;
		}

		inline int byteColumnToIndex(std::u32string_view line, int byteColumn)
		{
			if (byteColumn <= 1) return 0;

			int remaining = byteColumn - 1;
			int index = 0;

			for (char32_t c : line)
			{
				int bytes = 1;
				if (c >= 0x10000) bytes = 4;
				else if (c >= 0x800) bytes = 3;
				else if (c >= 0x80) bytes = 2;

				if (bytes > remaining) break;

				remaining -= bytes;
				++index;
			}
			return index;
		}

		inline char32_t toLowerUnicode(char32_t c)
		{
			if (c >= U'A' && c <= U'Z') return c + 32;
			if (c >= 0x00C0 && c <= 0x00DE && c != 0x00D7) return c + 0x20;
			if (c >= 0x0100 && c <= 0x017F && (c % 2 == 0)) return c + 1;
			if (c >= 0x0391 && c <= 0x03A9 && c != 0x03A2) return c + 0x20;
			if (c >= 0x0410 && c <= 0x042F) return c + 0x20;
			if (c >= 0x0400 && c <= 0x040F) return c + 0x50;
			if (c >= 0x0460 && c <= 0x04FF && (c % 2 == 0)) return c + 1;
			return c;
		}

		inline bool isWordBoundary(std::u32string_view line, int col, int len)
		{
			if (col > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(col) - 1]))
				return false;
			const int end = col + len;
			if (end < (int)line.size() && CompletionEngine::isIdentifierChar(line[end]))
				return false;
			return true;
		}

		inline int globMatchLen(std::u32string_view text, int start, int end, std::u32string_view pat, int pi, bool caseSensitive)
		{
			int ti = start;
			while (pi < (int)pat.size())
			{
				char32_t pc = pat[pi];

				if (pc == U'\\' && pi + 1 < (int)pat.size())
				{
					if (ti >= end) return -1;
					char32_t tc = text[ti], lit = pat[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(pi) + 1];
					if (!caseSensitive) { tc = toLowerUnicode(tc); lit = toLowerUnicode(lit); }
					if (tc != lit) return -1;
					++ti; pi += 2;
				}
				else if (pc == U'?')
				{
					if (ti >= end) return -1;
					++ti; ++pi;
				}
				else if (pc == U'*')
				{
					while (pi < (int)pat.size() && pat[pi] == U'*') ++pi;
					if (pi == (int)pat.size()) return end - start;

					for (int k = ti; k <= end; ++k)
					{
						int sub = globMatchLen(text, k, end, pat, pi, caseSensitive);
						if (sub >= 0) return (k - start) + sub;
					}
					return -1;
				}
				else
				{
					if (ti >= end) return -1;
					char32_t tc = text[ti];
					if (!caseSensitive) { tc = toLowerUnicode(tc); pc = toLowerUnicode(pc); }
					if (tc != pc) return -1;
					++ti; ++pi;
				}
			}
			return ti - start;
		}

		inline std::u32string applyIndent(std::u32string_view line, int delta)
		{
			if (delta > 0)
			{
				if (line.empty()) return {};
				std::u32string result;
				result.reserve(line.size() + 4);
				result += U"    ";
				result.append(line);
				return result;
			}
			else
			{
				int remove = 0;
				const int n = static_cast<int>(line.size());

				if (n >= 4 && line[0] == U' ' && line[1] == U' ' && line[2] == U' ' && line[3] == U' ')
				{
					remove = 4;
				}
				else if (n > 0 && line[0] == U'\t')
				{
					remove = 1;
				}
				else
				{
					while (remove < n && line[remove] == U' ') ++remove;
				}

				return std::u32string(line.substr(remove));
			}
		}
	}

}

