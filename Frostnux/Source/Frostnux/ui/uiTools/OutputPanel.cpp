#include "fxpch.h"
#include "OutputPanel.h"
#include "TextRenderer.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "../CodeEditor/CodeEditor.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>

namespace Frostnux {

	OutputPanel::OutputPanel(const std::string& name)
		: uiWindow(name)
	{}

	OutputPanel::~OutputPanel() {}

	void OutputPanel::AppendLine(const std::string& text)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Lines.push_back(text);

		if (m_Lines.size() > 5000)
			m_Lines.erase(m_Lines.begin(), m_Lines.begin() + 1000);

		if (m_ScrollY >= 0.0f)
			m_ScrollY += m_LineHeight;
	}

	void OutputPanel::Clear()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Lines.clear();
		m_ScrollY = -1.0f;
		m_ScrollX = 0.0f;
	}

	void OutputPanel::OnUpdate(float deltaTime)
	{
		DrawContent();
	}

	bool OutputPanel::OnEvent(Event& event)
	{
		if (uiWindow::OnEvent(event)) return true;

		EventDispatcher dispatcher(event);

		dispatcher.Dispatch<MouseScrolledEvent>([this](MouseScrolledEvent& e)
			{
				float contentX = m_RectX;
				float contentY = m_RectY + 30;
				float contentW = m_RectWidth;
				float contentH = m_RectHeight - 35;

				if (e.GetMouseX() >= contentX && e.GetMouseX() <= contentX + contentW && e.GetMouseY() >= contentY && e.GetMouseY() <= contentY + contentH)
				{
					bool shift = false;
					GLFWwindow* win = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
					if (win) shift = glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;

					if (shift || e.GetXOffset() != 0.0f)
					{
						m_ScrollX -= e.GetXOffset() * 40.0f;
						if (shift) m_ScrollX -= e.GetYOffset() * 40.0f;
					}
					else
					{
						m_ScrollY -= e.GetYOffset() * 40.0f;
					}
					return true;
				}
				return false;
			});

		dispatcher.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& e)
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

				float mx = e.GetMouseX();
				float my = e.GetMouseY();
				float contentX = m_RectX + 5;
				float contentY = m_RectY + 30;
				float contentW = m_RectWidth - 20.0f;
				float contentH = m_RectHeight - 35.0f - 12.0f;

				float vTrackX = m_RectX + m_RectWidth - 14.0f;
				if (m_VThumbH > 0.0f && mx >= vTrackX && mx <= vTrackX + 10.0f && my >= m_VThumbY && my <= m_VThumbY + m_VThumbH)
				{
					m_IsDraggingV = true;
					m_V_DragStartY = my;
					m_V_DragStartScrollY = m_ScrollY;
					return true;
				}

				float hTrackY = m_RectY + m_RectHeight - 14.0f;
				if (m_HThumbW > 0.0f && mx >= m_HThumbX && mx <= m_HThumbX + m_HThumbW && my >= hTrackY && my <= hTrackY + 10.0f)
				{
					m_IsDraggingH = true;
					m_H_DragStartX = mx;
					m_H_DragStartScrollX = m_ScrollX;
					return true;
				}

				if (mx >= contentX && mx <= contentX + contentW && my >= contentY && my <= contentY + contentH)
				{
					m_IsSelecting = true;
					m_SelAnchor = GetPosAt(mx, my);
					m_SelActive = m_SelAnchor;
					return true;
				}
				return false;
			});

		dispatcher.Dispatch<MouseMovedEvent>([this](MouseMovedEvent& e)
			{
				float contentW = m_RectWidth - 20.0f;
				float contentH = m_RectHeight - 47.0f;
				float maxScrollY = std::max(0.0f, m_TotalHeight - contentH);
				float maxScrollX = std::max(0.0f, m_MaxLineWidth - contentW);

				if (m_IsDraggingV)
				{
					float trackH = contentH - m_VThumbH;
					if (trackH > 1.0f)
					{
						float deltaY = e.GetY() - m_V_DragStartY;
						m_ScrollY = std::clamp(m_V_DragStartScrollY + (deltaY / trackH) * maxScrollY, 0.0f, maxScrollY);
					}
					return true;
				}

				if (m_IsDraggingH)
				{
					float trackW = contentW - m_HThumbW;
					if (trackW > 1.0f)
					{
						float deltaX = e.GetX() - m_H_DragStartX;
						m_ScrollX = std::clamp(m_H_DragStartScrollX + (deltaX / trackW) * maxScrollX, 0.0f, maxScrollX);
					}
					return true;
				}

				if (m_IsSelecting)
				{
					m_SelActive = GetPosAt(e.GetX(), e.GetY());
					return true;
				}
				return false;
			});

		dispatcher.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& e)
			{
				if (e.GetMouseButton() == GLFW_MOUSE_BUTTON_LEFT) {
					bool consumed = false;
					if (m_IsDraggingV) { m_IsDraggingV = false; consumed = true; }
					if (m_IsDraggingH) { m_IsDraggingH = false; consumed = true; }
					if (m_IsSelecting) { m_IsSelecting = false; consumed = true; }
					return consumed;
				}
				return false;
			});

		dispatcher.Dispatch<KeyPressedEvent>([this](KeyPressedEvent& e)
			{
				int mods = e.GetMods();
				if ((mods & FX_KEY_CONTROL) == 0) return false;

				if (e.GetKeyCode() == GLFW_KEY_C)
				{
					std::string sel = GetSelectedText();
					if (!sel.empty()) glfwSetClipboardString(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), sel.c_str());
					return true;
				}
				if (e.GetKeyCode() == GLFW_KEY_A)
				{
					std::lock_guard<std::mutex> lock(m_Mutex);
					m_SelAnchor = { 0, 0 };
					if (!m_Lines.empty()) m_SelActive = { (int)m_Lines.size() - 1, (int)m_Lines.back().size() };
					return true;
				}
				return false;
			});

		return false;
	}

	OutPos OutputPanel::GetPosAt(float x, float y) const
	{
		float contentX = m_RectX + 5;
		float contentY = m_RectY + 30;

		float localY = y - contentY + m_ScrollY;
		int line = (int)(localY / m_LineHeight);
		line = std::clamp(line, std::min(0, (int)m_Lines.size() - 1), std::max(0, (int)m_Lines.size() - 1));

		std::lock_guard<std::mutex> lock(m_Mutex);
		if (line < 0 || line >= (int)m_Lines.size()) return { 0, 0 };

		std::string text = m_Lines[line];
		float localX = x - contentX + m_ScrollX;

		int col = 0;
		float acc = 0;
		for (size_t i = 0; i < text.size(); ++i)
		{
			float w = TextRenderer::Get().GetTextWidth(text.substr(i, 1));
			if (acc + w * 0.5f > localX) break;
			acc += w;
			col++;
		}
		return { line, col };
	}

	std::string OutputPanel::GetSelectedText() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		if (m_SelAnchor == m_SelActive || m_Lines.empty()) return "";

		OutPos start = std::min(m_SelAnchor, m_SelActive);
		OutPos end = std::max(m_SelAnchor, m_SelActive);

		std::string result;
		for (int i = start.line; i <= end.line; ++i)
		{
			if (i >= (int)m_Lines.size()) break;
			const std::string& line = m_Lines[i];
			int colStart = (i == start.line) ? start.col : 0;
			int colEnd = (i == end.line) ? end.col : (int)line.size();

			colStart = std::clamp(colStart, 0, (int)line.size());
			colEnd = std::clamp(colEnd, 0, (int)line.size());

			if (i > start.line) result += "\n";
			result += line.substr(colStart, static_cast<std::basic_string<char, std::char_traits<char>, std::allocator<char>>::size_type>(colEnd) - colStart);
		}
		return result;
	}

	//void OutputPanel::DrawContent()
	//{
	//	uiWindow::DrawContent();

	//	bool isDark = ThemeManager::IsDarkTheme();
	//	Renderer2D::DrawRoundedQuad(m_RectX + 1, m_RectY + 30, m_RectWidth - 2, m_RectHeight - 31, 12.0f, isDark ? 0.1f : 0.95f, isDark ? 0.1f : 0.95f, isDark ? 0.1f : 0.95f, 1.0f);

	//	float contentX = m_RectX + 5;
	//	float contentY = m_RectY + 30;
	//	float contentW = m_RectWidth - 20.0f;
	//	float contentH = m_RectHeight - 35.0f - 12.0f;

	//	Application& app = Application::Get();
	//	int winHeight = app.GetWindow().GetHeight();

	//	std::lock_guard<std::mutex> lock(m_Mutex);

	//	m_MaxLineWidth = 0.0f;
	//	for (const auto& l : m_Lines)
	//	{
	//		float w = TextRenderer::Get().GetTextWidth(l);
	//		if (w > m_MaxLineWidth) m_MaxLineWidth = w;
	//	}

	//	m_TotalHeight = m_Lines.size() * m_LineHeight;
	//	float maxScrollY = std::max(0.0f, m_TotalHeight - contentH);
	//	float maxScrollX = std::max(0.0f, m_MaxLineWidth - contentW);

	//	if (m_ScrollY < 0.0f) m_ScrollY = maxScrollY;
	//	m_ScrollY = std::clamp(m_ScrollY, 0.0f, maxScrollY);
	//	m_ScrollX = std::clamp(m_ScrollX, 0.0f, maxScrollX);

	//	glEnable(GL_SCISSOR_TEST);
	//	glScissor((int)contentX, winHeight - (int)(contentY + contentH), (int)contentW, (int)contentH);

	//	float startY = contentY - m_ScrollY;
	//	float startX = contentX - m_ScrollX;

	//	Color textColor = isDark ? Color{ 0.8f, 0.8f, 0.8f, 1.0f } : Color{ 0.2f, 0.2f, 0.2f, 1.0f };
	//	Color selColor = isDark ? Color{ 0.2f, 0.4f, 0.6f, 0.5f } : Color{ 0.6f, 0.8f, 1.0f, 0.5f };

	//	OutPos selStart = std::min(m_SelAnchor, m_SelActive);
	//	OutPos selEnd = std::max(m_SelAnchor, m_SelActive);
	//	bool hasSelection = !(m_SelAnchor == m_SelActive);

	//	for (size_t i = 0; i < m_Lines.size(); ++i)
	//	{
	//		float y = startY + i * m_LineHeight;
	//		if (y + m_LineHeight < contentY) continue;
	//		if (y > contentY + contentH) break;

	//		const std::string& line = m_Lines[i];

	//		if (hasSelection && (int)i >= selStart.line && (int)i <= selEnd.line)
	//		{
	//			int colStart = (i == (size_t)selStart.line) ? selStart.col : 0;
	//			int colEnd = (i == (size_t)selEnd.line) ? selEnd.col : (int)line.size();

	//			colStart = std::clamp(colStart, 0, (int)line.size());
	//			colEnd = std::clamp(colEnd, 0, (int)line.size());

	//			if (colEnd > colStart)
	//			{
	//				float x0 = startX + TextRenderer::Get().GetTextWidth(line.substr(0, colStart));
	//				float x1 = startX + TextRenderer::Get().GetTextWidth(line.substr(0, colEnd));
	//				if (x1 <= x0) x1 = x0 + 4.0f;
	//				Renderer2D::DrawRoundedQuad(x0, y, x1 - x0, m_LineHeight, selColor.r, selColor.g, selColor.b, selColor.a);
	//			}
	//		}

	//		TextRenderer::Get().DrawTextUTF8(line, startX + 2, y + 2, textColor.r, textColor.g, textColor.b, textColor.a);
	//	}

	//	glDisable(GL_SCISSOR_TEST);

	//	if (maxScrollY > 0.0f)
	//	{
	//		float trackX = m_RectX + m_RectWidth - 14.0f;
	//		float trackY = contentY;
	//		float trackW = 8.0f;
	//		float trackH = contentH;

	//		m_VThumbH = std::max(30.0f, trackH * (contentH / m_TotalHeight));
	//		float thumbMaxY = trackH - m_VThumbH;
	//		m_VThumbY = trackY + (m_ScrollY / maxScrollY) * thumbMaxY;

	//		Color trackColor = isDark ? Color{ 0.15f, 0.15f, 0.15f, 0.5f } : Color{ 0.85f, 0.85f, 0.85f, 0.5f };
	//		Renderer2D::DrawRoundedQuad(trackX, trackY, trackW, trackH, trackColor.r, trackColor.g, trackColor.b, trackColor.a);

	//		double mx, my;
	//		glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);
	//		bool hovered = (mx >= trackX && mx <= trackX + trackW && my >= m_VThumbY && my <= m_VThumbY + m_VThumbH);

	//		Color thumbColor = (m_IsDraggingV || hovered) ? Color{ 0.6f, 0.6f, 0.6f, 0.9f } : Color{ 0.4f, 0.4f, 0.4f, 0.8f };
	//		Renderer2D::DrawRoundedQuad(trackX, m_VThumbY, trackW, m_VThumbH, thumbColor.r, thumbColor.g, thumbColor.b, thumbColor.a);
	//	}
	//	else
	//	{
	//		m_VThumbH = 0.0f;
	//	}

	//	if (maxScrollX > 0.0f)
	//	{
	//		float trackX = contentX;
	//		float trackY = m_RectY + m_RectHeight - 12.0f;
	//		float trackW = contentW;
	//		float trackH = 8.0f;

	//		m_HThumbW = std::max(30.0f, trackW * (contentW / m_MaxLineWidth));
	//		float thumbMaxX = trackW - m_HThumbW;
	//		m_HThumbX = trackX + (m_ScrollX / maxScrollX) * thumbMaxX;

	//		Color trackColor = isDark ? Color{ 0.15f, 0.15f, 0.15f, 0.5f } : Color{ 0.85f, 0.85f, 0.85f, 0.5f };
	//		Renderer2D::DrawRoundedQuad(trackX, trackY, trackW, trackH, trackColor.r, trackColor.g, trackColor.b, trackColor.a);

	//		double mx, my;
	//		glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);
	//		bool hovered = (mx >= m_HThumbX && mx <= m_HThumbX + m_HThumbW && my >= trackY && my <= trackY + trackH);

	//		Color thumbColor = (m_IsDraggingH || hovered) ? Color{ 0.6f, 0.6f, 0.6f, 0.9f } : Color{ 0.4f, 0.4f, 0.4f, 0.8f };
	//		Renderer2D::DrawRoundedQuad(m_HThumbX, trackY, m_HThumbW, trackH, thumbColor.r, thumbColor.g, thumbColor.b, thumbColor.a);
	//	}
	//	else
	//	{
	//		m_HThumbW = 0.0f;
	//	}
	//}
	void OutputPanel::DrawContent()
	{
		uiWindow::DrawContent();

		bool isDark = ThemeManager::IsDarkTheme();

		Renderer2D::DrawRoundedQuad(m_RectX + 1, m_RectY + 30, m_RectWidth - 2, m_RectHeight - 31, 12.0f, isDark ? 0.1f : 0.95f, isDark ? 0.1f : 0.95f, isDark ? 0.1f : 0.95f, 1.0f);

		float contentX = m_RectX + 5;
		float contentY = m_RectY + 30;
		float contentW = m_RectWidth - 20.0f;
		float contentH = m_RectHeight - 35.0f - 12.0f;

		Application& app = Application::Get();
		int winHeight = app.GetWindow().GetHeight();

		std::lock_guard<std::mutex> lock(m_Mutex);

		m_MaxLineWidth = 0.0f;
		for (const auto& l : m_Lines)
		{
			float w = TextRenderer::Get().GetTextWidth(l);
			if (w > m_MaxLineWidth) m_MaxLineWidth = w;
		}

		m_TotalHeight = m_Lines.size() * m_LineHeight;
		float maxScrollY = std::max(0.0f, m_TotalHeight - contentH);
		float maxScrollX = std::max(0.0f, m_MaxLineWidth - contentW);

		if (m_ScrollY < 0.0f) m_ScrollY = maxScrollY;
		m_ScrollY = std::clamp(m_ScrollY, 0.0f, maxScrollY);
		m_ScrollX = std::clamp(m_ScrollX, 0.0f, maxScrollX);

		glEnable(GL_SCISSOR_TEST);
		glScissor((int)contentX, winHeight - (int)(contentY + contentH), (int)contentW, (int)contentH);

		float startY = contentY - m_ScrollY;
		float startX = contentX - m_ScrollX;

		Color textColor = isDark ? Color{ 0.8f, 0.8f, 0.8f, 1.0f } : Color{ 0.2f, 0.2f, 0.2f, 1.0f };
		Color selColor = isDark ? Color{ 0.2f, 0.4f, 0.6f, 0.5f } : Color{ 0.6f, 0.8f, 1.0f, 0.5f };

		OutPos selStart = std::min(m_SelAnchor, m_SelActive);
		OutPos selEnd = std::max(m_SelAnchor, m_SelActive);
		bool hasSelection = !(m_SelAnchor == m_SelActive);

		for (size_t i = 0; i < m_Lines.size(); ++i)
		{
			float y = startY + i * m_LineHeight;
			if (y + m_LineHeight < contentY) continue;
			if (y > contentY + contentH) break;

			const std::string& line = m_Lines[i];

			if (hasSelection && (int)i >= selStart.line && (int)i <= selEnd.line)
			{
				int colStart = (i == (size_t)selStart.line) ? selStart.col : 0;
				int colEnd = (i == (size_t)selEnd.line) ? selEnd.col : (int)line.size();

				colStart = std::clamp(colStart, 0, (int)line.size());
				colEnd = std::clamp(colEnd, 0, (int)line.size());

				if (colEnd > colStart)
				{
					float x0 = startX + TextRenderer::Get().GetTextWidth(line.substr(0, colStart));
					float x1 = startX + TextRenderer::Get().GetTextWidth(line.substr(0, colEnd));
					if (x1 <= x0) x1 = x0 + 4.0f;

					Renderer2D::DrawRoundedQuad(x0, y, x1 - x0, m_LineHeight, 3.0f, selColor.r, selColor.g, selColor.b, selColor.a);
				}
			}

			TextRenderer::Get().DrawTextUTF8(line, startX + 2, y + 2, textColor.r, textColor.g, textColor.b, textColor.a);
		}

		glDisable(GL_SCISSOR_TEST);

		if (maxScrollY > 0.0f)
		{
			float trackX = m_RectX + m_RectWidth - 14.0f;
			float trackY = contentY;
			float trackW = 8.0f;
			float trackH = contentH;

			m_VThumbH = std::max(30.0f, trackH * (contentH / m_TotalHeight));
			float thumbMaxY = trackH - m_VThumbH;
			m_VThumbY = trackY + (m_ScrollY / maxScrollY) * thumbMaxY;

			Color trackColor = isDark ? Color{ 0.15f, 0.15f, 0.15f, 0.5f } : Color{ 0.85f, 0.85f, 0.85f, 0.5f };
			Renderer2D::DrawRoundedQuad(trackX, trackY, trackW, trackH, trackW * 0.5f, trackColor.r, trackColor.g, trackColor.b, trackColor.a);

			double mx, my;
			glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);
			bool hovered = (mx >= trackX && mx <= trackX + trackW && my >= m_VThumbY && my <= m_VThumbY + m_VThumbH);

			Color thumbColor = (m_IsDraggingV || hovered) ? Color{ 0.6f, 0.6f, 0.6f, 0.9f } : Color{ 0.4f, 0.4f, 0.4f, 0.8f };

			Renderer2D::DrawRoundedQuad(trackX, m_VThumbY, trackW, m_VThumbH, trackW * 0.5f, thumbColor.r, thumbColor.g, thumbColor.b, thumbColor.a);
		}
		else
		{
			m_VThumbH = 0.0f;
		}

		if (maxScrollX > 0.0f)
		{
			float trackX = contentX;
			float trackY = m_RectY + m_RectHeight - 12.0f;
			float trackW = contentW;
			float trackH = 8.0f;

			m_HThumbW = std::max(30.0f, trackW * (contentW / m_MaxLineWidth));
			float thumbMaxX = trackW - m_HThumbW;
			m_HThumbX = trackX + (m_ScrollX / maxScrollX) * thumbMaxX;

			Color trackColor = isDark ? Color{ 0.15f, 0.15f, 0.15f, 0.5f } : Color{ 0.85f, 0.85f, 0.85f, 0.5f };
			Renderer2D::DrawRoundedQuad(trackX, trackY, trackW, trackH, trackH * 0.5f, trackColor.r, trackColor.g, trackColor.b, trackColor.a);

			double mx, my;
			glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);
			bool hovered = (mx >= m_HThumbX && mx <= m_HThumbX + m_HThumbW && my >= trackY && my <= trackY + trackH);

			Color thumbColor = (m_IsDraggingH || hovered) ? Color{ 0.6f, 0.6f, 0.6f, 0.9f } : Color{ 0.4f, 0.4f, 0.4f, 0.8f };

			Renderer2D::DrawRoundedQuad(m_HThumbX, trackY, m_HThumbW, trackH, trackH * 0.5f, thumbColor.r, thumbColor.g, thumbColor.b, thumbColor.a);
		}
		else
		{
			m_HThumbW = 0.0f;
		}
	}

}
