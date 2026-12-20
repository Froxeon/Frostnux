#include "fxpch.h"
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "ErrorListPanel.h"
#include "TextRenderer.h"
#include "DockSystem.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Core/KeyCodes.h"
#include "Frostnux/Events/KeyEvent.h"
#include "Frostnux/Managers/Theme.h"
#include <GLFW/glfw3.h>

namespace Frostnux {

	static float RowH() { return std::max(20.0f, TextRenderer::Get().GetTextHeight() + 6.0f); }
	static float FilterH() { return std::max(26.0f, TextRenderer::Get().GetTextHeight() + 8.0f); }
	static float HeaderH() { return std::max(22.0f, TextRenderer::Get().GetTextHeight() + 6.0f); }
	static constexpr float kSevW = 22.0f;
	static constexpr float kLocW = 210.0f;
	static constexpr float kLineW = 56.0f;
	static constexpr float kIndent = 14.0f;

	static constexpr float kFilterBarContrast = 0.060f;
	static constexpr float kFilterBarDark = 0.20f;
	static constexpr float kFilterBarLight = 0.90f;
	static constexpr float kHeaderBarContrast = 0.060f;
	static constexpr float kHeaderBarDark = 0.18f;
	static constexpr float kHeaderBarLight = 0.93f;
	static constexpr float kRowHoverDark = 0.24f;
	static constexpr float kRowHoverLight = 0.86f;
	static constexpr float kContentContrast = 0.020f;
	static constexpr float kContentDark = 0.16f;
	static constexpr float kContentLight = 0.98f;
	static constexpr float kBarLift = 0.03f;
	static constexpr float kHeaderLift = 0.02f;
	static constexpr float kHeaderInkContrast = 0.900f;
	static constexpr float kHeaderInkNormal = 0.72f;
	static constexpr float kChipRadius = 4.0f;
	static constexpr float kRowRadius = 2.0f;
	static constexpr float kChipPaddingX = 8.0f;
	static constexpr float kChipGap = 6.0f;
	static constexpr float kChipTextInk = 0.78f;
	static constexpr float kSummaryInk = 0.70f;
	static constexpr float kMessageInk = 0.90f;
	static constexpr float kChildAlpha = 0.72f;
	static constexpr float kLocationInk = 0.66f;
	static constexpr float kTooltipDelay = 0.45f;

	struct SeverityColor
	{
		float r;
		float g;
		float b;
	};

	static SeverityColor SeverityColorOf(DiagnosticSeverity severity)
	{
		switch (severity)
		{
		case DiagnosticSeverity::Warning: return { 0.95f, 0.75f, 0.30f };
		case DiagnosticSeverity::Note:    return { 0.60f, 0.80f, 1.00f };
		default:                          return { 0.95f, 0.40f, 0.40f };
		}
	}

	static float FilterBarTint()
	{
		if (ThemeManager::IsContrastTheme()) return kFilterBarContrast;
		return ThemeManager::IsDarkTheme() ? kFilterBarDark : kFilterBarLight;
	}

	static float HeaderBarTint()
	{
		if (ThemeManager::IsContrastTheme()) return kHeaderBarContrast;
		return ThemeManager::IsDarkTheme() ? kHeaderBarDark : kHeaderBarLight;
	}

	static float ContentTint()
	{
		if (ThemeManager::IsContrastTheme()) return kContentContrast;
		return ThemeManager::IsDarkTheme() ? kContentDark : kContentLight;
	}

	ErrorListPanel::ErrorListPanel(const std::string& name) : uiWindow(name) {}

