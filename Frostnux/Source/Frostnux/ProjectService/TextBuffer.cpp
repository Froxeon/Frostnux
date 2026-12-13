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
			++m_Revision;
			return;
		}

		Line& fromLine = m_lines[(size_t)from.line];
		Line& toLine = m_lines[(size_t)to.line];

		fromLine.resize((size_t)from.col);
		fromLine += toLine.substr((size_t)to.col);

		m_lines.erase(m_lines.begin() + from.line + 1, m_lines.begin() + to.line + 1);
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
			++m_Revision;
			return p;
		}
		if (p.line == 0) return p;
		int prevLen = (int)m_lines[(size_t)p.line - 1].size();
		m_lines[(size_t)p.line - 1] += m_lines[(size_t)p.line];
		m_lines.erase(m_lines.begin() + p.line);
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
			++m_Revision;
			return true;
		}
		if (p.line + 1 >= lineCount()) return false;
		l += m_lines[(size_t)p.line + 1];
		m_lines.erase(m_lines.begin() + p.line + 1);
		++m_Revision;
		return true;
	}

}
