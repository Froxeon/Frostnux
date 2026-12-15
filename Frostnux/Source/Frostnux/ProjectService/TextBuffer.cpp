#include "fxpch.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include <iterator>

namespace Frostnux {

	char32_t TextBuffer::at(Position p) const
	{
		if (p.line < 0 || p.line >= lineCount()) return 0;
		auto l = line(p.line);
		if (p.col < 0 || p.col >= (int)l.size()) return 0;
		return l[(size_t)p.col];
	}

	std::size_t TextBuffer::indexPrefix(int lines) const
	{
		std::size_t sum = 0;

		for (int i = lines; i > 0; i -= i & -i)
			sum += m_Bit[(std::size_t)i];

		return sum;
	}

	void TextBuffer::indexAdd(int line, std::ptrdiff_t delta)
	{
		const int lines = lineCount();

		for (int i = line + 1; i <= lines; i += i & -i)
			m_Bit[(std::size_t)i] = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(m_Bit[(std::size_t)i]) + delta);
	}

	void TextBuffer::rebuildIndex()
	{
		const int lines = lineCount();

		m_Bit.assign(static_cast<std::size_t>(lines) + 1, 0);

		for (int i = 1; i <= lines; ++i)
			m_Bit[(std::size_t)i] = m_lines[(std::size_t)(i - 1)].size() + 1;

		for (int i = 1; i <= lines; ++i)
		{
			const int j = i + (i & -i);

			if (j <= lines)
				m_Bit[(std::size_t)j] += m_Bit[(std::size_t)i];
		}
	}

	std::size_t TextBuffer::lineStart(int line) const
	{
		const int lines = lineCount();

		if (lines <= 0)
			return 0;

		return indexPrefix(std::clamp(line, 0, lines));
	}

	std::size_t TextBuffer::totalSize() const
	{
		const int lines = lineCount();

		if (lines <= 0)
			return 0;

		return indexPrefix(lines) - 1;
	}

	Position TextBuffer::positionOf(std::size_t offset) const
	{
		const int lines = lineCount();

		if (lines <= 0)
			return {};

		const std::size_t total = totalSize();

		if (offset >= total)
		{
			const int last = lines - 1;
			return { last, static_cast<int>(m_lines[(std::size_t)last].size()) };
		}

		std::size_t idx = 0;
		std::size_t acc = 0;
		std::size_t bit = 1;

		while ((bit << 1) <= static_cast<std::size_t>(lines))
			bit <<= 1;

		for (; bit != 0; bit >>= 1)
		{
			const std::size_t next = idx + bit;

			if (next <= static_cast<std::size_t>(lines) && acc + m_Bit[next] <= offset)
			{
				idx = next;
				acc += m_Bit[next];
			}
		}

		const int line = static_cast<int>(idx);
		const int width = static_cast<int>(m_lines[(std::size_t)line].size());
		const int col = static_cast<int>(offset - acc);

		return { line, std::min(col, width) };
	}

	Position TextBuffer::clamp(Position p) const
	{
		p.line = std::clamp(p.line, 0, lineCount() - 1);
		int len = (int)m_lines[(size_t)p.line].size();
		p.col = std::clamp(p.col, 0, len);
		return p;
	}

	Position TextBuffer::advance(Position p, std::u32string_view text) const
	{
		p = clamp(p);
		for (char32_t c : text)
		{
			if (c == U'\n') [[unlikely]] { p.line++; p.col = 0; }
			else { p.col++; }
		}
		return clamp(p);
	}

	std::u32string TextBuffer::getText(Position from, Position to) const
	{
		from = clamp(from); to = clamp(to);
		if (to < from) std::swap(from, to);

		if (from.line == to.line)
			return std::u32string(line(from.line).substr((size_t)from.col, (size_t)(to.col - from.col)));

		size_t est = line(from.line).size() - (size_t)from.col + (size_t)to.col + 1;
		for (int i = from.line + 1; i < to.line; ++i)
			est += m_lines[(size_t)i].size() + 1;

		std::u32string out;
		out.reserve(est);

		out.append(line(from.line).substr((size_t)from.col));
		out += U'\n';
		for (int i = from.line + 1; i < to.line; ++i)
		{
			out.append(line(i));
			out += U'\n';
		}
		out.append(line(to.line).substr(0, (size_t)to.col));
		return out;
	}

	void TextBuffer::insert(Position p, std::u32string_view text)
	{
		if (text.empty()) return;
		p = clamp(p);

		auto firstNl = text.find(U'\n');
		if (firstNl == std::u32string_view::npos) [[likely]]
		{
			m_lines[(size_t)p.line].insert((size_t)p.col, text);
			indexAdd(p.line, static_cast<std::ptrdiff_t>(text.size()));
			++m_Revision;
			return;
		}

		Line head = m_lines[(size_t)p.line].substr(0, (size_t)p.col);
		Line tail = m_lines[(size_t)p.line].substr((size_t)p.col);

		std::vector<Line> parts;
		size_t start = 0;
		while (true)
		{
			size_t nl = text.find(U'\n', start);
			if (nl == std::u32string_view::npos)
			{
				parts.emplace_back(std::u32string_view(text.substr(start)), &m_Pool);
				break;
			}
			parts.emplace_back(std::u32string_view(text.substr(start, nl - start)), &m_Pool);
			start = nl + 1;
		}

		m_lines[(size_t)p.line] = std::move(head);
		m_lines[(size_t)p.line] += std::move(parts.front());

		m_lines.insert(m_lines.begin() + p.line + 1,
			std::make_move_iterator(parts.begin() + 1),
			std::make_move_iterator(parts.end() - 1));

		parts.back() += std::move(tail);
		const int lastOffset = p.line + static_cast<int>(parts.size()) - 1;
		m_lines.insert(m_lines.begin() + lastOffset, std::move(parts.back()));
		rebuildIndex();
		++m_Revision;
	}

	void TextBuffer::erase(Position from, Position to)
	{
		from = clamp(from); to = clamp(to);
		if (to < from) std::swap(from, to);
		if (from == to) return;

		if (from.line == to.line) [[likely]]
		{
			m_lines[(size_t)from.line].erase((size_t)from.col, (size_t)(to.col - from.col));
			indexAdd(from.line, -static_cast<std::ptrdiff_t>(to.col - from.col));
			++m_Revision;
			return;
		}

		Line& fromLine = m_lines[(size_t)from.line];
		Line& toLine = m_lines[(size_t)to.line];

		fromLine.resize((size_t)from.col);
		fromLine += toLine.substr((size_t)to.col);

		m_lines.erase(m_lines.begin() + from.line + 1, m_lines.begin() + to.line + 1);
		rebuildIndex();
		++m_Revision;
	}

	void TextBuffer::setText(std::u32string_view text)
	{
		m_lines.clear();
		m_lines.reserve(static_cast<size_t>(std::count(text.begin(), text.end(), U'\n')) + 1);

		size_t start = 0;
		while (true)
		{
			const size_t nl = text.find(U'\n', start);
			if (nl == std::u32string_view::npos)
			{
				m_lines.emplace_back(std::u32string_view(text.substr(start)), &m_Pool);
				break;
			}

			m_lines.emplace_back(std::u32string_view(text.substr(start, nl - start)), &m_Pool);
			start = nl + 1;
		}

		rebuildIndex();
		++m_Revision;
	}

	Position TextBuffer::backspaceAt(Position p, int& outDeleted)
	{
		p = clamp(p);
		outDeleted = 0;
		if (p.col > 0) [[likely]]
		{
			p.col--;
			outDeleted = 1;
			m_lines[(size_t)p.line].erase((size_t)p.col, 1);
			indexAdd(p.line, -1);
			++m_Revision;
			return p;
		}
		if (p.line == 0) return p;
		int prevLen = (int)m_lines[(size_t)p.line - 1].size();
		m_lines[(size_t)p.line - 1] += m_lines[(size_t)p.line];
		m_lines.erase(m_lines.begin() + p.line);
		rebuildIndex();
		p.line--;
		p.col = prevLen;
		outDeleted = 1;
		++m_Revision;
		return p;
	}

	bool TextBuffer::deleteAt(Position p)
	{
		p = clamp(p);
		Line& l = m_lines[(size_t)p.line];
		if (p.col < (int)l.size())
		{
			l.erase((size_t)p.col, 1);
			indexAdd(p.line, -1);
			++m_Revision;
			return true;
		}
		if (p.line + 1 >= lineCount()) return false;
		l += m_lines[(size_t)p.line + 1];
		m_lines.erase(m_lines.begin() + p.line + 1);
		rebuildIndex();
		++m_Revision;
		return true;
	}

}
