#include "fxpch.h"
#include "CodeEditor.h"
#include "TextBuffer.h"
#include "SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::selectWordAt(Tab& t, Position p)
	{
		auto line = t.buffer.line(p.line);
		if (line.empty()) return;

		int s = std::clamp(p.col, 0, static_cast<int>(line.size()));
		int e = s;
		while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(s) - 1])) --s;
		while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;

		if (s == e)
		{
			if (s < static_cast<int>(line.size()))
				t.selection.set(Position { p.line, s }, Position { p.line, s + 1 });
			return;
		}

		t.selection.set(Position { p.line, s }, Position { p.line, e });
		t.desiredCol = e;
	}

	void CodeEditor::selectLineAt(Tab& t, Position p)
	{
		if (p.line < 0 || p.line >= t.buffer.lineCount()) return;
		const int len = static_cast<int>(t.buffer.line(p.line).size());
		t.selection.set(Position{ p.line, 0 }, Position{ p.line, len });
		t.desiredCol = len;
	}

	Position CodeEditor::findNextOccurrence(Tab& t, std::u32string_view word, Position after) const
	{
		const int lineCount = t.buffer.lineCount();
		for (int i = after.line; i < lineCount; ++i)
		{
			auto line = t.buffer.line(i);
			const int len = static_cast<int>(line.size());
			const int startCol = (i == after.line) ? after.col : 0;

			int pos = 0;
			while (pos < len)
			{
				if (!CompletionEngine::isIdentifierChar(line[pos])) { ++pos; continue; }
				const int s = pos;
				while (pos < len && CompletionEngine::isIdentifierChar(line[pos])) ++pos;

				if (s >= startCol && static_cast<int>(word.size()) == pos - s && std::u32string_view(line).substr(s, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(pos) - s) == word)
				{
					return Position { i, s };
				}
			}
		}
		return Position { -1, -1 };
	}

	void CodeEditor::selectNextOccurrence(Tab& t)
	{
		if (t.selection.empty())
		{
			selectWordAt(t, t.selection.active());
			return;
		}

		const std::u32string word = t.buffer.getText(t.selection.start(), t.selection.end());

		if (word.empty() || word.find(U'\n') != std::u32string::npos || word.size() > 64)
			return;

		const Position found = findNextOccurrence(t, word, t.selection.end());
		if (found.line < 0) return;

		const Position end = t.buffer.advance(found, word);
		t.selection.set(found, end);
		t.desiredCol = end.col;
		ensureCursorVisible(t);
	}

	void CodeEditor::jumpToPosition(Tab& t, Position target, bool recordHistory)
	{
		target = t.buffer.clamp(target);
		if (recordHistory) m_Nav.push(captureNavLocation());

		t.selection.clear(target);
		t.desiredCol = target.col;
		ensureCursorVisible(t);

		if (recordHistory) m_Nav.push(captureNavLocation());
	}

	void CodeEditor::openInputPopup(InputPopupMode mode)
	{
		m_InputPopup.mode = mode;
		m_InputPopup.text.clear();
		m_InputPopup.caret = 0;
		m_InputPopup.selected = 0;
		m_InputPopup.matches.clear();

		const float popupW = 500.0f;
		m_InputPopup.w = popupW;
		m_InputPopup.x = m_vpX + (m_vpW - popupW) * 0.5f;
		m_InputPopup.y = m_vpY + 80.0f;

		refreshInputPopupMatches();
	}

	void CodeEditor::closeInputPopup()
	{
		m_InputPopup.mode = InputPopupMode::None;
		m_InputPopup.text.clear();
		m_InputPopup.matches.clear();
	}

	void CodeEditor::refreshInputPopupMatches()
	{
		Tab* t = activeTab();
		if (!t) return;
		m_InputPopup.matches.clear();
		m_InputPopup.selected = 0;

		if (m_InputPopup.mode != InputPopupMode::GoToSymbol) return;

		const auto& prefix = m_InputPopup.text;

		t->symbols.forEachSymbol([&](const Symbol& s)
			{
				if (m_InputPopup.matches.size() >= 64) return;

				bool match = prefix.empty()
					|| (s.name.size() >= prefix.size() && s.name.substr(0, prefix.size()) == prefix);
				if (!match) return;

				m_InputPopup.matches.push_back({
					s.name,
					std::u32string(t->symbols.typeNameOf(s)),
					s.kind,
					s.line,
					s.col
					});
			});
	}

	void CodeEditor::acceptInputPopup()
	{
		Tab* t = activeTab();
		if (!t) { closeInputPopup(); return; }

		if (m_InputPopup.mode == InputPopupMode::GoToLine)
		{
			int lineNum = 0;
			for (char32_t c : m_InputPopup.text)
			{
				if (c < U'0' || c > U'9') continue;
				lineNum = lineNum * 10 + (c - U'0');
			}
			if (lineNum < 1) { closeInputPopup(); return; }
			lineNum = std::min(lineNum - 1, t->buffer.lineCount() - 1);

			closeInputPopup();
			jumpToPosition(*t, Position { lineNum, 0 }, true);
			return;
		}

		if (m_InputPopup.mode == InputPopupMode::GoToSymbol)
		{
			if (m_InputPopup.matches.empty()) { closeInputPopup(); return; }
			const int idx = std::clamp(m_InputPopup.selected, 0,
				static_cast<int>(m_InputPopup.matches.size()) - 1);
			const auto& m = m_InputPopup.matches[idx];
			Position target{ m.line, m.col };

			closeInputPopup();
			jumpToPosition(*t, target, true);
		}
	}

	void CodeEditor::openRefPanel()
	{
		Tab* t = activeTab();
		if (!t) return;

		const Position pos = t->selection.active();
		auto line = t->buffer.line(pos.line);
		if (line.empty()) return;

		int s = std::clamp(pos.col, 0, static_cast<int>(line.size()));
		int e = s;
		while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(s) - 1])) --s;
		while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;
		if (s == e || e - s < 2) return;

		m_RefPanel.word.assign(line.substr(s, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(e) - s));
		m_RefPanel.items.clear();
		m_RefPanel.selected = 0;
		m_RefPanel.active = true;

		const int lineCount = t->buffer.lineCount();
		for (int i = 0; i < lineCount; ++i)
		{
			auto l = t->buffer.line(i);
			const int len = static_cast<int>(l.size());
			int j = 0;
			while (j < len)
			{
				if (!CompletionEngine::isIdentifierChar(l[j])) { ++j; continue; }
				const int a = j;
				while (j < len && CompletionEngine::isIdentifierChar(l[j])) ++j;

				if (static_cast<int>(m_RefPanel.word.size()) == j - a && std::u32string_view(l).substr(a, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(j) - a) == m_RefPanel.word)
				{
					RefPanelItem it;
					it.line = i;
					it.colStart = a;
					it.colEnd = j;

					it.preview = std::u32string(l);
					m_RefPanel.items.push_back(std::move(it));
				}
			}
		}
	}

	void CodeEditor::jumpToRefItem(int idx)
	{
		Tab* t = activeTab();
		if (!t) return;
		if (idx < 0 || idx >= static_cast<int>(m_RefPanel.items.size())) return;

		const auto& it = m_RefPanel.items[idx];
		jumpToPosition(*t, Position { it.line, it.colStart }, true);
	}

}