	void ErrorListPanel::Clear()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Diagnostics.clear();
		m_ErrorCount = 0;
		m_WarnCount = 0;
		m_ScrollY = 0.0f;
		m_Selected = -1;
		m_CacheDirty = true;
		m_Dirty = true;
	}

	void ErrorListPanel::AppendDiagnostics(const std::vector<Diagnostic>& diags)
	{
		if (diags.empty()) return;

		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Diagnostics.reserve(m_Diagnostics.size() + diags.size());
		m_Diagnostics.insert(m_Diagnostics.end(), diags.begin(), diags.end());

		for (const auto& d : diags)
		{
			if (d.severity == DiagnosticSeverity::Error) ++m_ErrorCount;
			else if (d.severity == DiagnosticSeverity::Warning) ++m_WarnCount;
		}

		m_Dirty = true;
	}

	void ErrorListPanel::SetDiagnostics(const std::vector<Diagnostic>& diags)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Diagnostics = diags;
		m_ErrorCount = 0;
		m_WarnCount = 0;

		for (const auto& d : m_Diagnostics)
		{
			if (d.severity == DiagnosticSeverity::Error) ++m_ErrorCount;
			else if (d.severity == DiagnosticSeverity::Warning) ++m_WarnCount;
		}

		m_Selected = -1;
		m_ScrollY = 0.0f;
		m_CacheDirty = true;
		m_Dirty = true;
	}
	int ErrorListPanel::GetErrorCount() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_ErrorCount;
	}

	int ErrorListPanel::GetWarningCount() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_WarnCount;
	}

	void ErrorListPanel::OnUpdate(float deltaTime)
	{
		uiWindow::OnUpdate(deltaTime);
	}

	void ErrorListPanel::RebuildView()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);

		m_View.clear();
		for (const auto& d : m_Diagnostics)
		{
			if (m_Filter == Filter::Errors && d.severity != DiagnosticSeverity::Error) continue;
			if (m_Filter == Filter::Warnings && d.severity != DiagnosticSeverity::Warning) continue;
			m_View.push_back(d);
		}

		auto rank = [](DiagnosticSeverity s)
			{
				if (s == DiagnosticSeverity::Error) return 0;
				if (s == DiagnosticSeverity::Warning) return 1;
				return 2;
			};

		std::stable_sort(m_View.begin(), m_View.end(), [&](const Diagnostic& a, const Diagnostic& b)
			{
				if (m_GroupByProject && a.project != b.project)
					return a.project < b.project;

				int cmp = 0;
				if (m_SortKey == SortKey::Severity)
					cmp = rank(a.severity) - rank(b.severity);
				else if (m_SortKey == SortKey::File)
					cmp = a.file.filename().string().compare(b.file.filename().string());
				else
					cmp = a.line - b.line;

				if (cmp != 0) return m_SortAsc ? cmp < 0 : cmp > 0;

				if (a.file != b.file) return a.file.string() < b.file.string();
				if (a.line != b.line) return a.line < b.line;
				return a.column < b.column;
			});

		m_Dirty = false;
		m_CacheDirty = true;

		if (m_Selected >= static_cast<int>(m_View.size()))
			m_Selected = static_cast<int>(m_View.size()) - 1;
	}

	void ErrorListPanel::EnsureDisplayCache(float descW)
	{
		if (!m_CacheDirty && std::abs(m_CacheDescW - descW) < 0.5f) return;

		m_MsgCache.clear();
		m_FileCache.clear();
		m_LineCache.clear();
		m_MsgCache.reserve(m_View.size());
		m_FileCache.reserve(m_View.size());
		m_LineCache.reserve(m_View.size());

		for (const auto& d : m_View)
		{
			m_MsgCache.push_back(FitText(d.message, descW));
			m_FileCache.push_back(FitText(d.file.filename().string(), kLocW - 8.0f));
			m_LineCache.push_back(std::to_string(d.line));
		}

		m_CacheDescW = descW;
		m_CacheDirty = false;
	}

	std::string ErrorListPanel::FitText(const std::string& text, float maxWidth) const
	{
		if (maxWidth <= 8.0f) return {};

		auto& tr = TextRenderer::Get();
		if (tr.GetTextWidth(text) <= maxWidth) return text;

		std::string out = text;
		while (!out.empty() && tr.GetTextWidth(out + "...") > maxWidth)
			out.pop_back();

		return out.empty() ? std::string{} : out + "...";
	}

	void ErrorListPanel::DrawFilterBar(float x, float y, float w)
	{
		const float barTint = FilterBarTint();
		Renderer2D::DrawRoundedQuad(x, y, w, FilterH(), 0.0f, barTint, barTint, std::min(barTint + kBarLift, 1.0f), 1.0f);

		static const char* kLabels[3] = { "All", "Errors", "Warnings" };
		m_FilterHits.clear();

		const float chipTop = y + 4.0f;
		const float chipHeight = FilterH() - 8.0f;

		float chipX = x + kChipPaddingX;
		for (int i = 0; i < 3; ++i)
		{
			const float textWidth = TextRenderer::Get().GetTextWidth(kLabels[i]);
			const float chipWidth = textWidth + kChipPaddingX * 2;
			const bool active = (static_cast<int>(m_Filter) == i);
			const bool hovered = (m_MouseX >= chipX && m_MouseX <= chipX + chipWidth &&
				m_MouseY >= chipTop && m_MouseY <= chipTop + chipHeight);

			if (active)
				Renderer2D::DrawRoundedQuad(chipX, chipTop, chipWidth, chipHeight, kChipRadius, 0.0f, 0.62f, 0.85f, 1.0f);
			else if (hovered)
				Renderer2D::DrawRoundedQuad(chipX, chipTop, chipWidth, chipHeight, kChipRadius, 0.28f, 0.28f, 0.32f, 1.0f);

			const float textY = y + (FilterH() - TextRenderer::Get().GetTextHeight()) * 0.5f;
			if (active)
				TextRenderer::Get().DrawTextUTF8(kLabels[i], chipX + kChipPaddingX, textY, 1.0f, 1.0f, 1.0f, 1.0f);
			else
				TextRenderer::Get().DrawTextUTF8(kLabels[i], chipX + kChipPaddingX, textY, kChipTextInk, kChipTextInk, kChipTextInk + 0.02f, 1.0f);

			m_FilterHits.push_back({ chipX, chipTop, chipWidth, chipHeight, i });
			chipX += chipWidth + kChipGap;
		}

		const std::string summary = std::to_string(GetErrorCount()) + " error(s), " + std::to_string(GetWarningCount()) + " warning(s)";
		const float summaryWidth = TextRenderer::Get().GetTextWidth(summary);
		const float summaryY = y + (FilterH() - TextRenderer::Get().GetTextHeight()) * 0.5f;
		TextRenderer::Get().DrawTextUTF8(summary, x + w - summaryWidth - 10.0f, summaryY, kSummaryInk, kSummaryInk, kSummaryInk + 0.02f, 1.0f);
	}

	void ErrorListPanel::DrawHeader(float x, float y, float w)
	{
		const float barTint = HeaderBarTint();
		Renderer2D::DrawRoundedQuad(x, y, w, HeaderH(), 0.0f, barTint, barTint, std::min(barTint + kHeaderLift, 1.0f), 1.0f);

		const float ink = ThemeManager::IsContrastTheme() ? kHeaderInkContrast : kHeaderInkNormal;

		const float descX = x + kSevW + 6.0f;
		const float locX = x + w - kLineW - kLocW - 8.0f;
		const float lineX = x + w - kLineW - 4.0f;
		const float ty = y + (HeaderH() - TextRenderer::Get().GetTextHeight()) * 0.5f;

		auto arrow = [&](SortKey key) -> std::string
			{
				if (m_SortKey != key) return {};
				return m_SortAsc ? " v" : " ^";
			};

		m_HeaderHits.clear();

		auto drawHeading = [&](const std::string& label, SortKey key, float columnX)
			{
				TextRenderer::Get().DrawTextUTF8(label + arrow(key), columnX, ty, ink, ink, std::min(ink + kBarLift, 1.0f), 1.0f);
			};

		drawHeading("Description", SortKey::Severity, descX);
		drawHeading("File", SortKey::File, locX);
		drawHeading("Line", SortKey::Line, lineX);

		m_HeaderHits.push_back({ descX, y, locX - descX, HeaderH(), static_cast<int>(SortKey::Severity) });
		m_HeaderHits.push_back({ locX, y, lineX - locX, HeaderH(), static_cast<int>(SortKey::File) });
		m_HeaderHits.push_back({ lineX, y, kLineW, HeaderH(), static_cast<int>(SortKey::Line) });
	}

	void ErrorListPanel::DrawRows(float x, float y, float w, float h)
	{
		const bool isDark = ThemeManager::IsDarkTheme();
		const float descX = x + kSevW + 6.0f;
		const float locX = x + w - kLineW - kLocW - 8.0f;
		const float lineX = x + w - kLineW - 4.0f;
		const float descW = locX - descX - 8.0f;

		EnsureDisplayCache(descW);

		const float totalH = static_cast<float>(m_View.size()) * RowH();
		m_MaxScroll = std::max(0.0f, totalH - h);
		m_ScrollY = std::clamp(m_ScrollY, 0.0f, m_MaxScroll);

		m_Rows.clear();
		m_Rows.reserve(std::min<size_t>(m_View.size(), static_cast<size_t>(h / RowH()) + 2));

		const float rowHeight = RowH();
		const float hoverTint = isDark ? kRowHoverDark : kRowHoverLight;

		float rowY = y - m_ScrollY;
		for (int i = 0; i < static_cast<int>(m_View.size()); ++i)
		{
			const Diagnostic& d = m_View[i];
			const float currentY = rowY;
			rowY += rowHeight;

			if (currentY + rowHeight < y || currentY > y + h) continue;

			const bool isChild = (d.severity == DiagnosticSeverity::Note && i > 0 && m_View[i - 1].file == d.file);
			const bool hovered = (m_MouseX >= x && m_MouseX <= x + w && m_MouseY >= currentY && m_MouseY <= currentY + rowHeight);

			if (i == m_Selected)
				Renderer2D::DrawRoundedQuad(x, currentY, w, rowHeight, kRowRadius, 0.10f, 0.42f, 0.68f, 1.0f);
			else if (hovered)
				Renderer2D::DrawRoundedQuad(x, currentY, w, rowHeight, kRowRadius, hoverTint, hoverTint, std::min(hoverTint + kBarLift, 1.0f), 1.0f);

			const SeverityColor dot = SeverityColorOf(d.severity);

			const float indentStep = isChild ? kIndent : 0.0f;
			const float dotSide = 6.0f;
			const float dotCenterY = currentY + rowHeight * 0.5f - dotSide * 0.5f;
			const float dotX = x + 8.0f + indentStep;
			Renderer2D::DrawRoundedQuad(dotX, dotCenterY, dotSide, dotSide, dotSide * 0.5f, dot.r, dot.g, dot.b, 1.0f);

			const float textY = currentY + (rowHeight - TextRenderer::Get().GetTextHeight()) * 0.5f;
			const float textX = descX + indentStep;

			TextRenderer::Get().DrawTextUTF8(m_MsgCache[i], textX, textY, kMessageInk, kMessageInk, kMessageInk, isChild ? kChildAlpha : 1.0f);
			TextRenderer::Get().DrawTextUTF8(m_FileCache[i], locX, textY, kLocationInk, kLocationInk + 0.10f, kLocationInk + 0.20f, 1.0f);
			TextRenderer::Get().DrawTextUTF8(m_LineCache[i], lineX, textY, kLocationInk, kLocationInk + 0.10f, kLocationInk + 0.20f, 1.0f);

			m_Rows.push_back({ x, currentY, w, rowHeight, i });
		}
	}

	void ErrorListPanel::DrawTooltip()
	{
		int hoverIndex = -1;
		for (int i = 0; i < static_cast<int>(m_Rows.size()); ++i)
		{
			const auto& r = m_Rows[i];
			if (m_MouseX >= r.x && m_MouseX <= r.x + r.w && m_MouseY >= r.y && m_MouseY <= r.y + r.h)
			{
				hoverIndex = i;
				break;
			}
		}

		const double now = glfwGetTime();
		if (hoverIndex != m_HoverRow)
		{
			m_HoverRow = hoverIndex;
			m_HoverSince = now;
		}

		if (m_HoverRow < 0 || now - m_HoverSince < kTooltipDelay) return;

		const std::string& full = m_View[m_Rows[m_HoverRow].index].message;
		if (full.empty()) return;

		auto& tr = TextRenderer::Get();
		const float pad = 6.0f;
		const std::string shown = FitText(full, 560.0f);
		if (shown.size() == full.size()) return;

		const float tw = tr.GetTextWidth(shown) + pad * 2.0f;
		const float th = tr.GetTextHeight() + pad * 2.0f;
		const float bx = m_MouseX + 14.0f;
		const float by = m_MouseY + 18.0f;

		Renderer2D::DrawRoundedQuad(bx, by, tw, th, 4.0f, 0.10f, 0.10f, 0.12f, 0.96f);
		Renderer2D::DrawRoundedQuad(bx, by, tw, 1.5f, 0.0f, 0.0f, 0.62f, 0.85f, 1.0f);
		tr.DrawTextUTF8(shown, bx + pad, by + pad, 0.92f, 0.92f, 0.92f, 1.0f);
	}

	void ErrorListPanel::MoveSelection(int delta)
	{
		if (m_View.empty()) return;

		if (m_Selected < 0) m_Selected = 0;
		else m_Selected = std::clamp(m_Selected + delta, 0, static_cast<int>(m_View.size()) - 1);

		const float rowTop = static_cast<float>(m_Selected) * RowH();
		if (rowTop < m_ScrollY) m_ScrollY = rowTop;
		else if (rowTop + RowH() > m_ScrollY + m_ListH) m_ScrollY = rowTop + RowH() - m_ListH;
	}

	void ErrorListPanel::ActivateSelection()
	{
		if (m_Selected < 0 || m_Selected >= static_cast<int>(m_View.size())) return;
		if (OnDiagnosticClicked) OnDiagnosticClicked(m_View[m_Selected]);
	}

	void ErrorListPanel::DrawContent()
	{
		uiWindow::DrawContent();

		if (m_Dirty) RebuildView();

		double rawX = 0.0, rawY = 0.0;
		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &rawX, &rawY);
		m_MouseX = static_cast<float>(rawX);
		m_MouseY = static_cast<float>(rawY);

		const float x = static_cast<float>(GetX());
		const float y = static_cast<float>(GetY()) + 34.0f;
		const float w = static_cast<float>(GetWidth());
		const float h = static_cast<float>(GetHeight()) - 38.0f;
		if (h <= 0.0f) return;

		const float bg = ContentTint();
		Renderer2D::DrawRoundedQuad(x, y, w, h, 0.0f, bg, bg, std::min(bg + kHeaderLift, 1.0f), 1.0f);

		DrawFilterBar(x, y, w);
		DrawHeader(x, y + FilterH(), w);

		m_ListY = y + FilterH() + HeaderH();
		m_ListH = h - FilterH() - HeaderH();
		DrawRows(x, m_ListY, w, m_ListH);
		DrawTooltip();
	}

	bool ErrorListPanel::OnEvent(Event& e)
	{
		if (uiWindow::OnEvent(e)) return true;

		if (e.GetEventType() == EventType::MouseScrolled)
		{
			MouseScrolledEvent& me = static_cast<MouseScrolledEvent&>(e);
			if (me.GetMouseX() >= GetX() && me.GetMouseX() <= GetX() + GetWidth() &&
				me.GetMouseY() >= GetY() && me.GetMouseY() <= GetY() + GetHeight())
			{
				m_ScrollY = std::clamp(m_ScrollY - me.GetYOffset() * 40.0f, 0.0f, m_MaxScroll);
				return true;
			}
			return false;
		}

		if (e.GetEventType() == EventType::MouseButtonPressed)
		{
			MouseButtonPressedEvent& me = static_cast<MouseButtonPressedEvent&>(e);
			if (me.GetMouseButton() != 0) return false;

			const float mx = me.GetMouseX();
			const float my = me.GetMouseY();

			for (const auto& hr : m_FilterHits)
			{
				if (mx >= hr.x && mx <= hr.x + hr.w && my >= hr.y && my <= hr.y + hr.h)
				{
					m_Filter = static_cast<Filter>(hr.id);
					m_Selected = -1;
					m_ScrollY = 0.0f;
					m_Dirty = true;
					return true;
				}
			}

			for (const auto& hr : m_HeaderHits)
			{
				if (mx >= hr.x && mx <= hr.x + hr.w && my >= hr.y && my <= hr.y + hr.h)
				{
					const SortKey key = static_cast<SortKey>(hr.id);
					if (m_SortKey == key) m_SortAsc = !m_SortAsc;
					else { m_SortKey = key; m_SortAsc = true; }
					m_Dirty = true;
					return true;
				}
			}

			const double now = glfwGetTime();
			for (int i = 0; i < static_cast<int>(m_Rows.size()); ++i)
			{
				const auto& r = m_Rows[i];
				if (mx < r.x || mx > r.x + r.w || my < r.y || my > r.y + r.h) continue;

				const bool isDouble = (i == m_LastClickRow) && (now - m_LastClickTime <= 0.35);
				m_LastClickRow = i;
				m_LastClickTime = now;
				m_Selected = r.index;

				if (isDouble && OnDiagnosticClicked) OnDiagnosticClicked(m_View[r.index]);
				return true;
			}

			return false;
		}

		if (e.GetEventType() == EventType::KeyPressed)
		{
			if (DockSystem::Get().GetFocusedWindow() != this) return false;

			KeyPressedEvent& ke = static_cast<KeyPressedEvent&>(e);
			switch (ke.GetKeyCode())
			{
			case FX_KEY_UP:		MoveSelection(-1);	return true;
			case FX_KEY_DOWN:	MoveSelection(1);	return true;
			case FX_KEY_ENTER:	ActivateSelection();	return true;
			}
			return false;
		}

		return false;
	}

}
