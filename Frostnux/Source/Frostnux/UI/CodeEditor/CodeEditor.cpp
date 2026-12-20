#include "fxpch.h"
#include "Frostnux/Managers/Theme.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "../uiTools/uiMessageBox.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	Tab& CodeEditor::addTab(const std::string& path)
	{
		auto t = std::make_unique<Tab>();
		if (!path.empty())
		{
			t->path = path;
			const size_t slash = path.find_last_of("/\\");
			const std::string base = (slash == std::string::npos) ? path : path.substr(slash + 1);
			t->title = utf8_to_u32(base);
		}
		Tab& ref = *t;
		m_Tabs.push_back(std::move(t));
		m_Active = static_cast<int>(m_Tabs.size()) - 1;
		ref.invalidateHighlight();
		rebuildFolds(ref);
		if (m_OnTabListChanged) m_OnTabListChanged();
		return ref;
	}

	Tab& CodeEditor::newFile(const std::string& title)
	{
		auto t = std::make_unique<Tab>();
		t->title = utf8_to_u32(title);

		Tab& ref = *t;
		m_Tabs.push_back(std::move(t));
		m_Active = static_cast<int>(m_Tabs.size()) - 1;
		ref.invalidateHighlight();
		if (m_OnTabListChanged) m_OnTabListChanged();
		return ref;
	}

	Tab* CodeEditor::openFile(const std::string& path)
	{
		std::error_code canonEc;
		const std::filesystem::path canonicalPath = std::filesystem::weakly_canonical(std::filesystem::path(path), canonEc);
		const std::string key = canonEc ? path : canonicalPath.string();

		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			if (m_Tabs[i]->path.empty()) continue;

			std::error_code tabEc;
			const std::filesystem::path tabPath = std::filesystem::weakly_canonical(std::filesystem::path(m_Tabs[i]->path), tabEc);
			const std::string tabKey = tabEc ? m_Tabs[i]->path : tabPath.string();

			if (tabKey == key)
			{
				m_Active = i;
				return m_Tabs[i].get();
			}
		}

		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file) return nullptr;

		const std::streamsize size = file.tellg();
		if (size < 0) return nullptr;
		file.seekg(0, std::ios::beg);

		std::string content(static_cast<size_t>(size), '\0');
		if (size > 0 && !file.read(content.data(), size))
			return nullptr;

		bool hasBom = false;
		if (has_utf8_bom(content))
		{
			hasBom = true;
			content.erase(0, kUtf8BomLength);
		}

		bool hasCrlf = false;
		if (content.find("\r\n") != std::string::npos)
		{
			hasCrlf = true;
			std::string normalized;
			normalized.reserve(content.size());
			for (size_t i = 0; i < content.size(); ++i)
			{
				if (content[i] == '\r' && i + 1 < content.size() && content[i + 1] == '\n') continue;
				normalized.push_back(content[i]);
			}
			content.swap(normalized);
		}

		const bool validUtf8 = is_valid_utf8(content);

		Tab& tab = addTab(path);
		tab.bom = hasBom;
		tab.crlf = hasCrlf;
		tab.bytePreserved = !validUtf8;
		tab.buffer.setText(validUtf8 ? utf8_to_u32(content) : bytes_to_u32(content));
		tab.lineWidths.clear();
		tab.lineWidthDirty.clear();
		tab.longestDirty = true;
		tab.invalidateHighlight();
		rebuildFolds(tab);
		if (m_OnTabListChanged) m_OnTabListChanged();
		uiLayer::RequestSaveEditorState();
		return &tab;
	}

	void CodeEditor::closeTab(int idx)
	{
		if (idx < 0 || idx >= static_cast<int>(m_Tabs.size())) return;

		Tab& tab = *m_Tabs[idx];
		if (tab.dirty)
		{
			const std::string title = u32_to_utf8(tab.title);
			uiMessageBox::Get().OpenWithDiscard(
				"Unsaved changes",
				"\"" + title + "\" has unsaved changes.\nSave before closing?",
				[this, idx]()
				{
					if (idx < static_cast<int>(m_Tabs.size()) && saveTab(*m_Tabs[idx], false))
						closeTabNow(idx);
				},
				[this, idx]() { closeTabNow(idx); });
			return;
		}

		closeTabNow(idx);
	}

	void CodeEditor::closeTabNow(int idx)
	{
		if (idx < 0 || idx >= static_cast<int>(m_Tabs.size())) return;
		m_Tabs.erase(m_Tabs.begin() + idx);
		if (m_Tabs.empty()) m_Active = -1;
		else m_Active = std::min(m_Active, static_cast<int>(m_Tabs.size()) - 1);
		m_Nav.clear();
		m_Folds.clear();
		m_InputPopup.mode = InputPopupMode::None;
		m_RefPanel.active = false;
		if (m_OnTabListChanged) m_OnTabListChanged();
	}

	void CodeEditor::switchTab(int dir)
	{
		if (m_Tabs.empty()) return;
		const int n = static_cast<int>(m_Tabs.size());
		m_Active = ((m_Active + dir) % n + n) % n;
		m_Folds.clear();
		m_InputPopup.mode = InputPopupMode::None;
		m_RefPanel.active = false;
		if (m_Active >= 0 && m_Active < n)
		{
			Tab& t = *m_Tabs[m_Active];
			rebuildFolds(t);
			syncBars(t);
		}
		if (m_OnTabListChanged) m_OnTabListChanged();
	}

	Tab* CodeEditor::activeTab()
	{
		if (m_Active < 0 || m_Active >= static_cast<int>(m_Tabs.size())) return nullptr;
		return m_Tabs[m_Active].get();
	}

	bool CodeEditor::IsMouseCaptured() const
	{
		if (m_Dragging) return true;
		if (m_Active < 0 || m_Active >= static_cast<int>(m_Tabs.size())) return false;
		const Tab& t = *m_Tabs[(size_t)m_Active];
		return t.vbar.isDragging() || t.hbar.isDragging();
	}

	bool CodeEditor::OnEvent(Event& e)
	{
		EventDispatcher d(e);

		d.Dispatch<KeyPressedEvent>([this](KeyPressedEvent& ev) { return onKeyPressed(ev); });
		d.Dispatch<CharEvent>([this](CharEvent& ev) { return onChar(ev); });
		d.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& ev) { return onMouseButtonPressed(ev); });
		d.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& ev) { return onMouseButtonReleased(ev); });
		d.Dispatch<MouseMovedEvent>([this](MouseMovedEvent& ev) { return onMouseMoved(ev); });
		d.Dispatch<MouseScrolledEvent>([this](MouseScrolledEvent& ev) { return onMouseScrolled(ev); });

		return e.m_Handled;
	}

	bool CodeEditor::onKeyPressed(KeyPressedEvent& e)
	{
		const int  key = e.GetKeyCode();
		const int  mods = e.GetMods();
		const bool ctrl = (mods & FX_KEY_CONTROL) != 0;
		const bool shift = (mods & FX_KEY_SHIFT) != 0;
		const bool alt = (mods & FX_KEY_ALT) != 0;

		if (m_InputPopup.mode != InputPopupMode::None)
		{
			switch (key)
			{
			case FX_KEY_ESCAPE:	closeInputPopup(); return true;
			case FX_KEY_ENTER:	acceptInputPopup(); return true;
			case FX_KEY_BACKSPACE:
				if (m_InputPopup.caret > 0)
				{
					const std::u32string::size_type eraseAt = static_cast<std::u32string::size_type>(m_InputPopup.caret) - 1;
					m_InputPopup.text.erase(eraseAt, 1);
					--m_InputPopup.caret;
					refreshInputPopupMatches();
				}
				return true;
			case FX_KEY_UP:
				if (m_InputPopup.mode == InputPopupMode::GoToSymbol
					&& !m_InputPopup.matches.empty())
				{
					const int n = static_cast<int>(m_InputPopup.matches.size());
					m_InputPopup.selected = (m_InputPopup.selected - 1 + n) % n;
				}
				return true;
			case FX_KEY_DOWN:
				if (m_InputPopup.mode == InputPopupMode::GoToSymbol
					&& !m_InputPopup.matches.empty())
				{
					const int n = static_cast<int>(m_InputPopup.matches.size());
					m_InputPopup.selected = (m_InputPopup.selected + 1) % n;
				}
				return true;
			default:
				return true;
			}
		}

		if (m_RefPanel.active)
		{
			switch (key)
			{
			case FX_KEY_ESCAPE:
				m_RefPanel.active = false;
				return true;
			case FX_KEY_UP:
				if (m_RefPanel.selected > 0) --m_RefPanel.selected;
				return true;
			case FX_KEY_DOWN:
				if (m_RefPanel.selected + 1 < static_cast<int>(m_RefPanel.items.size()))
					++m_RefPanel.selected;
				return true;
			case FX_KEY_ENTER:
				jumpToRefItem(m_RefPanel.selected);
				return true;
			default: break;
			}
		}

		if (m_Comp.active)
		{
			switch (key)
			{
			case FX_KEY_UP:		moveCompletion(-1);	return true;
			case FX_KEY_DOWN:	moveCompletion(+1);	return true;
			case FX_KEY_ENTER:
			case FX_KEY_TAB:	acceptCompletion();	return true;
			case FX_KEY_ESCAPE:	cancelCompletion();	return true;
			default: break;
			}
		}

		Tab* tp = activeTab();
		if (!tp) return false;
		Tab& t = *tp;

		if (ctrl && !alt)
		{
			if (key == FX_KEY_G)			{ openInputPopup(InputPopupMode::GoToLine);	return true; }
			if (key == FX_KEY_T)			{ openInputPopup(InputPopupMode::GoToSymbol);	return true; }
			if (key == FX_KEY_SPACE)		{ triggerCompletion(true);					return true; }
			if (shift && key == FX_KEY_F12)	{ openRefPanel();					return true; }
		}

		if (alt && !ctrl)
		{
			if (key == FX_KEY_LEFT)		{ navBack();		return true; }
			if (key == FX_KEY_RIGHT)	{ navForward();	return true; }
		}

		if (!ctrl && !alt)
		{
			if (key == FX_KEY_F12) { goToDefinition();	return true; }
			if (key == FX_KEY_F2) { openInputPopup(InputPopupMode::Rename); return true; }
		}

		if (ctrl)
		{
			switch (key)
			{
			case FX_KEY_Z:				if (shift) doRedo(t); else doUndo(t);	return true;
			case FX_KEY_Y:				doRedo(t);								return true;
			case FX_KEY_A:
			{
				Position s { 0, 0 };
				Position en { t.buffer.lineCount() - 1, static_cast<int>(t.buffer.line(t.buffer.lineCount() - 1).size()) };
				t.selection.set(s, en);
				return true;
			}
			case FX_KEY_HOME:			moveHome(t, shift, true);				return true;
			case FX_KEY_END:			moveEnd(t, shift, true);				return true;
			case FX_KEY_LEFT:			moveLeft(t, shift, true);				return true;
			case FX_KEY_RIGHT:			moveRight(t, shift, true);				return true;
			case FX_KEY_TAB:			switchTab(shift ? -1 : 1);				return true;
			case FX_KEY_W:				closeTab(m_Active);						return true;
			case FX_KEY_C:				doCopy(t);								return true;
			case FX_KEY_V:				doPaste(t);								return true;
			case FX_KEY_X:				doCut(t);								return true;
			case FX_KEY_D:				selectNextOccurrence(t);				return true;
			case FX_KEY_RIGHT_BRACKET:	jumpToMatchingBrace(t, true);			return true;
			case FX_KEY_LEFT_BRACKET:	jumpToMatchingBrace(t, false);			return true;
			case FX_KEY_SLASH:			toggleComment(t);						return true;
			default: break;
			}
		}

		switch (key)
		{
		case FX_KEY_LEFT:		moveLeft(t, shift, false);					return true;
		case FX_KEY_RIGHT:		moveRight(t, shift, false);					return true;
		case FX_KEY_UP:			moveUp(t, shift);							return true;
		case FX_KEY_DOWN:		moveDown(t, shift);							return true;
		case FX_KEY_HOME:		moveHome(t, shift, false);					return true;
		case FX_KEY_END:		moveEnd(t, shift, false);					return true;
		case FX_KEY_PAGE_UP:	movePageUp(t, shift);						return true;
		case FX_KEY_PAGE_DOWN:	movePageDown(t, shift);						return true;
		case FX_KEY_BACKSPACE:	backspace(t);								return true;
		case FX_KEY_DELETE:		deleteForward(t);							return true;
		case FX_KEY_ENTER:		newline(t);									return true;
		case FX_KEY_TAB:		tabKey(t, shift);							return true;
		case FX_KEY_ESCAPE:		t.selection.clear(t.selection.active());	return true;
		case FX_KEY_RIGHT_BRACKET: jumpToMatchingBrace(t, true);			return true;
		case FX_KEY_LEFT_BRACKET:  jumpToMatchingBrace(t, false);			return true;
		default: return false;
		}
	}

	bool CodeEditor::onChar(CharEvent& e)
	{
		if (m_InputPopup.mode != InputPopupMode::None)
		{
			const unsigned int cp = e.GetCharCode();
			if (cp >= 32)
			{
				m_InputPopup.text.insert(m_InputPopup.caret, 1,
					static_cast<char32_t>(cp));
				++m_InputPopup.caret;
				refreshInputPopupMatches();
			}
			return true;
		}

		if (m_Search.active)
		{
			const unsigned int cp = e.GetCharCode();
			if (cp == 0 || cp < 32) return false;
			searchInputChar(static_cast<char32_t>(cp));
			return true;
		}

		Tab* t = activeTab();
		if (!t) return false;
		const unsigned int cp = e.GetCharCode();
		if (cp == 0 || cp < 32) return false;

		const char32_t c = static_cast<char32_t>(cp);

		static const std::u32string kOpens = U"([{\"'";
		static const std::u32string kCloses = U")]}\"'";

		char32_t closeCh = 0;
		for (size_t k = 0; k < kOpens.size(); ++k)
		{
			if (kOpens[k] == c) { closeCh = kCloses[k]; break; }
		}

		if (closeCh != 0)
		{
			if (!t->selection.empty())
			{
				const Position s = t->selection.start();
				const Position epos = t->selection.end();
				const std::u32string sel = t->buffer.getText(s, epos);

				std::u32string wrapped;
				wrapped.reserve(sel.size() + 2);
				wrapped += c;
				wrapped += sel;
				wrapped += closeCh;

				applyEdit(*t, s, epos, wrapped);

				const Position after = t->selection.active();
				if (after.col > 0)
				{
					Position target { after.line, after.col - 1 };
					t->selection.clear(target);
					t->desiredCol = target.col;
					ensureCursorVisible(*t);
				}
				cancelCompletion();
				return true;
			}

			const Position pos = t->selection.active();
			auto line = t->buffer.line(pos.line);

			if (c == U'"' || c == U'\'')
			{
				if (pos.col > 0)
				{
					const char32_t prev = line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(pos.col) - 1];
					const bool wordPrev = (prev >= U'a' && prev <= U'z') || (prev >= U'A' && prev <= U'Z') || (prev >= U'0' && prev <= U'9') || prev == U'_';
					if (wordPrev)
					{
						insertText(*t, std::u32string(1, c));
						cancelCompletion();
						return true;
					}
				}
			}

			if (pos.col < static_cast<int>(line.size()) && line[pos.col] == closeCh)
			{
				Position next{ pos.line, pos.col + 1 };
				t->selection.clear(next);
				t->desiredCol = next.col;
				cancelCompletion();
				return true;
			}

			std::u32string pair;
			pair += c;
			pair += closeCh;
			insertText(*t, pair);

			const Position cur = t->selection.active();
			Position mid { cur.line, cur.col - 1 };
			t->selection.clear(mid);
			t->desiredCol = mid.col;
			cancelCompletion();
			return true;
		}

		insertText(*t, std::u32string(1, c));

		const Position pos = t->selection.active();
		const auto line = t->buffer.line(pos.line);

		bool shouldTrigger = false;
		if (CompletionEngine::isIdentifierChar(c))
			shouldTrigger = true;
		else if (c == U'.')
			shouldTrigger = true;
		else if (c == U'>' && pos.col >= 2 && line[static_cast<size_t>(pos.col) - 2] == U'-')
			shouldTrigger = true;
		else if (c == U':' && pos.col >= 2 && line[static_cast<size_t>(pos.col) - 2] == U':')
			shouldTrigger = true;

		if (shouldTrigger)	triggerCompletion(false);
		else				cancelCompletion();

		return true;
	}

	bool CodeEditor::onMouseButtonPressed(MouseButtonPressedEvent& e)
	{
		if (e.GetMouseButton() != 0) return false;

		const float x = e.GetMouseX();
		const float y = e.GetMouseY();
		if (!Rect{ m_vpX, m_vpY, m_vpW, m_vpH }.contains(x, y)) return false;

		if (m_Search.active && handleSearchClick(x, y)) return true;

		if (y < m_vpY + m_TabBarH)
		{
			constexpr float kPadLeft = 12.0f;
			constexpr float kPadRight = 28.0f;
			constexpr float kCloseSize = 16.0f;

			float tx = m_vpX + 8.0f;
			for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
			{
				const float titleW = m_Renderer->measureText(m_Tabs[i]->title, m_CharScale);
				const float w = titleW + kPadLeft + kPadRight + m_CloseButtonXOffset;

				const float closeX = tx + w - kCloseSize - 6.0f;
				const float closeY = m_vpY + (m_TabBarH - kCloseSize) * 0.5f;
				if (x >= closeX - 4.0f && x <= closeX + kCloseSize + 4.0f && y >= closeY && y <= closeY + kCloseSize)
				{
					closeTab(i);
					return true;
				}

				if (x >= tx && x <= tx + w)
				{
					m_Active = i;
					return true;
				}
				tx += w;
			}
			return true;
		}

		Tab* tp = activeTab();
		if (!tp) return false;
		Tab& t = *tp;

		if (x >= m_vpX && x <= m_vpX + m_GutterWidth && y >= m_vpY + m_TabBarH)
		{
			const float localY = y - (m_vpY + m_TabBarH) + static_cast<float>(t.scrollY);
			const int line = static_cast<int>(localY / m_LineHeight);
			if (line >= 0 && line < t.buffer.lineCount() && !t.path.empty())
			{
				ToggleBreakpoint(t.path, line + 1);
				return true;
			}
		}

		if (x >= m_vpX && x <= m_vpX + 20.0f && y >= m_vpY + m_TabBarH && y <= m_vpY + m_vpH)
		{
			const float localY = y - (m_vpY + m_TabBarH) + static_cast<float>(t.scrollY);
			int row = static_cast<int>(localY / m_LineHeight);
			if (row >= 0 && row < visualRowCount(t))
			{
				const int line = visualRowToLine(t, row);
				for (auto& r : m_Folds)
				{
					if (r.startLine == line)
					{
						toggleFoldAt(t, line);
						syncBars(t);
						return true;
					}
				}
			}
		}

		if (t.vbar.hitTest(x, y)) { t.vbar.onMouseDown(x, y); applyScrollFromBars(t); return true; }
		if (t.hbar.hitTest(x, y)) { t.hbar.onMouseDown(x, y); applyScrollFromBars(t); return true; }

		const Position p = pixelToPosition(t, x, y);

		if (m_IsCtrlDown && m_IsCtrlDown())
		{
			auto line = t.buffer.line(p.line);
			if (p.col < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[p.col]))
			{
				int s = p.col;
				int e2 = p.col;
				while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(s) - 1])) --s;
				while (e2 < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e2])) ++e2;

				std::u32string name(line.substr(s, e2 - s));
				if (t.symbols.findSymbolAnywhere(name))
				{
					t.selection.clear(p);
					t.desiredCol = p.col;
					goToDefinition();
					return true;
				}
			}
		}

		const bool  sameCell = (p == m_LastClickPos);
		const double dt = m_CurrentTime - m_LastClickTime;

		if (sameCell && dt < 0.5)
			++m_ClickCount;
		else
			m_ClickCount = 1;

		m_LastClickTime = m_CurrentTime;
		m_LastClickPos = p;

		if (m_ClickCount == 2)
		{
			selectWordAt(t, p);
			m_Dragging = false;
			return true;
		}
		if (m_ClickCount >= 3)
		{
			selectLineAt(t, p);
			m_Dragging = false;
			m_ClickCount = 0;
			return true;
		}

		t.selection.set(p, p);
		t.desiredCol = p.col;
		m_Dragging = true;
		return true;
	}

	bool CodeEditor::onMouseButtonReleased(MouseButtonReleasedEvent& e)
	{
		if (e.GetMouseButton() != 0) return false;

		bool wasDragging = m_Dragging;
		Tab* t = activeTab();
		if (t)
		{
			wasDragging = wasDragging || t->vbar.isDragging() || t->hbar.isDragging();
			t->vbar.onMouseUp();
			t->hbar.onMouseUp();
		}
		m_Dragging = false;
		return wasDragging;
	}

	bool CodeEditor::onMouseMoved(MouseMovedEvent& e)
	{
		m_MouseX = e.GetX();
		m_MouseY = e.GetY();

		Tab* tp = activeTab();
		if (!tp) return false;
		Tab& t = *tp;

		if (t.vbar.onMouseMove(m_MouseX, m_MouseY)) { applyScrollFromBars(t); return true; }
		if (t.hbar.onMouseMove(m_MouseX, m_MouseY)) { applyScrollFromBars(t); return true; }

		if (m_Dragging)
		{
			const Position p = pixelToPosition(t, m_MouseX, m_MouseY);
			t.selection.setActive(p);
			t.desiredCol = p.col;
			ensureCursorVisible(t);
			return true;
		}
		return false;
	}

	bool CodeEditor::onMouseScrolled(MouseScrolledEvent& e)
	{
		Tab* tp = activeTab();
		if (!tp) return false;
		Tab& t = *tp;

		if (!Rect{ m_vpX, m_vpY, m_vpW, m_vpH }.contains(m_MouseX, m_MouseY)) return false;

		if (m_IsCtrlDown && m_IsCtrlDown())
		{
			if (m_OnZoomRequest)
				m_OnZoomRequest(e.GetYOffset());
			return true;
		}

		t.scrollY -= static_cast<double>(e.GetYOffset()) * 3.0 * m_LineHeight;
		t.scrollX -= static_cast<double>(e.GetXOffset()) * 3.0 * 40.0;
		t.scrollY = std::max(0.0, t.scrollY);
		t.scrollX = std::max(0.0, t.scrollX);
		syncBars(t);
		return true;
	}

	void CodeEditor::updateGutterWidth(int lines)
	{
		const int digits = std::max(2, static_cast<int>(std::to_string(std::max(1, lines)).size()));
		if (digits == m_GutterDigits) return;

		m_GutterDigits = digits;

		const std::u32string sample(static_cast<size_t>(digits), U'8');
		m_GutterWidth = std::max(m_Renderer->measureText(sample, m_CharScale) + 26.0f * m_DpiScale, 34.0f * m_DpiScale);
	}

	void CodeEditor::layout(float x, float y, float w, float h)
	{
		m_vpX = x; m_vpY = y; m_vpW = w; m_vpH = h;
		m_LineHeight = codeRenderer()->lineHeight(m_CharScale);

		Tab* t = activeTab();
		updateGutterWidth(t ? t->buffer.lineCount() : 1);
		if (!t) return;

		const float editorY = y + m_TabBarH;
		const float editorH = h - m_TabBarH;
		const float textW = w - m_GutterWidth - m_ScrollBarSize;
		const float textH = editorH - m_ScrollBarSize;

		t->vbar.layout(x + w - m_ScrollBarSize, editorY, m_ScrollBarSize, textH);
		t->hbar.layout(x + m_GutterWidth, y + m_TabBarH + textH, textW, m_ScrollBarSize);
	}

	void CodeEditor::syncBars(Tab& t)
	{
		const double contentH = static_cast<double>(visualRowCount(t)) * m_LineHeight;
		const double viewH = std::max(0.0, static_cast<double>(m_vpH - m_TabBarH - m_ScrollBarSize));
		t.vbar.setContent(contentH, viewH);
		t.vbar.setValue(t.scrollY);

		if (t.longestDirty)
			refreshLongestWidth(t);
		const double contentW = t.longestWidth;
		const double viewW = std::max(0.0, static_cast<double>(m_vpW - m_GutterWidth - m_ScrollBarSize));
		t.hbar.setContent(contentW, viewW);
		t.hbar.setValue(t.scrollX);
	}

	void CodeEditor::refreshLongestWidth(Tab& t)
	{
		const int n = t.buffer.lineCount();

		if (static_cast<int>(t.lineWidths.size()) != n)
		{
			t.lineWidths.assign(static_cast<size_t>(n), 0.0f);
			t.lineWidthDirty.assign(static_cast<size_t>(n), 1);
		}

		double maxW = 0.0;
		for (int i = 0; i < n; ++i)
		{
			if (t.lineWidthDirty[(size_t)i])
			{
				t.lineWidths[(size_t)i] = codeRenderer()->measureText(t.buffer.line(i), m_CharScale);
				t.lineWidthDirty[(size_t)i] = 0;
			}

			const double w = t.lineWidths[(size_t)i];
			if (w > maxW) maxW = w;
		}

		t.longestWidth = maxW;
		t.longestDirty = false;
	}

	void CodeEditor::applyScrollFromBars(Tab& t)
	{
		t.scrollY = t.vbar.value();
		t.scrollX = t.hbar.value();
	}

	void CodeEditor::ensureCursorVisible(Tab& t)
	{
		const float viewH = m_vpH - m_TabBarH - m_ScrollBarSize;
		const float viewW = m_vpW - m_GutterWidth - m_ScrollBarSize;
		if (viewH <= 0.0f || viewW <= 0.0f) return;

		const Position c = t.selection.active();
		const int row = lineToVisualRow(t, c.line);

		const double cursorY = static_cast<double>(row) * m_LineHeight;
		if (cursorY < t.scrollY) t.scrollY = cursorY;
		else if (cursorY + m_LineHeight > t.scrollY + viewH)
			t.scrollY = cursorY + m_LineHeight - viewH;

		const float cursorX = colToX(t, c.line, c.col);
		const float caretW = m_LineHeight * 0.6f;
		if (cursorX < t.scrollX) t.scrollX = cursorX;
		else if (cursorX + caretW > t.scrollX + viewW)
			t.scrollX = cursorX + caretW - viewW;

		t.scrollY = std::max(0.0, t.scrollY);
		t.scrollX = std::max(0.0, t.scrollX);
		syncBars(t);
	}

	float CodeEditor::colToX(const Tab& t, int line, int col) const
	{
		const std::u32string_view text = t.buffer.line(line);
		col = std::clamp(col, 0, static_cast<int>(text.size()));
		if (col == 0) return 0.0f;

		const int		length = static_cast<int>(text.size());
		const uint64_t	revision = t.buffer.revision();
		const uint64_t	key = (t.serial << 20) ^ static_cast<uint64_t>(static_cast<uint32_t>(line));

		WidthCacheEntry* entry = nullptr;
		auto it = m_WidthCache.find(key);
		if (it != m_WidthCache.end())
		{
			WidthCacheEntry& e = it->second;
			if (e.serial == t.serial && e.line == line && e.length == length && e.scale == m_CharScale && e.revision == revision)
				entry = &e;
		}

		if (!entry)
		{
			if (m_WidthCache.size() >= 512)
				m_WidthCache.clear();

			WidthCacheEntry& e = m_WidthCache[key];
			e.serial = t.serial;
			e.line = line;
			e.length = length;
			e.scale = m_CharScale;
			e.revision = revision;

			e.prefix.resize(text.size() + 1);

			float x = 0.0f;
			for (size_t i = 0; i < text.size(); ++i)
			{
				e.prefix[i] = x;
				x += codeRenderer()->advanceOf(text[i], m_CharScale);
			}
			e.prefix[text.size()] = x;

			entry = &e;
		}

		return entry->prefix[static_cast<size_t>(col)];
	}

	int CodeEditor::xToCol(const Tab& t, int line, float x) const
	{
		if (x <= 0.0f) return 0;
		auto l = t.buffer.line(line);
		const int len = static_cast<int>(l.size());
		float acc = 0.0f;
		for (int i = 0; i < len; ++i)
		{
			const float w = codeRenderer()->advanceOf(l[i], m_CharScale);
			if (acc + w * 0.5f > x) return i;
			acc += w;
		}
		return len;
	}

	Position CodeEditor::pixelToPosition(Tab& t, float x, float y) const
	{
		const float textTop = m_vpY + m_TabBarH;
		const float localY = y - textTop + static_cast<float>(t.scrollY);

		int row = static_cast<int>(localY / m_LineHeight);
		const int totalRows = visualRowCount(t);
		if (row < 0) row = 0;
		if (row >= totalRows) row = totalRows - 1;

		const int line = visualRowToLine(t, row);

		const float textX = m_vpX + m_GutterWidth;
		const float localX = x - textX + static_cast<float>(t.scrollX);

		const int col = xToCol(t, line, localX);
		return Position { line, col };
	}

	std::vector<std::string> CodeEditor::GetOpenFiles() const
	{
		std::vector<std::string> out;
		out.reserve(m_Tabs.size());
		for (const auto& t : m_Tabs)
		{
			if (!t->path.empty())
				out.push_back(t->path);
		}
		return out;
	}

	std::string CodeEditor::GetActiveFilePath() const
	{
		if (m_Active < 0 || m_Active >= static_cast<int>(m_Tabs.size()))
			return {};
		return m_Tabs[m_Active]->path;
	}

	void CodeEditor::switchTabTo(int idx)
	{
		if (idx < 0 || idx >= static_cast<int>(m_Tabs.size())) return;
		m_Active = idx;
		m_Folds.clear();
		rebuildFolds(*m_Tabs[idx]);
	}

	void CodeEditor::ToggleBreakpoint(const std::string& file, int line)
	{
		auto& s = m_Breakpoints[file];
		if (s.count(line)) s.erase(line); else s.insert(line);
	}

	const std::set<int>* CodeEditor::GetBreakpoints(const std::string& file) const
	{
		auto it = m_Breakpoints.find(file);
		return it == m_Breakpoints.end() ? nullptr : &it->second;
	}

	void CodeEditor::SetExecutionLine(const std::string& fullname, int line)
	{
		std::string norm = fullname;
		for (auto& c : norm) if (c == '\\') c = '/';
		m_ExecFullname = norm;
		m_ExecLine = line;
	}

	void CodeEditor::ClearExecutionLine()
	{
		m_ExecFullname.clear();
		m_ExecLine = 0;
	}

	void CodeEditor::UpdateTheme()
	{
		bool isDark = ThemeManager::IsDarkTheme();

		if (ThemeManager::GetCurrentTheme() == Theme::Contrast)
		{
			// ================= Contrast =================
			m_Theme.bg = { 0.000f, 0.000f, 0.000f, 1.0f };
			m_Theme.text = { 1.000f, 1.000f, 1.000f, 1.0f };

			m_Theme.control = { 1.000f, 0.475f, 0.780f, 1.0f };
			m_Theme.keyword = { 1.000f, 0.820f, 0.400f, 1.0f };
			m_Theme.type = { 0.486f, 0.910f, 0.816f, 1.0f };
			m_Theme.function = { 0.812f, 0.914f, 1.000f, 1.0f };
			m_Theme.number = { 1.000f, 0.690f, 0.000f, 1.0f };
			m_Theme.string = { 0.718f, 0.941f, 0.478f, 1.0f };
			m_Theme.comment = { 0.722f, 0.761f, 0.800f, 1.0f };
			m_Theme.preproc = { 0.788f, 0.651f, 1.000f, 1.0f };
			m_Theme.macro = { 1.000f, 0.620f, 0.847f, 1.0f };

			m_Theme.cursor = { 1.000f, 0.882f, 0.000f, 1.0f };
			m_Theme.selection = { 0.106f, 0.310f, 0.780f, 0.92f };
			m_Theme.currentLine = { 1.000f, 1.000f, 1.000f, 0.10f };

			m_Theme.gutterBg = { 0.000f, 0.000f, 0.000f, 1.0f };
			m_Theme.gutterText = { 0.784f, 0.824f, 0.863f, 1.0f };

			m_Theme.tabBg = { 0.039f, 0.039f, 0.039f, 1.0f };
			m_Theme.tabActive = { 0.118f, 0.118f, 0.118f, 1.0f };

			m_Theme.scrollTrack = { 0.000f, 0.000f, 0.000f, 1.0f };
			m_Theme.scrollThumb = { 0.478f, 0.529f, 0.588f, 1.0f };
		}
		else if (ThemeManager::IsDarkTheme())
		{
			// ================= Dark =================
			m_Theme.bg = { 0.086f, 0.094f, 0.114f, 1.0f };
			m_Theme.text = { 0.878f, 0.898f, 0.933f, 1.0f };

			m_Theme.control = { 0.945f, 0.478f, 0.706f, 1.0f };
			m_Theme.keyword = { 0.451f, 0.729f, 0.988f, 1.0f };
			m_Theme.type = { 0.404f, 0.784f, 0.769f, 1.0f };
			m_Theme.function = { 0.784f, 0.867f, 0.965f, 1.0f };
			m_Theme.number = { 0.976f, 0.749f, 0.475f, 1.0f };
			m_Theme.string = { 0.647f, 0.898f, 0.639f, 1.0f };
			m_Theme.comment = { 0.545f, 0.596f, 0.565f, 1.0f };
			m_Theme.preproc = { 0.752f, 0.643f, 0.965f, 1.0f };
			m_Theme.macro = { 0.965f, 0.678f, 0.867f, 1.0f };

			m_Theme.cursor = { 0.290f, 0.937f, 0.988f, 1.0f };
			m_Theme.selection = { 0.224f, 0.404f, 0.600f, 0.55f };
			m_Theme.currentLine = { 0.290f, 0.780f, 1.000f, 0.07f };

			m_Theme.gutterBg = { 0.067f, 0.075f, 0.094f, 1.0f };
			m_Theme.gutterText = { 0.529f, 0.573f, 0.647f, 1.0f };

			m_Theme.tabBg = { 0.094f, 0.102f, 0.122f, 1.0f };
			m_Theme.tabActive = { 0.129f, 0.145f, 0.173f, 1.0f };

			m_Theme.scrollTrack = { 0.086f, 0.094f, 0.114f, 1.0f };
			m_Theme.scrollThumb = { 0.290f, 0.333f, 0.408f, 1.0f };
		}
		else
		{
			// ================= Light =================
			m_Theme.bg = { 1.000f, 1.000f, 1.000f, 1.0f };
			m_Theme.text = { 0.150f, 0.150f, 0.150f, 1.0f };

			m_Theme.control = { 0.500f, 0.000f, 0.500f, 1.0f };
			m_Theme.keyword = { 0.000f, 0.000f, 0.800f, 1.0f };
			m_Theme.type = { 0.100f, 0.400f, 0.600f, 1.0f };
			m_Theme.function = { 0.400f, 0.300f, 0.100f, 1.0f };
			m_Theme.number = { 0.100f, 0.300f, 0.100f, 1.0f };
			m_Theme.string = { 0.600f, 0.100f, 0.100f, 1.0f };
			m_Theme.comment = { 0.000f, 0.500f, 0.000f, 1.0f };
			m_Theme.preproc = { 0.400f, 0.400f, 0.400f, 1.0f };
			m_Theme.macro = { 0.400f, 0.200f, 0.100f, 1.0f };

			m_Theme.cursor = { 0.000f, 0.000f, 0.000f, 1.0f };
			m_Theme.selection = { 0.680f, 0.840f, 1.000f, 1.0f };
			m_Theme.currentLine = { 0.000f, 0.000f, 0.000f, 0.04f };

			m_Theme.gutterBg = { 0.960f, 0.960f, 0.960f, 1.0f };
			m_Theme.gutterText = { 0.200f, 0.200f, 0.200f, 1.0f };

			m_Theme.tabBg = { 0.930f, 0.930f, 0.930f, 1.0f };
			m_Theme.tabActive = { 1.000f, 1.000f, 1.000f, 1.0f };

			m_Theme.scrollTrack = { 0.960f, 0.960f, 0.960f, 1.0f };
			m_Theme.scrollThumb = { 0.600f, 0.600f, 0.600f, 1.0f };
		}
	}

	void CodeEditor::SetDpiScale(float scale)
	{
		m_DpiScale = std::max(1.0f, scale);
		applyMetrics();

		FX_CORE_INFO("CodeEditor DPI scale applied: {}", m_DpiScale);
	}

	void CodeEditor::SetZoom(float zoom)
	{
		const float clamped = std::clamp(zoom, 0.5f, 3.0f);
		if (std::abs(clamped - m_EditorZoom) < 0.0001f) return;

		m_EditorZoom = clamped;
		applyMetrics();
	}

	void CodeEditor::applyMetrics()
	{
		const float size = m_DpiScale;

		m_CharScale = m_EditorZoom;
		m_TabBarH = 30.0f * size;
		m_GutterDigits = -1;
		m_ScrollBarSize = 14.0f * size;
		m_CloseButtonXOffset = 20.0f * size;

		if (m_Renderer)
			m_LineHeight = codeRenderer()->lineHeight(m_CharScale);

		m_GutterLineScale = -1.0f;
		m_WidthCache.clear();

		for (auto& t : m_Tabs)
		{
			t->longestDirty = true;
			std::fill(t->lineWidthDirty.begin(), t->lineWidthDirty.end(), static_cast<uint8_t>(1));
		}
	}

	Tab* CodeEditor::GetTab(int idx)
	{
		if (idx < 0 || idx >= static_cast<int>(m_Tabs.size())) return nullptr;
		return m_Tabs[idx].get();
	}

	void CodeEditor::GotoLocation(const std::string& file, int line, int column)
	{
		Tab* t = openFile(file);
		if (!t) return;

		Position p{ line - 1, 0 };
		p = t->buffer.clamp(p);

		if (column > 1)
		{
			const auto text = t->buffer.line(p.line);
			p.col = byteColumnToIndex(text, column);
			p = t->buffer.clamp(p);
		}

		t->selection.clear(p);
		t->desiredCol = p.col;
		ensureCursorVisible(*t);
	}


}
