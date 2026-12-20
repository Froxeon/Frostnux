#include "fxpch.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include "Frostnux/Language/FileTable.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	namespace
	{
		std::u32string_view SliceAt(std::u32string_view line, int begin, int end)
		{
			const auto from = static_cast<std::u32string_view::size_type>(begin);
			const auto count = static_cast<std::u32string_view::size_type>(end - begin);

			return line.substr(from, count);
		}

		int WalkToIdentifierStart(std::u32string_view line, int from)
		{
			int s = from;
			while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::size_t>(s) - 1]))
				--s;

			return s;
		}
	}

	void CodeEditor::selectWordAt(Tab& t, Position p)
	{
		auto line = t.buffer.line(p.line);
		if (line.empty()) return;

		int s = std::clamp(p.col, 0, static_cast<int>(line.size()));
		int e = s;
		s = WalkToIdentifierStart(line, s);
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

				const bool sameLength = static_cast<int>(word.size()) == pos - s;
				if (s >= startCol && sameLength && SliceAt(line, s, pos) == word)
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

		if (mode == InputPopupMode::Rename)
		{
			Tab* t = activeTab();

			if (t)
			{
				const Position pos = t->selection.active();
				auto line = t->buffer.line(pos.line);
				int s = std::clamp(pos.col, 0, static_cast<int>(line.size()));
				int e = s;

				while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::string::size_type>(s) - 1])) --s;
				while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;

				if (s < e)
				{
					m_InputPopup.text.assign(line.substr(s, static_cast<std::string::size_type>(e) - s));
					m_InputPopup.caret = static_cast<int>(m_InputPopup.text.size());
					m_RefPanel.word = m_InputPopup.text;
				}
			}
		}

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
			return;
		}

		if (m_InputPopup.mode == InputPopupMode::Rename)
		{
			const std::u32string name = m_InputPopup.text;
			closeInputPopup();
			performRename(name);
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
		s = WalkToIdentifierStart(line, s);
		while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;
		if (s == e || e - s < 2) return;

		m_RefPanel.word.assign(SliceAt(line, s, e));
		m_RefPanel.items.clear();
		m_RefPanel.selected = 0;
		m_RefPanel.active = true;

		if (m_ProjectIndex && !t->path.empty())
		{
			for (auto& tab : m_Tabs)
			{
				if (!tab->path.empty())
					m_ProjectIndex->IndexFileBodies(tab->path, textOf(tab->buffer));
			}

			const auto hits = m_ProjectIndex->FindReferences(m_RefPanel.word, t->path);

			if (!hits.empty())
			{
				std::map<std::string, std::vector<std::u32string>> cache;

				for (const auto& h : hits)
				{
					if (m_RefPanel.items.size() >= 500)
						break;

					RefPanelItem it;
					it.path = h.path;
					it.line = static_cast<int>(h.line);
					it.colStart = static_cast<int>(h.column);
					it.colEnd = it.colStart + static_cast<int>(h.length);

					if (h.path == cachedNormPath(t->path))
					{
						const int clampLine = std::clamp(it.line, 0, t->buffer.lineCount() - 1);
						it.preview = std::u32string(t->buffer.line(clampLine));
					}
					else
					{
						auto cit = cache.find(h.path);

						if (cit == cache.end())
						{
							std::u32string text;
							std::string error;
							std::vector<std::u32string> lines;

							if (Language::LoadFileText(h.path, text, error))
							{
								std::size_t begin = 0;

								while (begin <= text.size())
								{
									const std::size_t nl = text.find(U'\n', begin);

									if (nl == std::u32string::npos)
									{
										lines.push_back(text.substr(begin));
										break;
									}

									lines.push_back(text.substr(begin, nl - begin));
									begin = nl + 1;
								}
							}

							cit = cache.emplace(h.path, std::move(lines)).first;
						}

						if (it.line >= 0 && it.line < static_cast<int>(cit->second.size()))
							it.preview = cit->second[static_cast<std::size_t>(it.line)];
					}

					m_RefPanel.items.push_back(std::move(it));
				}

				if (!m_RefPanel.items.empty())
					return;
			}
		}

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

				const bool sameLength = static_cast<int>(m_RefPanel.word.size()) == j - a;
				if (sameLength && SliceAt(l, a, j) == m_RefPanel.word)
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

		if (!it.path.empty() && it.path != cachedNormPath(t->path))
		{
			gotoFileLocation(it.path, it.line, it.colStart);
			return;
		}

		jumpToPosition(*t, Position { it.line, it.colStart }, true);
	}

	void CodeEditor::performRename(std::u32string_view newName)
	{
		Tab* t = activeTab();
		if (!t || newName.empty()) return;
		if (!m_ProjectIndex || t->path.empty()) return;

		const std::u32string old = m_RefPanel.word;
		if (old.empty() || old == newName) return;

		for (auto& tab : m_Tabs)
		{
			if (!tab->path.empty())
				m_ProjectIndex->IndexFileBodies(tab->path, textOf(tab->buffer));
		}

		const auto hits = m_ProjectIndex->FindReferences(old, t->path);
		if (hits.empty()) return;

		std::map<std::string, std::vector<Semantic::ReferenceHit>> byFile;

		for (const auto& h : hits)
			byFile[h.path].push_back(h);

		for (auto& entry : byFile)
		{
			Tab* open = nullptr;

			for (auto& tab : m_Tabs)
			{
				if (!tab->path.empty() && cachedNormPath(tab->path) == entry.first)
				{
					open = tab.get();
					break;
				}
			}

			if (open)
			{
				const std::u32string text = textOf(open->buffer);
				open->buffer.setText(Semantic::ApplyRename(text, entry.second, newName));
				open->dirty = true;
				open->invalidateHighlight();
				open->markSymbolsDirty(m_CurrentTime);
				continue;
			}

			std::u32string text;
			std::string error;

			if (!Language::LoadFileText(entry.first, text, error))
				continue;

			const std::u32string out = Semantic::ApplyRename(text, entry.second, newName);
			const std::string bytes = u32_to_utf8(out);
			std::ofstream file(std::filesystem::path(entry.first), std::ios::binary | std::ios::trunc);

			if (!file)
				continue;

			file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
			file.close();

			m_ProjectIndex->IndexFile(entry.first);
		}

		m_ProjectIndex->IndexFileBodies(t->path, textOf(t->buffer));
		openRefPanel();
	}

}
