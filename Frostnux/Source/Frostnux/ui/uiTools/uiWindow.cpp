//#include <fxpch.h>
//#include "uiWindow.h"
//#include "Frostnux/Renderer/Renderer2D.h"
//#include "Frostnux/Core/Application.h"
//#include "Frostnux/Core/Log.h"
//#include "Frostnux/Events/Event.h"
//#include "Frostnux/Events/ApplicationEvent.h"
//#include "Frostnux/Events/KeyEvent.h"
//#include "Frostnux/Events/MouseEvent.h"
//#include "MouseCircle.h"
//
//namespace Frostnux {
//
//	uiWindow::uiWindow(std::string name) : m_name(std::move(name)) {}
//
//	uiWindow::~uiWindow()
//	{
//		for (auto* btn : m_Buttons) delete btn;
//		m_Buttons.clear();
//	}
//
//	void uiWindow::OnAttach() {}
//	void uiWindow::OnDetach() {}
//
//	void uiWindow::OnUpdate(float deltaTime)
//	{
//		(void)deltaTime;
//		if (!m_IsVisible) return;
//		DrawContent();
//	}
//
//	static bool IsSegIntersectCircle(float x1, float y1, float x2, float y2, float cx, float cy, float r)
//	{
//		const float dx = x2 - x1, dy = y2 - y1;
//		float t = ((cx - x1) * dx + (cy - y1) * dy) / (dx * dx + dy * dy);
//		t = std::max(0.0f, std::min(1.0f, t));
//		const float px = x1 + t * dx, py = y1 + t * dy;
//		const float distSq = (px - cx) * (px - cx) + (py - cy) * (py - cy);
//		return distSq <= r * r;
//	}
//
//	static void DrawHighlightedRectBorder(float x, float y, float w, float h, int segments = 100)
//	{
//		float s = DockSystem::Get().GetDpiScale();
//		auto& c = MouseCircle::Get();
//		const float cx = c.GetX(), cy = c.GetY(), r = c.GetRadius();
//		auto seg = [&](float x1, float y1, float x2, float y2)
//			{
//				const bool hit = IsSegIntersectCircle(x1, y1, x2, y2, cx, cy, r);
//				if (hit)	Renderer2D::DrawLine(x1, y1, x2, y2, 2.0f * s, 0.5f, 0.5f, 0.5f, 0.5f);
//				else		Renderer2D::DrawLine(x1, y1, x2, y2, 2.0f * s, 0.3f, 0.3f, 0.3f, 0.05f);
//			};
//
//		for (int i = 0; i < segments; ++i)
//		{
//			const float t0 = (float)i / segments, t1 = (float)(i + 1) / segments;
//			seg(x + w * t0, y, x + w * t1, y);
//			seg(x + w * t0, y + h, x + w * t1, y + h);
//			seg(x, y + h * t0, x, y + h * t1);
//			seg(x + w, y + h * t0, x + w, y + h * t1);
//		}
//	}
//
//	void uiWindow::DrawContent()
//	{
//		auto& app = Application::Get();
//		const int width = app.GetWindow().GetWidth();
//		const int height = app.GetWindow().GetHeight();
//		if (width == 0 || height == 0) return;
//
//		glViewport(0, 0, width, height);
//
//		float s = DockSystem::Get().GetDpiScale();
//		float titleH = 35.0f * s;
//		float closeBtnSize = m_CloseButtonSize * s;
//
//		const int shadowSteps = 7;
//		const float startAlpha = 0.1f;
//		for (int i = 0; i < shadowSteps; ++i)
//		{
//			const float t = (float)i / (shadowSteps - 1);
//			const float alpha = startAlpha * (1.0f - t);
//			const float off = 5.0f * s * (1.0f - t);
//			Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth + off, m_RectHeight + off, 0, 0, 0, alpha);
//		}
//
//		DrawHighlightedRectBorder(m_RectX, m_RectY, m_RectWidth, m_RectHeight,
//			std::max(100, (int)(std::max(m_RectWidth, m_RectHeight) / (5.0f * s))));
//
//		auto [r, g, b] = ThemeManager::GetBGColor();
//		m_Color[0] = std::min(r + 0.05f, 1.0f);
//		m_Color[1] = std::min(g + 0.05f, 1.0f);
//		m_Color[2] = std::min(b + 0.05f, 1.0f);
//		m_Color[3] = 0.9f;
//
//		Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth, m_RectHeight, m_Color[0], m_Color[1], m_Color[2], m_Color[3]);
//		Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth, titleH,
//			std::min(m_Color[0] + 0.001f, 1.0f), std::min(m_Color[1] + 0.001f, 1.0f), std::min(m_Color[2] + 0.001f, 1.0f), 1.0f);
//
//		DrawTitle();
//		DrawResizeGrip();
//
//		const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
//		const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
//		if (m_CloseButtonHovered)
//			Renderer2D::DrawQuad(closeX, closeY, closeBtnSize, closeBtnSize, 1.0f, 0.2f, 0.2f, 0.9f);
//
//		const float c = ThemeManager::IsDarkTheme() ? 1.0f : 0.0f;
//		Renderer2D::DrawLine(closeX + 5.0f * s, closeY + 5.0f * s, closeX + closeBtnSize - 5.0f * s, closeY + closeBtnSize - 5.0f * s, 2.0f * s, c, c, c, 1.0f);
//		Renderer2D::DrawLine(closeX + closeBtnSize - 5.0f * s, closeY + 5.0f * s, closeX + 5.0f * s, closeY + closeBtnSize - 5.0f * s, 2.0f * s, c, c, c, 1.0f);
//
//		for (auto* btn : m_Buttons)
//			btn->OnUpdate(m_RectX, m_RectY, m_IsVisible);
//	}
//
//	void uiWindow::DrawTitle() const
//	{
//		float s = DockSystem::Get().GetDpiScale();
//		float c = ThemeManager::IsDarkTheme() ? 1.0f : 0.0f;
//		TextRenderer::Get().DrawTextUTF8(m_name, m_RectX + 12.0f * s, m_RectY + 8.0f * s, c, c, c, 1.0f);
//	}
//
//	void uiWindow::DrawResizeGrip() const
//	{
//		if (!m_IsVisible) return;
//		float s = DockSystem::Get().GetDpiScale();
//		const float gs = 12.0f * s;
//		Renderer2D::DrawTriangle(
//			m_RectX + m_RectWidth - gs, m_RectY + m_RectHeight,
//			m_RectX + m_RectWidth, m_RectY + m_RectHeight - gs,
//			m_RectX + m_RectWidth, m_RectY + m_RectHeight,
//			0.5f, 0.5f, 0.5f, 0.5f);
//	}
//
//	void uiWindow::SetSize(float x, float y, float w, float h)
//	{
//		m_RectX = x; m_RectY = y; m_RectWidth = w; m_RectHeight = h;
//	}
//
//	void uiWindow::AddButton(uiButton* btn)
//	{
//		if (btn) m_Buttons.push_back(btn);
//	}
//
//	void uiWindow::StartDrag(float mx, float my)
//	{
//		m_IsDraggingForDock = true;
//		m_DragStartX = mx;
//		m_DragStartY = my;
//		m_WindowStartX = m_RectX;
//		m_WindowStartY = m_RectY;
//		DockSystem::Get().BeginDrag(this, mx, my);
//	}
//
//	void uiWindow::OnDragMove(float mx, float my)
//	{
//		if (!m_IsDraggingForDock) return;
//		const float dx = mx - m_DragStartX;
//		const float dy = my - m_DragStartY;
//		SetSize(m_WindowStartX + dx, m_WindowStartY + dy, m_RectWidth, m_RectHeight);
//		DockSystem::Get().UpdateDrag(mx, my);
//	}
//
//	void uiWindow::EndDrag(float mx, float my)
//	{
//		if (!m_IsDraggingForDock) return;
//		m_IsDraggingForDock = false;
//		DockSystem::Get().EndDrag(this, mx, my);
//	}
//
//	bool uiWindow::IsInResizeZone(float mx, float my) const
//	{
//		float s = DockSystem::Get().GetDpiScale();
//		const float zx = m_RectX + m_RectWidth - 15.0f * s;
//		const float zy = m_RectY + m_RectHeight - 15.0f * s;
//		return (mx >= zx && mx <= m_RectX + m_RectWidth && my >= zy && my <= m_RectY + m_RectHeight);
//	}
//
//	void uiWindow::SetResizeCursor(bool isResizeZone)
//	{
//		GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
//		glfwSetCursor(w, glfwCreateStandardCursor(isResizeZone ? GLFW_RESIZE_NWSE_CURSOR : GLFW_ARROW_CURSOR));
//	}
//
//	void uiWindow::UpdateResizeCursor(ResizeEdge edge) const
//	{
//		GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
//		GLFWcursor* c = nullptr;
//		if (m_IsDocked) { glfwSetCursor(w, glfwCreateStandardCursor(GLFW_ARROW_CURSOR)); return; }
//		switch (edge)
//		{
//		case ResizeEdge::Left: case ResizeEdge::Right:     c = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR); break;
//		case ResizeEdge::Top:  case ResizeEdge::Bottom:    c = glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR); break;
//		case ResizeEdge::TopLeft: case ResizeEdge::BottomRight: c = glfwCreateStandardCursor(GLFW_RESIZE_NWSE_CURSOR); break;
//		case ResizeEdge::TopRight: case ResizeEdge::BottomLeft: c = glfwCreateStandardCursor(GLFW_RESIZE_NESW_CURSOR); break;
//		default: c = glfwCreateStandardCursor(GLFW_ARROW_CURSOR); break;
//		}
//		glfwSetCursor(w, c);
//	}
//
//	ResizeEdge uiWindow::GetResizeEdge(float mx, float my) const
//	{
//		float s = DockSystem::Get().GetDpiScale();
//		const int edge = m_EdgeSize * s;
//		const float left = m_RectX, right = m_RectX + m_RectWidth;
//		const float top = m_RectY, bottom = m_RectY + m_RectHeight;
//
//		const bool onL = (mx >= left && mx <= left + edge);
//		const bool onR = (mx >= right - edge && mx <= right);
//		const bool onT = (my >= top && my <= top + edge);
//		const bool onB = (my >= bottom - edge && my <= bottom);
//
//		if (onL && onT) return ResizeEdge::TopLeft;
//		if (onL && onB) return ResizeEdge::BottomLeft;
//		if (onR && onT) return ResizeEdge::TopRight;
//		if (onR && onB) return ResizeEdge::BottomRight;
//		if (onL) return ResizeEdge::Left;
//		if (onR) return ResizeEdge::Right;
//		if (onT) return ResizeEdge::Top;
//		if (onB) return ResizeEdge::Bottom;
//		return ResizeEdge::None;
//	}
//
//	bool uiWindow::OnEvent(Event& event)
//	{
//		if (!m_IsVisible) return false;
//		float s = DockSystem::Get().GetDpiScale();
//		float closeBtnSize = m_CloseButtonSize * s;
//
//		for (auto it = m_Buttons.rbegin(); it != m_Buttons.rend(); ++it)
//		{
//			if ((*it)->OnEvent(event, m_RectX, m_RectY, m_IsVisible))
//			{
//				event.m_Handled = true;
//				return true;
//			}
//		}
//
//		EventDispatcher dispatcher(event);
//
//		if (dispatcher.Dispatch<MouseButtonPressedEvent>([this, s, closeBtnSize](MouseButtonPressedEvent& e) -> bool
//			{
//				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//
//				const float mx = e.GetMouseX();
//				const float my = e.GetMouseY();
//
//				const bool inTitle = (mx >= m_RectX && mx <= m_RectX + m_RectWidth && my >= m_RectY && my <= m_RectY + 40.0f * s);
//
//				const float closeX = m_RectX + m_RectWidth - closeBtnSize - 10.0f * s;
//				const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
//				const bool inClose = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);
//
//				if (inClose)
//				{
//					m_IsVisible = false;
//					if (m_IsDocked) DockSystem::Get().UndockWindow(this);
//					return true;
//				}
//
//				if (inTitle)
//				{
//					FX_CORE_INFO("[{}] StartDrag at ({}, {})", m_name, mx, my);
//					StartDrag(mx, my);
//					return true;
//				}
//
//				if (!m_IsDocked)
//				{
//					const ResizeEdge edge = GetResizeEdge(mx, my);
//					if (edge != ResizeEdge::None)
//					{
//						m_IsResizing = true;
//						m_ResizeEdge = edge;
//						m_ResizeStartX = mx; m_ResizeStartY = my;
//						m_ResizeStartRectX = m_RectX; m_ResizeStartRectY = m_RectY;
//						m_ResizeStartWidth = m_RectWidth; m_ResizeStartHeight = m_RectHeight;
//						return true;
//					}
//				}
//
//				return false;
//			})) return true;
//
//		if (dispatcher.Dispatch<MouseMovedEvent>([this, s, closeBtnSize](MouseMovedEvent& e) -> bool
//			{
//				const float mx = e.GetX();
//				const float my = e.GetY();
//
//				const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
//				const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
//				m_CloseButtonHovered = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);
//
//				if (m_IsDraggingForDock)
//				{
//					OnDragMove(mx, my);
//					return true;
//				}
//
//				if (m_IsDragging)
//				{
//					const float dx = mx - m_DragStartX;
//					const float dy = my - m_DragStartY;
//					m_RectX = m_WindowStartX + dx;
//					m_RectY = m_WindowStartY + dy;
//					return true;
//				}
//
//				SetResizeCursor(IsInResizeZone(mx, my));
//
//				if (m_IsResizing)
//				{
//					const float dx = mx - m_ResizeStartX;
//					const float dy = my - m_ResizeStartY;
//					float nx = m_ResizeStartRectX, ny = m_ResizeStartRectY;
//					float nw = m_ResizeStartWidth, nh = m_ResizeStartHeight;
//
//					switch (m_ResizeEdge)
//					{
//					case ResizeEdge::Left:   nw = m_ResizeStartWidth - dx; if (nw >= m_MinWidth * s) { nx = m_ResizeStartRectX + dx; m_RectWidth = nw; m_RectX = nx; } break;
//					case ResizeEdge::Right:  nw = m_ResizeStartWidth + dx; if (nw >= m_MinWidth * s) m_RectWidth = nw; break;
//					case ResizeEdge::Top:    nh = m_ResizeStartHeight - dy; if (nh >= m_MinHeight * s) { ny = m_ResizeStartRectY + dy; m_RectHeight = nh; m_RectY = ny; } break;
//					case ResizeEdge::Bottom: nh = m_ResizeStartHeight + dy; if (nh >= m_MinHeight * s) m_RectHeight = nh; break;
//					default: break;
//					}
//					return true;
//				}
//
//				UpdateResizeCursor(GetResizeEdge(mx, my));
//				return false;
//			})) return true;
//
//		if (dispatcher.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& e) -> bool
//			{
//				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//
//				if (m_IsDraggingForDock)
//				{
//					EndDrag(e.GetMouseX(), e.GetMouseY());
//					return true;
//				}
//				if (m_IsDragging) { m_IsDragging = false; return true; }
//				if (m_IsResizing) { m_IsResizing = false; UpdateResizeCursor(ResizeEdge::None); return true; }
//				return false;
//			})) return true;
//
//		return false;
//	}
//
//}
#include <fxpch.h>
#include "uiWindow.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Core/Log.h"
#include "Frostnux/Events/Event.h"
#include "Frostnux/Events/ApplicationEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "Frostnux/Events/MouseEvent.h"
#include "MouseCircle.h"

