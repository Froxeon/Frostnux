#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <compare>
#include <memory_resource>

namespace Frostnux {

	struct Position
	{
		int line = 0;
		int col = 0;
		auto operator<=>(const Position&) const = default;
	};

	struct Color
	{
		float r = 1, g = 1, b = 1, a = 1;
	};

	inline constexpr std::size_t kUtf8BomLength = 3;

	[[nodiscard]] inline bool has_utf8_bom(std::string_view s)
	{
		if (s.size() < kUtf8BomLength) return false;

		const auto byteAt = [s](std::size_t i) { return static_cast<unsigned char>(s[i]); };

		return byteAt(0) == 0xEF && byteAt(1) == 0xBB && byteAt(2) == 0xBF;
	}

	struct Rect
	{
		float x = 0, y = 0, w = 0, h = 0;
		[[nodiscard]] bool contains(float px, float py) const noexcept
		{
			return px >= x && px <= x + w && py >= y && py <= y + h;
		}
	};

	[[nodiscard]] inline std::u32string utf8_to_u32(std::string_view s)
	{
		std::u32string out;
		out.reserve(s.size());
		size_t i = 0;
		while (i < s.size())
		{
			uint8_t c = (uint8_t)s[i];
			uint32_t cp = 0;
			int extra = 0;
			if ((c & 0x80) == 0x00) { cp = c;        extra = 0; }
			else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
			else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
			else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
			else { ++i; continue; }
			++i;

			for (int k = 0; k < extra && i < s.size(); ++k, ++i)
			{
				uint8_t cc = (uint8_t)s[i];
				if ((cc & 0xC0) != 0x80) break;
				cp = (cp << 6) | (cc & 0x3F);
			}
			out.push_back((char32_t)cp);
		}
		return out;
	}

	[[nodiscard]] inline std::string u32_to_utf8(std::u32string_view s)
	{
		std::string out;
		out.reserve(s.size() * 4);
		for (char32_t cp : s)
		{
			uint32_t c = (uint32_t)cp;
			if (c < 0x80) out += (char)c;
			else if (c < 0x800)
			{
				out += (char)(0xC0 | (c >> 6));
				out += (char)(0x80 | (c & 0x3F));
			}
			else if (c < 0x10000)
			{
				out += (char)(0xE0 | (c >> 12));
				out += (char)(0x80 | ((c >> 6) & 0x3F));
				out += (char)(0x80 | (c & 0x3F));
			}
			else
			{
				out += (char)(0xF0 | (c >> 18));
				out += (char)(0x80 | ((c >> 12) & 0x3F));
				out += (char)(0x80 | ((c >> 6) & 0x3F));
				out += (char)(0x80 | (c & 0x3F));
			}
		}
		return out;
	}
	
	[[nodiscard]] inline bool is_valid_utf8(std::string_view s) noexcept
	{
		size_t i = 0;
		while (i < s.size())
		{
			const uint8_t c = (uint8_t)s[i];
			if ((c & 0x80) == 0x00) { ++i; continue; }

			int extra = 0;
			if ((c & 0xE0) == 0xC0) extra = 1;
			else if ((c & 0xF0) == 0xE0) extra = 2;
			else if ((c & 0xF8) == 0xF0) extra = 3;
			else return false;

			if (i + static_cast<size_t>(extra) >= s.size()) return false;

			for (int k = 1; k <= extra; ++k)
				if (((uint8_t)s[i + k] & 0xC0) != 0x80) return false;

			i += static_cast<size_t>(extra) + 1;
		}
		return true;
	}

	[[nodiscard]] inline std::u32string bytes_to_u32(std::string_view s)
	{
		std::u32string out;
		out.reserve(s.size());
		for (char ch : s)
			out.push_back((char32_t)(uint8_t)ch);
		return out;
	}

	[[nodiscard]] inline std::string u32_to_bytes(std::u32string_view s)
	{
		std::string out;
		out.reserve(s.size());
		for (char32_t cp : s)
			out += (cp <= 0xFF) ? (char)(uint8_t)cp : '?';
		return out;
	}

	[[nodiscard]] inline bool isWordChar(char32_t c) noexcept
	{
		return (c >= U'a' && c <= U'z')
			|| (c >= U'A' && c <= U'Z')
			|| (c >= U'0' && c <= U'9')
			|| c == U'_'
			|| c > 127;
	}

	using Line = std::pmr::u32string;

	class TextBuffer
	{
	public:
		TextBuffer() { m_lines.emplace_back(&m_Pool); rebuildIndex(); }

		[[nodiscard]] int					lineCount() const noexcept { return (int)m_lines.size(); }
		[[nodiscard]] std::u32string_view	line(int i) const noexcept { return m_lines[i]; }
		[[nodiscard]] uint64_t				revision() const noexcept { return m_Revision; }

		[[nodiscard]] std::size_t	lineStart(int line) const;
		[[nodiscard]] std::size_t	totalSize() const;
		[[nodiscard]] Position		positionOf(std::size_t offset) const;

		[[nodiscard]] char32_t		 at(Position p) const;
		[[nodiscard]] Position		 clamp(Position p) const;
		[[nodiscard]] Position		 advance(Position p, std::u32string_view text) const;
		[[nodiscard]] std::u32string getText(Position from, Position to) const;

		void insert(Position p, std::u32string_view text);
		void erase(Position from, Position to);
		void setText(std::u32string_view text);

		Position backspaceAt(Position p, int& outDeleted);
		bool	 deleteAt(Position p);

	private:
		[[nodiscard]] std::size_t indexPrefix(int lines) const;
		void					  indexAdd(int line, std::ptrdiff_t delta);
		void					  rebuildIndex();

		std::pmr::unsynchronized_pool_resource m_Pool;
		std::vector<Line> m_lines;
		std::vector<std::size_t> m_Bit;
		uint64_t m_Revision = 0;
	};

	[[nodiscard]] inline std::u32string textOf(const TextBuffer& buffer)
	{
		const int lines = buffer.lineCount();

		if (lines <= 0)
			return {};

		std::u32string out;
		out.reserve(buffer.totalSize());

		for (int i = 0; i < lines; ++i)
		{
			out.append(buffer.line(i));

			if (i + 1 < lines)
				out.push_back(U'\n');
		}

		return out;
	}

	[[nodiscard]] inline std::size_t offsetOf(const TextBuffer& buffer, Position p)
	{
		const int lines = buffer.lineCount();

		if (lines <= 0)
			return 0;

		const int line = std::clamp(p.line, 0, lines - 1);

		const int width = static_cast<int>(buffer.line(line).size());
		const std::size_t col = static_cast<std::size_t>(std::clamp(p.col, 0, width));

		return buffer.lineStart(line) + col;
	}

}
