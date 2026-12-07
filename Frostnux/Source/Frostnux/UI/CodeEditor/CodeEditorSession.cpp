#include "fxpch.h"
#include "CodeEditor.h"

#include <algorithm>

namespace Frostnux {

	std::vector<EditorFileState> CodeEditor::CaptureFileStates() const
	{
		std::vector<EditorFileState> out;
		out.reserve(m_Tabs.size());

		for (const auto& tp : m_Tabs)
		{
			if (tp->path.empty())
				continue;

			const Position active = tp->selection.active();
			const Position anchor = tp->selection.anchor();

			EditorFileState s;
			s.path = tp->path;
			s.line = active.line;
			s.col = active.col;
			s.anchorLine = anchor.line;
			s.anchorCol = anchor.col;
			s.desiredCol = tp->desiredCol;
			s.scrollX = tp->scrollX;
			s.scrollY = tp->scrollY;
			out.push_back(std::move(s));
		}

		return out;
	}

	void CodeEditor::ApplyFileStates(const std::vector<EditorFileState>& states)
	{
		for (const auto& s : states)
		{
			Tab* tab = nullptr;
			for (auto& tp : m_Tabs)
			{
				if (tp->path == s.path)
				{
					tab = tp.get();
					break;
				}
			}

			if (!tab)
				continue;

			const int lastLine = std::max(0, tab->buffer.lineCount() - 1);

			Position active{ std::clamp(s.line, 0, lastLine), 0 };
			active.col = std::clamp(s.col, 0, static_cast<int>(tab->buffer.line(active.line).size()));

			Position anchor{ std::clamp(s.anchorLine, 0, lastLine), 0 };
			anchor.col = std::clamp(s.anchorCol, 0, static_cast<int>(tab->buffer.line(anchor.line).size()));

			tab->selection.set(anchor, active);
			tab->desiredCol = s.desiredCol;
			tab->scrollX = std::max(0.0, s.scrollX);
			tab->scrollY = std::max(0.0, s.scrollY);
			tab->longestDirty = true;

			syncBars(*tab);
		}
	}

}