namespace Frostnux {

	uiWindow::uiWindow(std::string name) : m_name(std::move(name)) {}

	uiWindow::~uiWindow()
	{
		for (auto* btn : m_Buttons) delete btn;
		m_Buttons.clear();
	}

	void uiWindow::OnAttach() {}
	void uiWindow::OnDetach() {}

	void uiWindow::OnUpdate(float deltaTime)
	{
		(void)deltaTime;
		if (!m_IsVisible) return;
		DrawContent();
	}

	static bool IsSegIntersectCircle(float x1, float y1, float x2, float y2, float cx, float cy, float r)
	{
		const float dx = x2 - x1, dy = y2 - y1;
		float t = ((cx - x1) * dx + (cy - y1) * dy) / (dx * dx + dy * dy);
		t = std::max(0.0f, std::min(1.0f, t));
		const float px = x1 + t * dx, py = y1 + t * dy;
		const float distSq = (px - cx) * (px - cx) + (py - cy) * (py - cy);
		return distSq <= r * r;
	}

	static void DrawHighlightedRectBorder(float x, float y, float w, float h, int segments = 100)
	{
		float s = DockSystem::Get().GetDpiScale();
		auto& c = MouseCircle::Get();
		const float cx = c.GetX(), cy = c.GetY(), r = c.GetRadius();
		auto seg = [&](float x1, float y1, float x2, float y2)
			{
				const bool hit = IsSegIntersectCircle(x1, y1, x2, y2, cx, cy, r);
				if (hit)	Renderer2D::DrawLine(x1, y1, x2, y2, 2.0f * s, 0.5f, 0.5f, 0.5f, 0.5f);
				else		Renderer2D::DrawLine(x1, y1, x2, y2, 2.0f * s, 0.3f, 0.3f, 0.3f, 0.05f);
			};

		for (int i = 0; i < segments; ++i)
		{
			const float t0 = (float)i / segments, t1 = (float)(i + 1) / segments;
			seg(x + w * t0, y, x + w * t1, y);
			seg(x + w * t0, y + h, x + w * t1, y + h);
			seg(x, y + h * t0, x, y + h * t1);
			seg(x + w, y + h * t0, x + w, y + h * t1);
		}
	}

