#include "fxpch.h"
#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "Frostnux/Language/LanguageRegistry.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include "Frostnux/Core/ImeInput.h"
#include "Frostnux/Core/Jobs.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::update(double, double now)
	{
		m_CurrentTime = now;
		m_CursorVisible = (std::fmod(now, 1.0) < 0.5);

		if (ThemeManager::GetCurrentTheme() != m_LastAppliedTheme)
		{
			m_LastAppliedTheme = ThemeManager::GetCurrentTheme();
			UpdateTheme();
		}

		for (auto& t : m_Tabs)
			t->highlighter.update(t->buffer, t->frontend());

		constexpr double kDebounceSeconds = 0.1;

		for (auto& t : m_Tabs)
		{
			if (!t->symbolBuild || !t->symbolBuild->ready.load(std::memory_order_acquire))
				continue;

			t->symbols = std::move(t->symbolBuild->index);
			t->symbolBuild.reset();
			t->symbolBuildRunning = false;

			if (t->buildRevision == t->symbolRevision)
			{
				t->symbolsDirty = false;
				t->symbolsDirtyAt = 0.0;
			}
		}

		if (Tab* t = activeTab())
		{
			if (t->symbolsDirty)
				rebuildFolds(*t);
			updateReferenceHighlights(*t);
		}

		for (auto& t : m_Tabs)
		{
			if (!t->symbolsDirty || t->symbolBuildRunning)
				continue;
			const Language::IFrontend* source = t->frontend();
			if (!source || !source->SupportsIndex())
				continue;
			if ((now - t->symbolsDirtyAt) <= kDebounceSeconds)
				continue;

			auto build = std::make_shared<SymbolBuild>();

			t->symbolBuild = build;
			t->symbolBuildRunning = true;
			t->buildRevision = t->symbolRevision;
			t->symbolsDirty = false;
			t->symbolsDirtyAt = 0.0;

			ProjectIndex* index = m_ProjectIndex;
			std::string path = t->path;
			std::u32string text = textOf(t->buffer);

			JobPool::Get().Submit([build, index, path, text = std::move(text)]() mutable
				{
					std::vector<Language::Definition> defs = index
						? index->IndexEditingDefs(path, text)
						: Language::LanguageRegistry::Get().IndexSource(path, text);
					build->index.rebuild(defs);
					build->ready.store(true, std::memory_order_release);
				});
		}

		if (m_Search.active && m_Search.pending && (now - m_Search.pendingAt) >= 0.15)
		{
			if (Tab* t = activeTab()) performSearch(*t);
		}
	}

	void CodeEditor::render(float x, float y, float w, float h)
	{
		if (!m_Renderer) return;

		Tab* t = activeTab();
		if (!t)
		{
			drawInputPopup();
			return;
		}

		layout(x, y, w, h);
		syncBars(*t);

		m_Renderer->drawRect(x, y, w, h, m_Theme.bg);
		drawTabBar();

		const float editorY = y + m_TabBarH;
		const float editorH = h - m_TabBarH;
		const float textX = x + m_GutterWidth;
		const float textY = editorY;
		const float textW = w - m_GutterWidth - m_ScrollBarSize;
		const float textH = editorH - m_ScrollBarSize;

		drawCurrentLine(*t, textX, textY, textW);
		drawReferenceHighlights(*t, textX, textY, textW, textH);
		drawSearchHighlights(*t, textX, textY, textW, textH);
		drawSelection(*t, textX, textY, textW, textH);
		drawTextLines(*t, textX, textY, textW, textH);
		drawGutter(*t, textY, textH);
		drawCursor(*t, textX, textY, textH);
		drawScrollBars(*t);
		drawCompletionPopup(*t, textX, textY, textH);
		drawRefPanel();
		drawInputPopup();
		drawSearchPanel(*t);
	}

	void CodeEditor::drawTabBar()
	{
		m_Renderer->drawRect(m_vpX, m_vpY, m_vpW, m_TabBarH, m_Theme.tabBg);

		constexpr float kPadLeft = 12.0f;
		constexpr float kPadRight = 28.0f;
		constexpr float kCloseSize = 16.0f;

		const bool mouseInTabBar = m_MouseY >= m_vpY && m_MouseY <= m_vpY + m_TabBarH && m_MouseX >= m_vpX && m_MouseX <= m_vpX + m_vpW;

		int hoveredTab = -1;
		int hoveredClose = -1;

		float tx = m_vpX + 8.0f;
		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			Tab& tab = *m_Tabs[i];
			const float titleW = m_Renderer->measureText(tab.title, m_CharScale);
			const float w = titleW + kPadLeft + kPadRight + m_CloseButtonXOffset;

			if (mouseInTabBar && m_MouseX >= tx && m_MouseX <= tx + w)
			{
				hoveredTab = i;

				const float closeX = tx + w - kCloseSize - 6.0f;
				const float closeY = m_vpY + (m_TabBarH - kCloseSize) * 0.5f;
				if (m_MouseX >= closeX - 4.0f && m_MouseX <= closeX + kCloseSize + 4.0f && m_MouseY >= closeY && m_MouseY <= closeY + kCloseSize)
				{
					hoveredClose = i;
				}
			}

			tx += w;
		}

		tx = m_vpX + 8.0f;
		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			Tab& tab = *m_Tabs[i];
			const float titleW = m_Renderer->measureText(tab.title, m_CharScale);
			const float w = titleW + kPadLeft + kPadRight + m_CloseButtonXOffset;
			Color bg;
			if (i == m_Active)
			{
				bg = m_Theme.tabActive;
				m_Renderer->drawRect(tx, m_vpY, w, 2.0f, { 0.0f, 0.9f, 1.0f, 1.0f });
				m_Renderer->drawRect(tx, m_vpY + 2.0f, w, 2.0f, { 0.0f, 0.9f, 1.0f, 0.25f });
			}
			else if (i == hoveredTab)
			{
				bg = { m_Theme.tabActive.r * 0.7f, m_Theme.tabActive.g * 0.7f, m_Theme.tabActive.b * 0.7f, m_Theme.tabActive.a };
			}
			else
			{
				bg = m_Theme.tabBg;
			}

			m_Renderer->drawRect(tx, m_vpY, w, m_TabBarH, bg);

			std::u32string title = tab.title;
			if (tab.dirty) title += U" *";
			m_Renderer->drawText(title, tx + kPadLeft, m_vpY + 7.0f, m_CharScale, m_Theme.text);
			const float closeX = tx + w - kCloseSize - 6.0f;
			const float closeY = m_vpY + (m_TabBarH - kCloseSize) * 0.5f;

			if (!tab.path.empty())
			{
				const int errCount = DiagnosticCountFor(tab.path, true);
				const int allCount = DiagnosticCountFor(tab.path, false);
				if (allCount > 0)
				{
					const Color dot = errCount > 0 ? Color{ 0.92f, 0.28f, 0.28f, 1.0f } : Color{ 0.92f, 0.72f, 0.22f, 1.0f };
					m_Renderer->drawRect(closeX - 14.0f, m_vpY + m_TabBarH * 0.5f - 3.0f, 6.0f, 6.0f, dot);
				}
			}

			if (i == hoveredClose)
			{
				Color btnBg = { 0.30f, 0.30f, 0.32f, 0.9f };
				m_Renderer->drawRect(closeX - 2.0f, closeY - 2.0f, kCloseSize + 4.0f, kCloseSize + 4.0f, btnBg);
			}

			const float pad = 4.0f;
			const float x0 = closeX + pad;
			const float y0 = closeY + pad;
			const float x1 = closeX + kCloseSize - pad;
			const float y1 = closeY + kCloseSize - pad;

			Color crossColor = (i == hoveredClose) ? Color { 1.0f, 1.0f, 1.0f, 1.0f } : m_Theme.gutterText;

			m_Renderer->drawLine(x0, y0, x1, y1, 1.5f, crossColor);
			m_Renderer->drawLine(x1, y0, x0, y1, 1.5f, crossColor);

			tx += w;
		}
	}

	void CodeEditor::drawCurrentLine(Tab& t, float textX, float textY, float textW)
	{
		const int curLine = t.selection.active().line;
		const float y = textY + static_cast<float>(curLine) * m_LineHeight - static_cast<float>(t.scrollY);
		if (y + m_LineHeight < textY)	return;
		if (y > textY + m_vpH)			return;
		m_Renderer->drawRect(textX, y, textW, m_LineHeight, m_Theme.currentLine);
	}

	void CodeEditor::drawSelection(Tab& t, float textX, float textY, float textW, float textH)
	{
		(void)textW;
		if (t.selection.empty()) return;

		const Position s = t.selection.start();
		const Position e = t.selection.end();

		for (int line = s.line; line <= e.line; ++line)
		{
			const float y = textY + static_cast<float>(line) * m_LineHeight - static_cast<float>(t.scrollY);
			if (y + m_LineHeight < textY)	continue;
			if (y > textY + textH)			break;

			const int lineLen = static_cast<int>(t.buffer.line(line).size());
			const int colStart = (line == s.line) ? s.col : 0;
			const bool addTrailingSpace = (line != e.line);

			int colEnd;
			if (line == e.line)	colEnd = e.col;
			else				colEnd = lineLen;

			const float x0 = textX + colToX(t, line, colStart) - static_cast<float>(t.scrollX);

			float x1;
			if (addTrailingSpace)
				x1 = textX + colToX(t, line, lineLen) + codeRenderer()->measureText(U" ", m_CharScale) - static_cast<float>(t.scrollX);
			else
				x1 = textX + colToX(t, line, colEnd) - static_cast<float>(t.scrollX);

			if (x1 > x0)
				m_Renderer->drawRect(x0, y, x1 - x0, m_LineHeight, m_Theme.selection);
		}
	}

	void CodeEditor::drawTextLines(Tab& t, float textX, float textY, float textW, float textH)
	{
		(void)textW;

		const int firstRow = std::max(0, static_cast<int>(t.scrollY / m_LineHeight));
		const int visRows = static_cast<int>(textH / m_LineHeight) + 2;
		const int totalRows = visualRowCount(t);

		for (int row = firstRow; row < std::min(totalRows, firstRow + visRows); ++row)
		{
			const int line = visualRowToLine(t, row);
			const float y = textY + static_cast<float>(row) * m_LineHeight - static_cast<float>(t.scrollY);
			float x = textX - static_cast<float>(t.scrollX);

			const auto& tokens = t.highlighter.tokens(line);
			const auto text = t.buffer.line(line);
			const int textLen = static_cast<int>(text.size());

			int cursor = 0;
			for (const auto& tok : tokens)
			{
				const int s = std::clamp(static_cast<int>(tok.start), 0, textLen);
				const int e = std::clamp(s + static_cast<int>(tok.length), s, textLen);
				if (e <= s) continue;

				if (s > cursor)
				{
					const auto chunk = text.substr(cursor, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(s) - cursor);
					x += codeRenderer()->drawText(chunk, x, y, m_CharScale, m_Theme.text);
				}
				const auto chunk = text.substr(s, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(e) - s);
				x += codeRenderer()->drawText(chunk, x, y, m_CharScale, m_Theme.of(tok.role), m_Theme.fontOf(tok.role));
				cursor = e;
			}

			if (cursor < textLen)
			{
				codeRenderer()->drawText(text.substr(cursor), x, y, m_CharScale, m_Theme.text);
			}
		}

		if (!t.path.empty())
		{
			drawDiagnosticUnderlines(t, textX, textY, textH, cachedNormPath(t.path));
		}
	}

	void CodeEditor::drawGutter(Tab& t, float textTop, float textH)
	{
		m_Renderer->drawRect(m_vpX, textTop, m_GutterWidth, textH, m_Theme.gutterBg);

		const int firstRow = std::max(0, static_cast<int>(t.scrollY / m_LineHeight));
		const int visRows = static_cast<int>(textH / m_LineHeight) + 2;
		const int totalRows = visualRowCount(t);
		const int lastRow = std::min(totalRows, firstRow + visRows);
		const float numberPadY = std::max(0.0f, (m_LineHeight - m_Renderer->lineHeight(m_CharScale)) * 0.5f);

		std::string tabNorm;
		tabNorm.reserve(t.path.size());
		for (char c : t.path)
			tabNorm.push_back(c == '\\' ? '/' : c);

		const int maxLineNumber = (lastRow > firstRow) ? (visualRowToLine(t, lastRow - 1) + 1) : 0;
		const bool useNumberCache = maxLineNumber > 0 && maxLineNumber < 20000;

		if (m_GutterLineScale != m_CharScale)
		{
			m_GutterLineText.clear();
			m_GutterLineWidth.clear();
			m_GutterLineScale = m_CharScale;
		}

		if (useNumberCache && static_cast<int>(m_GutterLineText.size()) <= maxLineNumber)
		{
			for (int n = static_cast<int>(m_GutterLineText.size()); n <= maxLineNumber; ++n)
			{
				std::u32string txt = utf8_to_u32(std::to_string(n));
				m_GutterLineWidth.push_back(m_Renderer->measureText(txt, m_CharScale));
				m_GutterLineText.push_back(std::move(txt));
			}
		}

		for (int row = firstRow; row < lastRow; ++row)
		{
			const int line = visualRowToLine(t, row);
			const float y = textTop + static_cast<float>(row) * m_LineHeight - static_cast<float>(t.scrollY);

			for (const auto& r : m_Folds)
			{
				if (r.startLine != line) continue;
				Color tri = { 0.65f, 0.65f, 0.68f, 1.0f };
				const float cx = m_vpX + 12.0f;
				const float cy = y + m_LineHeight * 0.5f;
				const float sz = 5.0f;
				if (r.collapsed)
				{
					m_Renderer->drawRect(cx - 2, cy - sz, 2, sz * 2, tri);
					m_Renderer->drawRect(cx, cy - sz, 2, 2, tri);
					m_Renderer->drawRect(cx, cy + sz - 2, 2, 2, tri);
					m_Renderer->drawRect(cx, cy - 1, sz, 2, tri);
				}
				else
				{
					m_Renderer->drawRect(cx - 2, cy - 2, sz * 2, 2, tri);
					m_Renderer->drawRect(cx - 1, cy, 2, 2, tri);
					m_Renderer->drawRect(cx + 1, cy + 2, 2, 2, tri);
				}
				break;
			}

			{
				auto it = m_Breakpoints.find(t.path);
				if (it != m_Breakpoints.end() && it->second.count(line + 1))
				{
					m_Renderer->drawRect(m_vpX + m_GutterWidth - 18.0f, y + m_LineHeight * 0.5f - 4.0f, 8.0f, 8.0f, { 0.9f, 0.15f, 0.15f, 1.0f });
				}
			}

			{
				if (!m_ExecFullname.empty() && tabNorm == m_ExecFullname && (line + 1) == m_ExecLine)
				{
					m_Renderer->drawRect(m_vpX, y, m_vpX + m_GutterWidth - m_vpX, m_LineHeight, { 0.9f, 0.7f, 0.0f, 0.55f });
				}
			}

			std::u32string tmpNum;
			std::u32string_view numView;
			float w = 0.0f;
			if (useNumberCache)
			{
				numView = m_GutterLineText[static_cast<size_t>(line + 1)];
				w = m_GutterLineWidth[static_cast<size_t>(line + 1)];
			}
			else
			{
				tmpNum = utf8_to_u32(std::to_string(line + 1));
				w = m_Renderer->measureText(tmpNum, m_CharScale);
				numView = tmpNum;
			}
			const bool isCurrentLine = (line == t.selection.active().line);

			if (isCurrentLine)
			{
				const Color neonCyan{ 0.0f, 0.9f, 1.0f, 1.0f };
				m_Renderer->drawText(numView, m_vpX + m_GutterWidth - w - 8.0f, y + numberPadY, m_CharScale, neonCyan);
			}
			else
			{
				m_Renderer->drawText(numView, m_vpX + m_GutterWidth - w - 8.0f, y + numberPadY, m_CharScale, m_Theme.gutterText);
			}
		}
	}

	void CodeEditor::drawCursor(Tab& t, float textX, float textY, float textH)
	{
		const Position c = t.selection.active();
		const float y = textY + static_cast<float>(c.line) * m_LineHeight - static_cast<float>(t.scrollY);
		if (y + m_LineHeight < textY)	return;
		if (y > textY + textH)			return;

		const float x = textX + colToX(t, c.line, c.col) - static_cast<float>(t.scrollX);

		const std::u32string composition = ImeInput::Composition();
		if (!composition.empty())
		{
			const float w = codeRenderer()->measureText(composition, m_CharScale);
			m_Renderer->drawRect(x, y, w, m_LineHeight, m_Theme.bg);
			m_Renderer->drawRect(x, y + m_LineHeight - 1.5f * m_DpiScale, w, 1.5f * m_DpiScale, m_Theme.cursor);
			codeRenderer()->drawText(composition, x, y, m_CharScale, m_Theme.text);
			return;
		}

		if (!m_CursorVisible) return;

		const float cursorW = 2.0f * m_DpiScale;
		for (int i = 3; i >= 1; --i)
		{
			const Color glow{ 0.0f, 0.9f, 1.0f, 0.08f };
			m_Renderer->drawRect(x - i * 1.5f * m_DpiScale, y, cursorW + i * 3.0f * m_DpiScale, m_LineHeight, glow);
		}
		m_Renderer->drawRect(x, y, cursorW, m_LineHeight, m_Theme.cursor);
	}

	void CodeEditor::drawScrollBars(Tab& t)
	{
		m_Renderer->drawRect(
			static_cast<float>(t.vbar.trackX()),
			static_cast<float>(t.vbar.trackY()),
			static_cast<float>(t.vbar.trackW()),
			static_cast<float>(t.vbar.trackH()),
			m_Theme.scrollTrack);
		m_Renderer->drawRect(
			static_cast<float>(t.vbar.trackX()),
			static_cast<float>(t.vbar.trackY() + t.vbar.thumbPos()),
			static_cast<float>(t.vbar.trackW()),
			static_cast<float>(t.vbar.thumbLen()),
			m_Theme.scrollThumb);

		m_Renderer->drawRect(
			static_cast<float>(t.hbar.trackX()),
			static_cast<float>(t.hbar.trackY()),
			static_cast<float>(t.hbar.trackW()),
			static_cast<float>(t.hbar.trackH()),
			m_Theme.scrollTrack);
		m_Renderer->drawRect(
			static_cast<float>(t.hbar.trackX() + t.hbar.thumbPos()),
			static_cast<float>(t.hbar.trackY()),
			static_cast<float>(t.hbar.thumbLen()),
			static_cast<float>(t.hbar.trackH()),
			m_Theme.scrollThumb);
	}
	
	void CodeEditor::drawCompletionPopup(Tab& t, float textX, float textY, float textH)
	{
		(void)t; (void)textX; (void)textY; (void)textH;
		if (!m_Comp.active || m_Comp.items.empty()) return;
		if (!m_Renderer) return;

		constexpr float rowH = 20.0f;
		constexpr float padX = 8.0f;
		constexpr float popupW = 260.0f;
		constexpr int   maxRows = 12;

		const int n = static_cast<int>(m_Comp.items.size());
		const int rows = std::min(n, maxRows);

		int first = 0;
		if (m_Comp.selected >= maxRows)
			first = m_Comp.selected - maxRows + 1;
		if (first > n - maxRows) first = std::max(0, n - maxRows);

		const float popupH = rows * rowH + 4.0f;

		float px = m_Comp.popupX;
		float py = m_Comp.popupY;
		if (py + popupH > m_vpY + m_vpH)
			py = m_Comp.popupY - m_LineHeight - popupH;

		if (px + popupW > m_vpX + m_vpW)
			px = m_vpX + m_vpW - popupW - 2.0f;

		const bool contrast = ThemeManager::GetCurrentTheme() == Theme::Contrast;
		Color bg = contrast ? Color { 0.020f, 0.020f, 0.020f, 0.98f } : Color { 0.15f, 0.15f, 0.17f, 0.97f };
		Color border = contrast ? Color { 0.600f, 0.600f, 0.650f, 1.0f } : Color { 0.30f, 0.30f, 0.34f, 1.0f };
		Color selBg = contrast ? Color { 0.106f, 0.310f, 0.780f, 1.0f } : Color { 0.22f, 0.36f, 0.55f, 1.0f };
		Color detailColor = contrast ? Color { 0.780f, 0.780f, 0.800f, 1.0f } : Color { 0.55f, 0.55f, 0.55f, 1.0f };

		m_Renderer->drawRect(px - 1, py - 1, popupW + 2, popupH + 2, border);
		m_Renderer->drawRect(px, py, popupW, popupH, bg);

		for (int i = 0; i < rows; ++i)
		{
			const int idx = first + i;
			if (idx >= n) break;

			const float ry = py + 2.0f + i * rowH;

			if (idx == m_Comp.selected)
				m_Renderer->drawRect(px + 1, ry, popupW - 2, rowH, selBg);

			const auto& item = m_Comp.items[idx];

			Color nameColor;
			switch (item.kind)
			{
			case CompletionKind::Keyword:
			case CompletionKind::Control:	nameColor = { 0.78f, 0.44f, 0.85f, 1.0f }; break;
			case CompletionKind::Type:		nameColor = { 0.30f, 0.79f, 0.78f, 1.0f }; break;
			case CompletionKind::Function:	nameColor = { 0.86f, 0.86f, 0.66f, 1.0f }; break;
			case CompletionKind::Class:
			case CompletionKind::Struct:
			case CompletionKind::Enum:		nameColor = { 0.30f, 0.79f, 0.78f, 1.0f }; break;
			case CompletionKind::Namespace:	nameColor = { 0.85f, 0.85f, 0.85f, 1.0f }; break;
			case CompletionKind::EnumValue:	nameColor = { 0.71f, 0.80f, 0.66f, 1.0f }; break;
			default:						nameColor = { 0.90f, 0.90f, 0.90f, 1.0f }; break;
			}

			m_Renderer->drawText(item.label, px + padX, ry + 3.0f, 1.0f, nameColor, FontStyle::Regular);

			if (!item.detail.empty())
			{
				const float labelW = m_Renderer->measureText(item.label, 1.0f);
				const float detailX = px + padX + labelW + 12.0f;

				const float detailW = m_Renderer->measureText(item.detail, 1.0f);
				if (detailX + detailW < px + popupW - 4.0f)
				{
					m_Renderer->drawText(item.detail, detailX, ry + 3.0f, 1.0f, detailColor, FontStyle::Regular);
				}
			}
		}

		if (n > maxRows)
		{
			const float trackW = 4.0f;
			const float trackX = px + popupW - trackW - 2.0f;
			const float trackY = py + 2.0f;
			const float trackH = rows * rowH;

			m_Renderer->drawRect(trackX, trackY, trackW, trackH, { 0.20f, 0.20f, 0.22f, 0.5f });

			const float thumbH = std::max(20.0f, trackH * static_cast<float>(rows) / n);
			const float t = (n > rows) ? static_cast<float>(first) / (n - rows) : 0.0f;
			const float thumbY = trackY + t * (trackH - thumbH);

			m_Renderer->drawRect(trackX, thumbY, trackW, thumbH, { 0.45f, 0.45f, 0.50f, 0.9f });
		}
	}

	void CodeEditor::drawReferenceHighlights(Tab& t, float textX, float textY, float textW, float textH)
	{
		(void)textW;
		if (!m_RefHighlight.active) return;

		const Color hl { 0.28f, 0.28f, 0.32f, 0.85f };

		for (const auto& [line, range] : m_RefHighlight.occurrences)
		{
			const float y = textY + static_cast<float>(line) * m_LineHeight - static_cast<float>(t.scrollY);
			if (y + m_LineHeight < textY) continue;
			if (y > textY + textH) break;

			const float x0 = textX + colToX(t, line, range.first) - static_cast<float>(t.scrollX);
			const float x1 = textX + colToX(t, line, range.second) - static_cast<float>(t.scrollX);

			if (x1 > x0)
				m_Renderer->drawRect(x0, y, x1 - x0, m_LineHeight, hl);
		}
	}

	void CodeEditor::drawSearchHighlights(Tab& t, float textX, float textY, float textW, float textH)
	{
		(void)textW;
		if (!m_Search.active || m_Search.matches.empty()) return;

		const Color matchColor { 0.55f, 0.45f, 0.15f, 0.55f };
		const Color currentColor { 0.85f, 0.55f, 0.10f, 0.85f };

		for (int i = 0; i < (int)m_Search.matches.size(); ++i)
		{
			const auto& m = m_Search.matches[i];
			if (m.line < 0 || m.line >= t.buffer.lineCount()) continue;

			const float y = textY + (float)m.line * m_LineHeight - (float)t.scrollY;
			if (y + m_LineHeight < textY) continue;
			if (y > textY + textH) break;

			const float x0 = textX + colToX(t, m.line, m.col) - (float)t.scrollX;
			const float x1 = textX + colToX(t, m.line, m.col + m.len) - (float)t.scrollX;

			const Color c = (i == m_Search.currentMatch) ? currentColor : matchColor;
			if (x1 > x0)
				m_Renderer->drawRect(x0, y, x1 - x0, m_LineHeight, c);
		}
	}

	void CodeEditor::drawSearchBtn(float x, float y, float w, float h, std::u32string_view label, bool active)
	{
		const Color bg = active ? Color { 0.30f, 0.50f, 0.80f, 1.0f } : Color { 0.25f, 0.25f, 0.28f, 1.0f };
		const Color fg { 0.90f, 0.90f, 0.90f, 1.0f };

		m_Renderer->drawRect(x, y, w, h, bg);

		const float tw = m_Renderer->measureText(label, 1.0f);
		m_Renderer->drawText(label, x + (w - tw) * 0.5f, y + (h - m_LineHeight) * 0.5f + 1.0f, 1.0f, fg, FontStyle::Regular);
	}

	void CodeEditor::drawSearchPanel(Tab& t)
	{
		(void)t;
		if (!m_Search.active) return;
		if (!m_Renderer) return;

		const nlohmann::json& j = LanguageManager::GetText();
	
		constexpr float panelW = 640.0f;
		const float panelH = m_Search.replaceMode ? 74.0f : 46.0f;
		const float panelX = m_vpX + (m_vpW - panelW) * 0.5f;
		const float panelY = m_vpY + m_vpH - panelH - 24.0f;
	
		m_Search.panelX = panelX;
		m_Search.panelY = panelY;
		m_Search.panelW = panelW;
		m_Search.panelH = panelH;
	
		m_Renderer->drawRect(panelX - 1, panelY - 1, panelW + 2, panelH + 2, { 0.30f, 0.30f, 0.34f, 1.0f });
		m_Renderer->drawRect(panelX, panelY, panelW, panelH, { 0.18f, 0.18f, 0.20f, 0.98f });
	
		constexpr float padX = 10.0f;
		constexpr float rowH = 22.0f;
		constexpr float inputH = 22.0f;
		constexpr float labelW = 44.0f;
		constexpr float btnSize = 22.0f;
		constexpr float btnGap = 4.0f;
		const float inputY0 = panelY + 10.0f;
		const float inputY1 = inputY0 + rowH + 6.0f;
	
		const float inputX = panelX + padX + labelW;
		const float buttonsW = btnSize * 6 + btnGap * 5 + 8.0f;
		const float inputW = panelW - padX * 2 - labelW - buttonsW;
	
		m_Search.queryBoxX = inputX;
		m_Search.queryBoxY = inputY0;
		m_Search.queryBoxW = inputW;
		m_Search.queryBoxH = inputH;
	
		m_Search.replaceBoxX = inputX;
		m_Search.replaceBoxY = inputY1;
		m_Search.replaceBoxW = inputW;
		m_Search.replaceBoxH = inputH;
	
		m_Search.btnSize = btnSize;
		m_Search.btnY = inputY0 + (inputH - btnSize) * 0.5f;
	
		float bx = panelX + panelW - padX - btnSize;
		m_Search.closeBtnX = bx;
		m_Search.closeBtnY = m_Search.btnY;
		bx -= btnSize + btnGap; m_Search.nextBtnX = bx;
		bx -= btnSize + btnGap; m_Search.prevBtnX = bx;
		bx -= btnSize + btnGap; m_Search.patternBtnX = bx;
		bx -= btnSize + btnGap; m_Search.wordBtnX = bx;
		bx -= btnSize + btnGap; m_Search.caseBtnX = bx;
	
		const float textY0 = inputY0 + (inputH - m_LineHeight) * 0.5f;
		const float textY1 = inputY1 + (inputH - m_LineHeight) * 0.5f;
	
		m_Renderer->drawText(utf8_to_u32(j.value("Find", "Find")), panelX + padX, textY0, 1.0f, m_Theme.text, FontStyle::Regular);
		if (m_Search.replaceMode)
			m_Renderer->drawText(utf8_to_u32(j.value("Replace", "Replace")), panelX + padX, textY1, 1.0f, m_Theme.text, FontStyle::Regular);
	
		auto drawInputBox = [&](float ix, float iy, float iw, float ih,
			const std::u32string& text, int cursor, bool focused)
			{
				const Color boxBg{ 0.10f, 0.10f, 0.12f, 1.0f };
				const Color border = focused ? Color{ 0.35f, 0.60f, 0.95f, 1.0f } : Color{ 0.25f, 0.25f, 0.28f, 1.0f };
	
				m_Renderer->drawRect(ix, iy, iw, ih, border);
				m_Renderer->drawRect(ix + 1, iy + 1, iw - 2, ih - 2, boxBg);
	
				const float ty = iy + (ih - m_LineHeight) * 0.5f;
				m_Renderer->drawText(text, ix + 6.0f, ty, 1.0f, m_Theme.text, FontStyle::Regular);
	
				if (focused && m_CursorVisible)
				{
					const float cw = m_Renderer->measureText(std::u32string_view(text).substr(0, cursor), 1.0f);
					m_Renderer->drawRect(ix + 6.0f + cw, iy + 3.0f, 1.5f, ih - 6.0f, m_Theme.cursor);
				}
			};
	
		drawInputBox(m_Search.queryBoxX, m_Search.queryBoxY, m_Search.queryBoxW, m_Search.queryBoxH, m_Search.query, m_Search.queryCursor, m_Search.focusedField == 0);
	
		if (m_Search.replaceMode)
			drawInputBox(m_Search.replaceBoxX, m_Search.replaceBoxY, m_Search.replaceBoxW, m_Search.replaceBoxH, m_Search.replaceText, m_Search.replaceCursor, m_Search.focusedField == 1);
	
		drawSearchBtn(m_Search.closeBtnX, m_Search.closeBtnY, btnSize, btnSize, U"×", false);
		drawSearchBtn(m_Search.nextBtnX, m_Search.btnY, btnSize, btnSize, U"↓", false);
		drawSearchBtn(m_Search.prevBtnX, m_Search.btnY, btnSize, btnSize, U"↑", false);
		drawSearchBtn(m_Search.patternBtnX, m_Search.btnY, btnSize, btnSize, U".*", m_Search.usePattern);
		drawSearchBtn(m_Search.wordBtnX, m_Search.btnY, btnSize, btnSize, U"W", m_Search.wholeWord);
		drawSearchBtn(m_Search.caseBtnX, m_Search.btnY, btnSize, btnSize, U"Aa", m_Search.caseSensitive);
	
		if (m_Search.replaceMode)
		{
			constexpr float repW = 65.0f;
			constexpr float allW = 80.0f;
			const float repY = inputY1 + 1.0f;
			const float repH = inputH - 2.0f;
	
			float rbx = panelX + panelW - padX - allW;
			m_Search.replaceAllBtnX = rbx;
			drawSearchBtn(rbx, repY, allW, repH, utf8_to_u32(j.value("ReplaceAll", "Replace All")), false);
	
			rbx -= repW + 8.0f;
			m_Search.replaceBtnX = rbx;
			drawSearchBtn(rbx, repY, repW, repH, utf8_to_u32(j.value("Replace", "Replace")), false);
		}
	
		const int total = (int)m_Search.matches.size();
		const int cur = (total > 0) ? (m_Search.currentMatch + 1) : 0;
	
		std::u32string counter = utf8_to_u32(std::to_string(cur) + " / " + std::to_string(total));
	
		const float counterW = m_Renderer->measureText(counter, 1.0f);
		const float counterX = m_Search.queryBoxX + m_Search.queryBoxW - counterW - 6.0f;
	
		if (total == 0 && !m_Search.query.empty())
			m_Renderer->drawText(counter, counterX, textY0, 1.0f, Color { 0.90f, 0.40f, 0.40f, 1.0f }, FontStyle::Regular);
		else
			m_Renderer->drawText(counter, counterX, textY0, 1.0f, m_Theme.gutterText, FontStyle::Regular);
	}

	void CodeEditor::drawInputPopup()
	{
		if (m_InputPopup.mode == InputPopupMode::None) return;

		const float px = m_InputPopup.x;
		const float py = m_InputPopup.y;
		const float pw = m_InputPopup.w;
		constexpr float rowH = 24.0f;
		constexpr int   maxRows = 8;

		const int n = static_cast<int>(m_InputPopup.matches.size());
		const int rows = (m_InputPopup.mode == InputPopupMode::GoToSymbol)
			? std::min(n, maxRows) : 0;
		const float ph = 36.0f + rows * rowH + 4.0f;

		Color bg{ 0.16f, 0.16f, 0.18f, 0.98f };
		Color border{ 0.35f, 0.35f, 0.40f, 1.0f };
		Color selBg{ 0.22f, 0.36f, 0.55f, 1.0f };
		Color text{ 0.92f, 0.92f, 0.92f, 1.0f };
		Color dim{ 0.55f, 0.55f, 0.55f, 1.0f };

		m_Renderer->drawRect(px - 1, py - 1, pw + 2, ph + 2, border);
		m_Renderer->drawRect(px, py, pw, ph, bg);

		const nlohmann::json& j = LanguageManager::GetText();

		std::u32string shown = m_InputPopup.text;
		if (m_InputPopup.mode == InputPopupMode::GoToLine && shown.empty())
			shown = utf8_to_u32(j.value("Line number...", "Line number..."));
		if (m_InputPopup.mode == InputPopupMode::GoToSymbol && shown.empty())
			shown = utf8_to_u32(j.value("Symbol name...", "Symbol name..."));

		m_Renderer->drawText(shown, px + 10, py + 8, m_CharScale,
			m_InputPopup.text.empty() ? dim : text);

		if (m_InputPopup.mode != InputPopupMode::None)
		{
			const float textW = m_Renderer->measureText(m_InputPopup.text, m_CharScale);
			m_Renderer->drawRect(px + 10 + textW, py + 6, 2.0f, m_Renderer->lineHeight(m_CharScale), { 0.9f, 0.9f, 0.9f, 1.0f });
		}

		int first = 0;
		if (m_InputPopup.selected >= maxRows)
			first = m_InputPopup.selected - maxRows + 1;

		for (int i = 0; i < rows; ++i)
		{
			const int idx = first + i;
			if (idx >= n) break;

			const float ry = py + 36.0f + i * rowH;
			if (idx == m_InputPopup.selected)
				m_Renderer->drawRect(px + 1, ry, pw - 2, rowH, selBg);

			const auto& m = m_InputPopup.matches[idx];
			m_Renderer->drawText(m.name, px + 12, ry + 4, m_CharScale, text);

			if (!m.typeName.empty())
			{
				const float nw = m_Renderer->measureText(m.name, m_CharScale);
				m_Renderer->drawText(m.typeName, px + 12 + nw + 12, ry + 4, m_CharScale, dim);
			}

			const std::u32string ln = utf8_to_u32(std::to_string(m.line + 1));
			const float lw = m_Renderer->measureText(ln, m_CharScale);
			m_Renderer->drawText(ln, px + pw - lw - 12, ry + 4, m_CharScale, dim);
		}
	}

	void CodeEditor::drawRefPanel()
	{
		if (!m_RefPanel.active) return;

		const float panelY = m_vpY + m_vpH - m_RefPanel.h;
		const float panelH = m_RefPanel.h;
		const float panelX = m_vpX;
		const float panelW = m_vpW;

		Color bg { 0.13f, 0.13f, 0.15f, 0.98f };
		Color border { 0.30f, 0.30f, 0.34f, 1.0f };
		Color selBg { 0.22f, 0.36f, 0.55f, 1.0f };
		Color text { 0.90f, 0.90f, 0.90f, 1.0f };
		Color dim { 0.55f, 0.55f, 0.55f, 1.0f };

		m_Renderer->drawRect(panelX, panelY, panelW, 1, border);
		m_Renderer->drawRect(panelX, panelY + 1, panelW, panelH - 1, bg);

		std::u32string title = U"References to ";
		title += m_RefPanel.word;
		title += U"  (";
		title += utf8_to_u32(std::to_string(m_RefPanel.items.size()));
		title += U")";
		m_Renderer->drawText(title, panelX + 12, panelY + 8, m_CharScale, text);

		constexpr float rowH = 20.0f;
		const float listY = panelY + 32.0f;
		const int maxRows = static_cast<int>((panelH - 36.0f) / rowH);
		const int n = static_cast<int>(m_RefPanel.items.size());

		int first = 0;
		if (m_RefPanel.selected >= maxRows)
			first = m_RefPanel.selected - maxRows + 1;

		for (int i = 0; i < maxRows; ++i)
		{
			const int idx = first + i;
			if (idx >= n) break;

			const float ry = listY + i * rowH;
			if (idx == m_RefPanel.selected)
				m_Renderer->drawRect(panelX + 1, ry, panelW - 2, rowH, selBg);

			const auto& it = m_RefPanel.items[idx];
			const std::u32string ln = utf8_to_u32(std::to_string(it.line + 1));
			const float lw = m_Renderer->measureText(ln, m_CharScale);

			m_Renderer->drawText(ln, panelX + 12, ry + 2, m_CharScale, dim);

			m_Renderer->drawText(it.preview, panelX + 12 + lw + 16, ry + 2, m_CharScale, text);
		}
	}

}
