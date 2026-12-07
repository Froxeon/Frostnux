#include "fxpch.h"
#include "CodeEditor.h"
#include "TextBuffer.h"
#include "SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::rebuildFolds(Tab& t)
	{
		m_Folds.clear();

		const int lineCount = t.buffer.lineCount();
		std::vector<int> stack;

		for (int i = 0; i < lineCount; ++i)
		{
			auto line = t.buffer.line(i);
			const int len = static_cast<int>(line.size());
			for (int j = 0; j < len; ++j)
			{
				if (line[j] == U'/' && j + 1 < len && line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(j) + 1] == U'/') break;

				if (line[j] == U'{')
				{
					stack.push_back(i);
				}
				else if (line[j] == U'}')
				{
					if (!stack.empty())
					{
						const int start = stack.back();
						stack.pop_back();

						if (i > start)
						{
							FoldRegion r;
							r.startLine = start;
							r.endLine = i;
							m_Folds.push_back(r);
						}
					}
				}
			}
		}
	}

	void CodeEditor::toggleFoldAt(Tab& t, int line)
	{
		(void)t;
		for (auto& r : m_Folds)
		{
			if (r.startLine == line)
			{
				r.collapsed = !r.collapsed;
				return;
			}
		}
	}

	bool CodeEditor::isLineHidden(const Tab& t, int line) const
	{
		(void)t;
		for (const auto& r : m_Folds)
		{
			if (r.collapsed && line > r.startLine && line <= r.endLine)
				return true;
		}
		return false;
	}

	void CodeEditor::collectHiddenRanges(const Tab& t, std::vector<std::pair<int, int>>& out) const
	{
		out.clear();
		if (m_Folds.empty()) return;

		const int n = t.buffer.lineCount();
		for (const auto& r : m_Folds)
		{
			if (!r.collapsed) continue;
			const int s = r.startLine + 1;
			const int e = std::min(r.endLine, n - 1);
			if (e >= s) out.push_back({ s, e });
		}
		if (out.empty()) return;

		std::sort(out.begin(), out.end());

		size_t w = 0;
		for (size_t i = 1; i < out.size(); ++i)
		{
			if (out[i].first <= out[w].second + 1)
				out[w].second = std::max(out[w].second, out[i].second);
			else
				out[++w] = out[i];
		}
		out.resize(w + 1);
	}

	int CodeEditor::lineToVisualRow(const Tab& t, int line) const
	{
		const int n = t.buffer.lineCount();
		if (n <= 0) return 0;
		line = std::clamp(line, 0, n - 1);

		collectHiddenRanges(t, m_HiddenScratch);
		const auto& ranges = m_HiddenScratch;
		if (ranges.empty()) return line;

		int row = line;
		for (const auto& rg : ranges)
		{
			if (rg.first > line) break;
			row -= std::min(line, rg.second) - rg.first + 1;
		}
		return row;
	}

	int CodeEditor::visualRowToLine(const Tab& t, int row) const
	{
		const int n = t.buffer.lineCount();
		if (n <= 0) return 0;
		if (row <= 0) return 0;

		collectHiddenRanges(t, m_HiddenScratch);
		const auto& ranges = m_HiddenScratch;

		int line = row;
		for (const auto& rg : ranges)
		{
			if (line < rg.first) break;
			line += rg.second - rg.first + 1;
		}
		return std::min(line, n - 1);
	}

	int CodeEditor::visualRowCount(const Tab& t) const
	{
		const int n = t.buffer.lineCount();
		if (n <= 0) return 0;

		collectHiddenRanges(t, m_HiddenScratch);
		const auto& ranges = m_HiddenScratch;

		int hidden = 0;
		for (const auto& rg : ranges)
			hidden += rg.second - rg.first + 1;

		return n - hidden;
	}

}