	void uiWindow::DrawContent()
	{
		auto& app = Application::Get();
		const int width = app.GetWindow().GetWidth();
		const int height = app.GetWindow().GetHeight();
		if (width == 0 || height == 0) return;

		glViewport(0, 0, width, height);

		float s = DockSystem::Get().GetDpiScale();
		float titleH = 35.0f * s;
		float closeBtnSize = m_CloseButtonSize * s;

		const int shadowSteps = 7;
		const float startAlpha = 0.1f;
		for (int i = 0; i < shadowSteps; ++i)
		{
			const float t = (float)i / (shadowSteps - 1);
			const float alpha = startAlpha * (1.0f - t);
			const float off = 5.0f * s * (1.0f - t);
			Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth + off, m_RectHeight + off, 0, 0, 0, alpha);
		}

		DrawHighlightedRectBorder(m_RectX, m_RectY, m_RectWidth, m_RectHeight,
			std::max(100, (int)(std::max(m_RectWidth, m_RectHeight) / (5.0f * s))));

		auto [r, g, b] = ThemeManager::GetBGColor();
		m_Color[0] = std::min(r + 0.05f, 1.0f);
		m_Color[1] = std::min(g + 0.05f, 1.0f);
		m_Color[2] = std::min(b + 0.05f, 1.0f);
		m_Color[3] = 0.9f;

		Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth, m_RectHeight, m_Color[0], m_Color[1], m_Color[2], m_Color[3]);

		if (m_ShowTitleBar)
		{
			Renderer2D::DrawQuad(m_RectX, m_RectY, m_RectWidth, titleH,
				std::min(m_Color[0] + 0.001f, 1.0f), std::min(m_Color[1] + 0.001f, 1.0f), std::min(m_Color[2] + 0.001f, 1.0f), 1.0f);

			DrawTitle();

			const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
			const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
			if (m_CloseButtonHovered)
				Renderer2D::DrawQuad(closeX, closeY, closeBtnSize, closeBtnSize, 1.0f, 0.2f, 0.2f, 0.9f);

			const float c = ThemeManager::IsDarkTheme() ? 1.0f : 0.0f;
			Renderer2D::DrawLine(closeX + 5.0f * s, closeY + 5.0f * s, closeX + closeBtnSize - 5.0f * s, closeY + closeBtnSize - 5.0f * s, 2.0f * s, c, c, c, 1.0f);
			Renderer2D::DrawLine(closeX + closeBtnSize - 5.0f * s, closeY + 5.0f * s, closeX + 5.0f * s, closeY + closeBtnSize - 5.0f * s, 2.0f * s, c, c, c, 1.0f);
		}

		DrawResizeGrip();

		for (auto* btn : m_Buttons)
			btn->OnUpdate(m_RectX, m_RectY, m_IsVisible);
	}

	void uiWindow::DrawTitle() const
	{
		float s = DockSystem::Get().GetDpiScale();
		float c = ThemeManager::IsDarkTheme() ? 1.0f : 0.0f;
		TextRenderer::Get().DrawTextUTF8(m_name, m_RectX + 12.0f * s, m_RectY + 8.0f * s, c, c, c, 1.0f);
	}

	void uiWindow::DrawResizeGrip() const
	{
		if (!m_IsVisible) return;
		float s = DockSystem::Get().GetDpiScale();
		const float gs = 12.0f * s;
		Renderer2D::DrawTriangle(
			m_RectX + m_RectWidth - gs, m_RectY + m_RectHeight,
			m_RectX + m_RectWidth, m_RectY + m_RectHeight - gs,
			m_RectX + m_RectWidth, m_RectY + m_RectHeight,
			0.5f, 0.5f, 0.5f, 0.5f);
	}

	void uiWindow::SetSize(float x, float y, float w, float h)
	{
		m_RectX = x; m_RectY = y; m_RectWidth = w; m_RectHeight = h;
	}

	void uiWindow::AddButton(uiButton* btn)
	{
		if (btn) m_Buttons.push_back(btn);
	}

	void uiWindow::StartDrag(float mx, float my)
	{
		m_IsDraggingForDock = true;
		m_DragStartX = mx;
		m_DragStartY = my;
		m_WindowStartX = m_RectX;
		m_WindowStartY = m_RectY;
		DockSystem::Get().BeginDrag(this, mx, my);
	}

	void uiWindow::OnDragMove(float mx, float my)
	{
		if (!m_IsDraggingForDock) return;
		const float dx = mx - m_DragStartX;
		const float dy = my - m_DragStartY;
		SetSize(m_WindowStartX + dx, m_WindowStartY + dy, m_RectWidth, m_RectHeight);
		DockSystem::Get().UpdateDrag(mx, my);
	}

	void uiWindow::EndDrag(float mx, float my)
	{
		if (!m_IsDraggingForDock) return;
		m_IsDraggingForDock = false;
		DockSystem::Get().EndDrag(this, mx, my);
	}

	bool uiWindow::IsInResizeZone(float mx, float my) const
	{
		float s = DockSystem::Get().GetDpiScale();
		const float zx = m_RectX + m_RectWidth - 15.0f * s;
		const float zy = m_RectY + m_RectHeight - 15.0f * s;
		return (mx >= zx && mx <= m_RectX + m_RectWidth && my >= zy && my <= m_RectY + m_RectHeight);
	}

	void uiWindow::SetResizeCursor(bool isResizeZone)
	{
		GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
		glfwSetCursor(w, glfwCreateStandardCursor(isResizeZone ? GLFW_RESIZE_NWSE_CURSOR : GLFW_ARROW_CURSOR));
	}

	void uiWindow::UpdateResizeCursor(ResizeEdge edge) const
	{
		GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
		GLFWcursor* c = nullptr;
		if (m_IsDocked) { glfwSetCursor(w, glfwCreateStandardCursor(GLFW_ARROW_CURSOR)); return; }
		switch (edge)
		{
		case ResizeEdge::Left: case ResizeEdge::Right:     c = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR); break;
		case ResizeEdge::Top:  case ResizeEdge::Bottom:    c = glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR); break;
		case ResizeEdge::TopLeft: case ResizeEdge::BottomRight: c = glfwCreateStandardCursor(GLFW_RESIZE_NWSE_CURSOR); break;
		case ResizeEdge::TopRight: case ResizeEdge::BottomLeft: c = glfwCreateStandardCursor(GLFW_RESIZE_NESW_CURSOR); break;
		default: c = glfwCreateStandardCursor(GLFW_ARROW_CURSOR); break;
		}
		glfwSetCursor(w, c);
	}

	ResizeEdge uiWindow::GetResizeEdge(float mx, float my) const
	{
		float s = DockSystem::Get().GetDpiScale();
		const int edge = m_EdgeSize * s;
		const float left = m_RectX, right = m_RectX + m_RectWidth;
		const float top = m_RectY, bottom = m_RectY + m_RectHeight;

		const bool onL = (mx >= left && mx <= left + edge);
		const bool onR = (mx >= right - edge && mx <= right);
		const bool onT = (my >= top && my <= top + edge);
		const bool onB = (my >= bottom - edge && my <= bottom);

		if (onL && onT) return ResizeEdge::TopLeft;
		if (onL && onB) return ResizeEdge::BottomLeft;
		if (onR && onT) return ResizeEdge::TopRight;
		if (onR && onB) return ResizeEdge::BottomRight;
		if (onL) return ResizeEdge::Left;
		if (onR) return ResizeEdge::Right;
		if (onT) return ResizeEdge::Top;
		if (onB) return ResizeEdge::Bottom;
		return ResizeEdge::None;
	}

	bool uiWindow::OnEvent(Event& event)
	{
		if (!m_IsVisible) return false;
		float s = DockSystem::Get().GetDpiScale();
		float closeBtnSize = m_CloseButtonSize * s;

		for (auto it = m_Buttons.rbegin(); it != m_Buttons.rend(); ++it)
		{
			if ((*it)->OnEvent(event, m_RectX, m_RectY, m_IsVisible))
			{
				event.m_Handled = true;
				return true;
			}
		}

		EventDispatcher dispatcher(event);

		//if (dispatcher.Dispatch<MouseButtonPressedEvent>([this, s, closeBtnSize](MouseButtonPressedEvent& e) -> bool
		//	{
		//		if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

		//		const float mx = e.GetMouseX();
		//		const float my = e.GetMouseY();

		//		if (m_ShowTitleBar)
		//		{
		//			const bool inTitle = (mx >= m_RectX && mx <= m_RectX + m_RectWidth && my >= m_RectY && my <= m_RectY + 40.0f * s);

		//			const float closeX = m_RectX + m_RectWidth - closeBtnSize - 10.0f * s;
		//			const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
		//			const bool inClose = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);

		//			if (inClose)
		//			{
		//				m_IsVisible = false;
		//				if (m_IsDocked) DockSystem::Get().UndockWindow(this);
		//				return true;
		//			}

		//			if (inTitle)
		//			{
		//				StartDrag(mx, my);
		//				return true;
		//			}
		//		}

		//		if (!m_IsDocked)
		//		{
		//			const ResizeEdge edge = GetResizeEdge(mx, my);
		//			if (edge != ResizeEdge::None)
		//			{
		//				m_IsResizing = true;
		//				m_ResizeEdge = edge;
		//				m_ResizeStartX = mx; m_ResizeStartY = my;
		//				m_ResizeStartRectX = m_RectX; m_ResizeStartRectY = m_RectY;
		//				m_ResizeStartWidth = m_RectWidth; m_ResizeStartHeight = m_RectHeight;
		//				return true;
		//			}
		//		}

		//		return false;
		//	})) return true;
		if (dispatcher.Dispatch<MouseButtonPressedEvent>([this, s, closeBtnSize](MouseButtonPressedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

				const float mx = e.GetMouseX();
				const float my = e.GetMouseY();

				if (m_ShowTitleBar)
				{
					const bool inTitle = (mx >= m_RectX && mx <= m_RectX + m_RectWidth && my >= m_RectY && my <= m_RectY + 35.0f * s);

					const float closeX = m_RectX + m_RectWidth - closeBtnSize - 10.0f * s;
					const float closeY = m_RectY + (35.0f * s - closeBtnSize) * 0.5f;
					const bool inClose = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);

					if (inClose)
					{
						m_IsVisible = false;
						if (m_IsDocked) DockSystem::Get().UndockWindow(this);
						return true;
					}

					if (inTitle)
					{
						StartDrag(mx, my);
						return true;
					}
				}

				if (!m_IsDocked)
				{
					const ResizeEdge edge = GetResizeEdge(mx, my);
					if (edge != ResizeEdge::None)
					{
						m_IsResizing = true;
						m_ResizeEdge = edge;
						m_ResizeStartX = mx; m_ResizeStartY = my;
						m_ResizeStartRectX = m_RectX; m_ResizeStartRectY = m_RectY;
						m_ResizeStartWidth = m_RectWidth; m_ResizeStartHeight = m_RectHeight;
						return true;
					}
				}

				return false;
			})) return true;

		if (dispatcher.Dispatch<MouseMovedEvent>([this, s, closeBtnSize](MouseMovedEvent& e) -> bool
			{
				const float mx = e.GetX();
				const float my = e.GetY();

				//if (m_ShowTitleBar)
				//{
				//	const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
				//	const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
				//	m_CloseButtonHovered = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);
				//}
				//else
				//{
				//	m_CloseButtonHovered = false;
				//}
				if (m_ShowTitleBar)
				{
					const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
					const float closeY = m_RectY + (35.0f * s - closeBtnSize) * 0.5f;
					m_CloseButtonHovered = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);
				}
				else
				{
					m_CloseButtonHovered = false;
				}

				if (m_IsDraggingForDock)
				{
					OnDragMove(mx, my);
					return true;
				}

				if (m_IsDragging)
				{
					const float dx = mx - m_DragStartX;
					const float dy = my - m_DragStartY;
					m_RectX = m_WindowStartX + dx;
					m_RectY = m_WindowStartY + dy;
					return true;
				}

				SetResizeCursor(IsInResizeZone(mx, my));

				if (m_IsResizing)
				{
					const float dx = mx - m_ResizeStartX;
					const float dy = my - m_ResizeStartY;
					float nx = m_ResizeStartRectX, ny = m_ResizeStartRectY;
					float nw = m_ResizeStartWidth, nh = m_ResizeStartHeight;

					switch (m_ResizeEdge)
					{
					case ResizeEdge::Left:   nw = m_ResizeStartWidth - dx; if (nw >= m_MinWidth * s) { nx = m_ResizeStartRectX + dx; m_RectWidth = nw; m_RectX = nx; } break;
					case ResizeEdge::Right:  nw = m_ResizeStartWidth + dx; if (nw >= m_MinWidth * s) m_RectWidth = nw; break;
					case ResizeEdge::Top:    nh = m_ResizeStartHeight - dy; if (nh >= m_MinHeight * s) { ny = m_ResizeStartRectY + dy; m_RectHeight = nh; m_RectY = ny; } break;
					case ResizeEdge::Bottom: nh = m_ResizeStartHeight + dy; if (nh >= m_MinHeight * s) m_RectHeight = nh; break;
					default: break;
					}
					return true;
				}

				UpdateResizeCursor(GetResizeEdge(mx, my));
				return false;
			})) return true;

		if (dispatcher.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

				if (m_IsDraggingForDock)
				{
					EndDrag(e.GetMouseX(), e.GetMouseY());
					return true;
				}
				if (m_IsDragging) { m_IsDragging = false; return true; }
				if (m_IsResizing) { m_IsResizing = false; UpdateResizeCursor(ResizeEdge::None); return true; }
				return false;
			})) return true;

		return false;
	}

}
