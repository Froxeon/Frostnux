#include "fxpch.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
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

	void CodeEditor::ensureFoldMap(const Tab& t) const
	{
		uint64_t signature = 1469598103934665603ull;
		const auto mix = [&signature](uint64_t v)
			{
				signature ^= v;
				signature *= 1099511628211ull;
			};

		const int n = t.buffer.lineCount();
		mix(t.buffer.revision());
		mix(static_cast<uint64_t>(n));
		for (const auto& f : m_Folds)
		{
			mix(static_cast<uint64_t>(f.startLine));
			mix(static_cast<uint64_t>(f.endLine));
			mix(f.collapsed ? 1ull : 0ull);
		}

		if (m_FoldMapValid && signature == m_FoldMapSignature)
			return;

		m_FoldMapSignature = signature;
		m_FoldMapValid = true;

		m_RowToLine.clear();
		m_LineToRow.assign(n > 0 ? static_cast<size_t>(n) : size_t(0), 0);
		if (n <= 0) return;

		std::vector<std::pair<int, int>> ranges;
		collectHiddenRanges(t, ranges);

		m_RowToLine.reserve(static_cast<size_t>(n));
		size_t r = 0;
		int row = 0;
		for (int line = 0; line < n; ++line)
		{
			while (r < ranges.size() && line > ranges[r].second) ++r;

			if (r < ranges.size() && line >= ranges[r].first && line <= ranges[r].second)
			{
				m_LineToRow[static_cast<size_t>(line)] = (row > 0) ? row - 1 : 0;
				continue;
			}

			m_LineToRow[static_cast<size_t>(line)] = row;
			m_RowToLine.push_back(line);
			++row;
		}
	}

	int CodeEditor::lineToVisualRow(const Tab& t, int line) const
	{
		ensureFoldMap(t);
		if (m_LineToRow.empty()) return 0;

		const int idx = std::clamp(line, 0, static_cast<int>(m_LineToRow.size()) - 1);
		return m_LineToRow[static_cast<size_t>(idx)];
	}

	int CodeEditor::visualRowToLine(const Tab& t, int row) const
	{
		ensureFoldMap(t);
		if (m_RowToLine.empty()) return 0;

		const int idx = std::clamp(row, 0, static_cast<int>(m_RowToLine.size()) - 1);
		return m_RowToLine[static_cast<size_t>(idx)];
	}

	int CodeEditor::visualRowCount(const Tab& t) const
	{
		ensureFoldMap(t);
		return static_cast<int>(m_RowToLine.size());
	}

}
