#include "fxpch.h"
#include "ErrorListPanel.h"
#include "TextRenderer.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include <GLFW/glfw3.h>

namespace Frostnux {

	static constexpr float kRowH = 20.0f;
	static constexpr float kLocX = 240.0f;
	static constexpr float kTagX = 310.0f;

	ErrorListPanel::ErrorListPanel(const std::string& name) : uiWindow(name) {}

	void ErrorListPanel::Clear()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Diagnostics.clear();
		m_ScrollY = 0.0f;
	}

	void ErrorListPanel::AppendDiagnostics(const std::vector<Diagnostic>& diags)
	{
		if (diags.empty()) return;

		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Diagnostics.insert(m_Diagnostics.end(), diags.begin(), diags.end());
	}

	void ErrorListPanel::OnUpdate(float deltaTime)
	{
		uiWindow::OnUpdate(deltaTime);
	}

	void ErrorListPanel::DrawContent()
	{
		uiWindow::DrawContent();

		const float x = static_cast<float>(GetX());
		const float y = static_cast<float>(GetY()) + 34.0f;
		const float w = static_cast<float>(GetWidth());
		const float h = static_cast<float>(GetHeight()) - 38.0f;
		const bool isDark = ThemeManager::IsDarkTheme();

		std::vector<Diagnostic> snapshot;
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			snapshot = m_Diagnostics;
		}

		int errors = 0;
		int warnings = 0;
		for (const auto& d : snapshot)
		{
			if (d.severity == DiagnosticSeverity::Error) ++errors;
			else if (d.severity == DiagnosticSeverity::Warning) ++warnings;
		}

		const std::string summary = std::to_string(errors) + " error(s), " + std::to_string(warnings) + " warning(s)";
		TextRenderer::Get().DrawTextUTF8(summary, x + 8.0f, y - 22.0f, 0.70f, 0.70f, 0.72f, 1.0f);

		const float totalH = static_cast<float>(snapshot.size()) * kRowH;
		const float maxScroll = std::max(0.0f, totalH - h);
		if (m_ScrollY > maxScroll) m_ScrollY = maxScroll;
		if (m_ScrollY < 0.0f) m_ScrollY = 0.0f;

		double rawX = 0.0, rawY = 0.0;
		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &rawX, &rawY);
		const float mx = static_cast<float>(rawX);
		const float my = static_cast<float>(rawY);

		m_Rows.clear();

		float cy = y - m_ScrollY;
		for (const auto& d : snapshot)
		{
			const float rowY = cy;
			cy += kRowH;

			if (rowY + kRowH < y || rowY > y + h) continue;

			if (mx >= x && mx <= x + w && my >= rowY && my <= rowY + kRowH)
			{
				const float br = isDark ? 0.20f : 0.88f;
				const float bg = isDark ? 0.22f : 0.90f;
				const float bb = isDark ? 0.28f : 0.95f;
				Renderer2D::DrawRoundedQuad(x, rowY, w, kRowH, 3.0f, br, bg, bb, 1.0f);
			}

			float fr = 0.95f, fgc = 0.40f, fb = 0.40f;
			const char* tag = "error";

			if (d.severity == DiagnosticSeverity::Warning)
			{
				fr = 0.95f; fgc = 0.75f; fb = 0.30f;
				tag = "warning";
			}
			else if (d.severity == DiagnosticSeverity::Note)
			{
				fr = 0.60f; fgc = 0.80f; fb = 1.00f;
				tag = "note";
			}

			const std::string loc = d.file.filename().string() + " (" + std::to_string(d.line) + "," + std::to_string(d.column) + ")";
			TextRenderer::Get().DrawTextUTF8(loc, x + 8.0f, rowY + 3.0f, fr, fgc, fb, 1.0f);
			TextRenderer::Get().DrawTextUTF8(tag, x + kLocX, rowY + 3.0f, fr, fgc, fb, 1.0f);
			TextRenderer::Get().DrawTextUTF8(d.message, x + kTagX, rowY + 3.0f, 0.88f, 0.88f, 0.88f, 1.0f);

			m_Rows.push_back({ x, rowY, w, kRowH, d });
		}
	}

	bool ErrorListPanel::OnEvent(Event& e)
	{
		if (uiWindow::OnEvent(e)) return true;

		if (e.GetEventType() == EventType::MouseScrolled)
		{
			MouseScrolledEvent& me = static_cast<MouseScrolledEvent&>(e);
			const float mx = me.GetMouseX();
			const float my = me.GetMouseY();

			if (mx >= GetX() && mx <= GetX() + GetWidth() && my >= GetY() && my <= GetY() + GetHeight())
			{
				m_ScrollY -= me.GetYOffset() * 40.0f;
				if (m_ScrollY < 0.0f) m_ScrollY = 0.0f;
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

			for (const auto& r : m_Rows)
			{
				if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h)
				{
					if (OnDiagnosticClicked) OnDiagnosticClicked(r.diag);
					return true;
				}
			}
		}

		return false;
	}

}