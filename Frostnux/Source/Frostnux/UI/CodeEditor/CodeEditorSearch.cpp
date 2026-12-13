#include "fxpch.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::openSearch(bool replaceMode)
	{
		m_Search.active = true;
		m_Search.replaceMode = replaceMode;
		m_Search.focusedField = 0;

		Tab* t = activeTab();
		if (t && !t->selection.empty())
		{
			const Position s = t->selection.start();
			const Position e = t->selection.end();
			if (s.line == e.line && e.col > s.col)
			{
				m_Search.query = std::u32string(t->buffer.line(s.line).substr(s.col, e.col - s.col));
				m_Search.queryCursor = (int)m_Search.query.size();
			}
		}

		if (t) performSearch(*t);
	}

	void CodeEditor::closeSearch()
	{
		m_Search.active = false;
		m_Search.matches.clear();
		m_Search.currentMatch = -1;
	}

	void CodeEditor::performSearch(Tab& t)
	{
		m_Search.matches.clear();
		m_Search.currentMatch = -1;
		m_Search.pending = false;

		if (m_Search.query.empty()) return;

		constexpr size_t kMaxMatches = 20000;

		const bool cs = m_Search.caseSensitive;
		const bool ww = m_Search.wholeWord;

		std::u32string lowerQuery;
		lowerQuery.reserve(m_Search.query.size());
		for (char32_t qc : m_Search.query)
			lowerQuery.push_back(cs ? qc : toLowerUnicode(qc));

		if (m_Search.usePattern)
		{
			for (int i = 0; i < t.buffer.lineCount(); ++i)
			{
				auto line = t.buffer.line(i);
				const int lineLen = (int)line.size();
				for (int j = 0; j < lineLen; ++j)
				{
					int len = globMatchLen(line, j, lineLen, m_Search.query, 0, cs);
					if (len <= 0) continue;
					if (ww && !isWordBoundary(line, j, len)) continue;
					m_Search.matches.push_back({ i, j, len });
					if (m_Search.matches.size() >= kMaxMatches) break;
				}
				if (m_Search.matches.size() >= kMaxMatches) break;
			}
		}
		else
		{
			const int qlen = (int)m_Search.query.size();
			const char32_t first = lowerQuery[0];
			for (int i = 0; i < t.buffer.lineCount(); ++i)
			{
				auto line = t.buffer.line(i);
				const int lineLen = (int)line.size();
				if (lineLen < qlen) continue;

				for (int j = 0; j + qlen <= lineLen; ++j)
				{
					const char32_t tc0 = cs ? line[j] : toLowerUnicode(line[j]);
					if (tc0 != first) continue;

					bool ok = true;
					for (int k = 1; k < qlen; ++k)
					{
						char32_t tc = line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(j) + k];
						if (!cs) tc = toLowerUnicode(tc);
						if (tc != lowerQuery[k]) { ok = false; break; }
					}
					if (!ok) continue;
					if (ww && !isWordBoundary(line, j, qlen)) continue;
					m_Search.matches.push_back({ i, j, qlen });
					if (m_Search.matches.size() >= kMaxMatches) break;
				}
				if (m_Search.matches.size() >= kMaxMatches) break;
			}
		}

		if (!m_Search.matches.empty()) m_Search.currentMatch = 0;
	}

	void CodeEditor::gotoMatch(Tab& t, int idx)
	{
		if (idx < 0 || idx >= (int)m_Search.matches.size()) return;
		m_Search.currentMatch = idx;

		const auto& m = m_Search.matches[idx];
		Position from{ m.line, m.col };
		Position to{ m.line, m.col + m.len };
		t.selection.set(from, to);
		t.desiredCol = m.col;
		ensureCursorVisible(t);
	}

	void CodeEditor::gotoNextMatch(Tab& t)
	{
		if (m_Search.pending)
		{
			performSearch(t);
			if (!m_Search.matches.empty()) gotoMatch(t, 0);
			return;
		}

		if (m_Search.matches.empty()) return;
		const int n = (int)m_Search.matches.size();
		gotoMatch(t, (m_Search.currentMatch + 1) % n);
	}

	void CodeEditor::gotoPrevMatch(Tab& t)
	{
		if (m_Search.pending)
		{
			performSearch(t);
			if (!m_Search.matches.empty()) gotoMatch(t, (int)m_Search.matches.size() - 1);
			return;
		}

		if (m_Search.matches.empty()) return;
		const int n = (int)m_Search.matches.size();
		gotoMatch(t, (m_Search.currentMatch - 1 + n) % n);
	}

	void CodeEditor::replaceCurrentMatch(Tab& t)
	{
		if (m_Search.pending) performSearch(t);
		if (m_Search.currentMatch < 0) return;
		if (m_Search.currentMatch >= (int)m_Search.matches.size()) return;

		const auto& m = m_Search.matches[m_Search.currentMatch];
		Position from { m.line, m.col };
		Position to { m.line, m.col + m.len };
		applyEdit(t, from, to, m_Search.replaceText);

		performSearch(t);

		if (m_Search.currentMatch < (int)m_Search.matches.size() - 1)
		{
			m_Search.currentMatch++;
			gotoMatch(t, m_Search.currentMatch);
		}
	}

	void CodeEditor::replaceAllMatches(Tab& t)
	{
		if (m_Search.pending) performSearch(t);
		if (m_Search.matches.empty()) return;

		for (int i = (int)m_Search.matches.size() - 1; i >= 0; --i)
		{
			const auto& m = m_Search.matches[i];
			Position from { m.line, m.col };
			Position to { m.line, m.col + m.len };
			applyEdit(t, from, to, m_Search.replaceText);
		}

		performSearch(t);
	}

	void CodeEditor::searchInputChar(char32_t c)
	{
		if (m_Search.focusedField == 0)
		{
			m_Search.query.insert(m_Search.query.begin() + m_Search.queryCursor, c);
			m_Search.queryCursor++;
		}
		else
		{
			m_Search.replaceText.insert(m_Search.replaceText.begin() + m_Search.replaceCursor, c);
			m_Search.replaceCursor++;
		}

		m_Search.pending = true;
		m_Search.pendingAt = m_CurrentTime;
	}

	void CodeEditor::searchInputBackspace()
	{
		if (m_Search.focusedField == 0)
		{
			if (m_Search.queryCursor <= 0) return;
			m_Search.query.erase(m_Search.query.begin() + m_Search.queryCursor - 1);
			m_Search.queryCursor--;
		}
		else
		{
			if (m_Search.replaceCursor <= 0) return;
			m_Search.replaceText.erase(m_Search.replaceText.begin() + m_Search.replaceCursor - 1);
			m_Search.replaceCursor--;
		}
		m_Search.pending = true;
		m_Search.pendingAt = m_CurrentTime;
	}

	void CodeEditor::searchInputDelete()
	{
		if (m_Search.focusedField == 0)
		{
			if (m_Search.queryCursor >= (int)m_Search.query.size()) return;
			m_Search.query.erase(m_Search.query.begin() + m_Search.queryCursor);
		}
		else
		{
			if (m_Search.replaceCursor >= (int)m_Search.replaceText.size()) return;
			m_Search.replaceText.erase(m_Search.replaceText.begin() + m_Search.replaceCursor);
		}
		m_Search.pending = true;
		m_Search.pendingAt = m_CurrentTime;
	}

	void CodeEditor::searchInputMoveLeft()
	{
		if (m_Search.focusedField == 0)
		{
			if (m_Search.queryCursor > 0) m_Search.queryCursor--;
		}
		else
		{
			if (m_Search.replaceCursor > 0) m_Search.replaceCursor--;
		}
	}

	void CodeEditor::searchInputMoveRight()
	{
		if (m_Search.focusedField == 0)
		{
			if (m_Search.queryCursor < (int)m_Search.query.size()) m_Search.queryCursor++;
		}
		else
		{
			if (m_Search.replaceCursor < (int)m_Search.replaceText.size()) m_Search.replaceCursor++;
		}
	}

	bool CodeEditor::handleSearchClick(float x, float y)
	{
		if (!m_Search.active) return false;

		const bool inPanel = x >= m_Search.panelX && x <= m_Search.panelX + m_Search.panelW && y >= m_Search.panelY && y <= m_Search.panelY + m_Search.panelH;

		if (!inPanel)
		{
			closeSearch();
			return false;
		}

		Tab* t = activeTab();
		if (!t) return true;

		if (x >= m_Search.queryBoxX && x <= m_Search.queryBoxX + m_Search.queryBoxW && y >= m_Search.queryBoxY && y <= m_Search.queryBoxY + m_Search.queryBoxH)
		{
			m_Search.focusedField = 0;
			return true;
		}

		if (m_Search.replaceMode && x >= m_Search.replaceBoxX && x <= m_Search.replaceBoxX + m_Search.replaceBoxW && y >= m_Search.replaceBoxY && y <= m_Search.replaceBoxY + m_Search.replaceBoxH)
		{
			m_Search.focusedField = 1;
			return true;
		}

		if (x >= m_Search.closeBtnX && x <= m_Search.closeBtnX + m_Search.closeBtnSize && y >= m_Search.closeBtnY && y <= m_Search.closeBtnY + m_Search.closeBtnSize)
		{
			closeSearch();
			return true;
		}

		if (y >= m_Search.btnY && y <= m_Search.btnY + m_Search.btnSize)
		{
			if (x >= m_Search.nextBtnX && x <= m_Search.nextBtnX + m_Search.btnSize)
			{
				gotoNextMatch(*t); return true;
			}
			if (x >= m_Search.prevBtnX && x <= m_Search.prevBtnX + m_Search.btnSize)
			{
				gotoPrevMatch(*t); return true;
			}
			if (x >= m_Search.caseBtnX && x <= m_Search.caseBtnX + m_Search.btnSize)
			{
				m_Search.caseSensitive = !m_Search.caseSensitive;
				performSearch(*t);
				return true;
			}
		}

		if (m_Search.replaceMode && y >= m_Search.replaceBoxY && y <= m_Search.replaceBoxY + m_Search.replaceBoxH)
		{
			const float repW = 60.0f;
			if (x >= m_Search.replaceAllBtnX && x <= m_Search.replaceAllBtnX + repW)
			{
				replaceAllMatches(*t); return true;
			}
			if (x >= m_Search.replaceBtnX && x <= m_Search.replaceBtnX + repW)
			{
				replaceCurrentMatch(*t); return true;
			}
		}

		return true;
	}

}
