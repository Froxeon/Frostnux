#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Theme.h"
#include "uiWindow.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Core/Log.h"
#include "Frostnux/Events/Event.h"
#include "Frostnux/Events/ApplicationEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "Frostnux/Events/MouseEvent.h"
#include "../CodeEditor/CodeEditor.h"
#include "MouseCircle.h"

#include <unordered_map>

namespace Frostnux {

	namespace {

		constexpr float kPanelCornerRadius = 12.0f;
		constexpr float kTitleBarHeight = 35.0f;
		constexpr int kShadowSteps = 7;
		constexpr float kShadowStartAlpha = 0.1f;
		constexpr float kShadowSpread = 5.0f;
		constexpr float kPanelSurfaceLift = 0.05f;
		constexpr float kPanelSurfaceAlpha = 0.9f;
		constexpr float kContrastOutlineAlpha = 0.55f;
		constexpr float kContrastTitleLift = 0.06f;
		constexpr float kTitleStripLift = 0.001f;
		constexpr float kCloseButtonMargin = 5.0f;
		constexpr float kCloseButtonRowHeight = 30.0f;
		constexpr float kCloseGlyphPad = 5.0f;
		constexpr float kCloseGlyphThickness = 2.0f;
		constexpr float kTitleInkOffsetX = 12.0f;
		constexpr float kTitleInkOffsetY = 8.0f;
		constexpr float kResizeGripSide = 12.0f;
		constexpr float kResizeGripInk = 0.5f;

		std::unordered_map<int, GLFWcursor*> s_CursorCache;

		GLFWcursor* GetStandardCursor(int type)
		{
			auto it = s_CursorCache.find(type);
			if (it != s_CursorCache.end())
				return it->second;

			GLFWcursor* c = glfwCreateStandardCursor(type);
			s_CursorCache[type] = c;
			return c;
		}

	}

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
		const float s = DockSystem::Get().GetDpiScale();
		const float titleHeight = kTitleBarHeight * s;
		const float closeSize = m_CloseButtonSize * s;

		auto drawShadow = [&]()
			{
				for (int i = 0; i < kShadowSteps; ++i)
				{
					const float t = static_cast<float>(i) / (kShadowSteps - 1);
					const float alpha = kShadowStartAlpha * (1.0f - t);
					const float offset = kShadowSpread * s * (1.0f - t);
					Renderer2D::DrawRoundedQuad(m_RectX, m_RectY, m_RectWidth + offset, m_RectHeight + offset, kPanelCornerRadius, 0, 0, 0, alpha);
				}
			};

		auto resolvePanelColor = [&]()
			{
				if (ThemeManager::IsContrastTheme())
				{
					m_Color[0] = 0.0f;
					m_Color[1] = 0.0f;
					m_Color[2] = 0.0f;
					m_Color[3] = 1.0f;
					return;
				}

				auto [bgR, bgG, bgB] = ThemeManager::GetBGColor();
				m_Color[0] = std::min(bgR + kPanelSurfaceLift, 1.0f);
				m_Color[1] = std::min(bgG + kPanelSurfaceLift, 1.0f);
				m_Color[2] = std::min(bgB + kPanelSurfaceLift, 1.0f);
				m_Color[3] = kPanelSurfaceAlpha;
			};

		auto drawContrastOutline = [&]()
			{
				const float thickness = std::max(1.0f, s);
				const float left = m_RectX;
				const float top = m_RectY;
				const float right = m_RectX + m_RectWidth;
				const float bottom = m_RectY + m_RectHeight;

				Renderer2D::DrawLine(left, top, right, top, thickness, 1.0f, 1.0f, 1.0f, kContrastOutlineAlpha);
				Renderer2D::DrawLine(left, bottom, right, bottom, thickness, 1.0f, 1.0f, 1.0f, kContrastOutlineAlpha);
				Renderer2D::DrawLine(left, top, left, bottom, thickness, 1.0f, 1.0f, 1.0f, kContrastOutlineAlpha);
				Renderer2D::DrawLine(right, top, right, bottom, thickness, 1.0f, 1.0f, 1.0f, kContrastOutlineAlpha);
			};

		auto drawCloseGlyph = [&]()
			{
				const float closeX = m_RectX + m_RectWidth - closeSize - kCloseButtonMargin * s;
				const float closeY = m_RectY + (kCloseButtonRowHeight * s - closeSize) * 0.5f;

				auto* glfwWin = static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow());
				if (glfwWin)
				{
					double mxd = 0.0, myd = 0.0;
					glfwGetCursorPos(glfwWin, &mxd, &myd);

					const float mxl = static_cast<float>(mxd);
					const float myl = static_cast<float>(myd);
					const float mxp = mxl * s;
					const float myp = myl * s;

					auto hit = [&](float mx, float my)
						{
							return mx >= closeX && mx <= closeX + closeSize && my >= closeY && my <= closeY + closeSize;
						};

					m_CloseButtonHovered = hit(mxl, myl) || hit(mxp, myp);
				}

				if (m_CloseButtonHovered)
					Renderer2D::DrawQuad(closeX, closeY, closeSize, closeSize, 1.0f, 0.2f, 0.2f, 0.9f);

				const float ink = ThemeManager::Foreground();
				const float pad = kCloseGlyphPad * s;

				Renderer2D::DrawLine(closeX + pad, closeY + pad, closeX + closeSize - pad, closeY + closeSize - pad, kCloseGlyphThickness * s, ink, ink, ink, 1.0f);
				Renderer2D::DrawLine(closeX + closeSize - pad, closeY + pad, closeX + pad, closeY + closeSize - pad, kCloseGlyphThickness * s, ink, ink, ink, 1.0f);
			};

		drawShadow();

		DrawHighlightedRectBorder(m_RectX, m_RectY, m_RectWidth, m_RectHeight, std::max(100, (int)(std::max(m_RectWidth, m_RectHeight) / (5.0f * s))));

		resolvePanelColor();
		Renderer2D::DrawRoundedQuad(m_RectX, m_RectY, m_RectWidth, m_RectHeight, kPanelCornerRadius, m_Color[0], m_Color[1], m_Color[2], m_Color[3]);

		if (ThemeManager::IsContrastTheme())
			drawContrastOutline();

		if (m_ShowTitleBar)
		{
			const float lift = ThemeManager::IsContrastTheme() ? kContrastTitleLift : kTitleStripLift;
			Renderer2D::DrawRoundedQuad(m_RectX, m_RectY, m_RectWidth, titleHeight, kPanelCornerRadius,
				std::min(m_Color[0] + lift, 1.0f), std::min(m_Color[1] + lift, 1.0f), std::min(m_Color[2] + lift, 1.0f), 1.0f);

			DrawTitle();
			drawCloseGlyph();
		}

		DrawResizeGrip();

		for (auto* btn : m_Buttons)
			btn->OnUpdate(m_RectX, m_RectY, m_IsVisible);
	}

	void uiWindow::DrawTitle() const
	{
		float s = DockSystem::Get().GetDpiScale();
		const float ink = ThemeManager::Foreground();
		TextRenderer::Get().DrawTextUTF8(m_name, m_RectX + kTitleInkOffsetX * s, m_RectY + kTitleInkOffsetY * s, ink, ink, ink, 1.0f);
	}

	void uiWindow::DrawResizeGrip() const
	{
		if (!m_IsVisible) return;
		float s = DockSystem::Get().GetDpiScale();
		const float gs = kResizeGripSide * s;
		Renderer2D::DrawTriangle(m_RectX + m_RectWidth - gs, m_RectY + m_RectHeight, m_RectX + m_RectWidth, m_RectY + m_RectHeight - gs, m_RectX + m_RectWidth, m_RectY + m_RectHeight, kResizeGripInk, kResizeGripInk, kResizeGripInk, kResizeGripInk);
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
		glfwSetCursor(w, GetStandardCursor(isResizeZone ? GLFW_RESIZE_NWSE_CURSOR : GLFW_ARROW_CURSOR));
	}

	void uiWindow::UpdateResizeCursor(ResizeEdge edge) const
	{
		GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
		if (m_IsDocked) { glfwSetCursor(w, GetStandardCursor(GLFW_ARROW_CURSOR)); return; }

		int type = GLFW_ARROW_CURSOR;
		switch (edge)
		{
		case ResizeEdge::Left: case ResizeEdge::Right:			type = GLFW_HRESIZE_CURSOR; break;
		case ResizeEdge::Top:  case ResizeEdge::Bottom:			type = GLFW_VRESIZE_CURSOR; break;
		case ResizeEdge::TopLeft: case ResizeEdge::BottomRight:	type = GLFW_RESIZE_NWSE_CURSOR; break;
		case ResizeEdge::TopRight: case ResizeEdge::BottomLeft:	type = GLFW_RESIZE_NESW_CURSOR; break;
		default:												type = GLFW_ARROW_CURSOR; break;
		}
		glfwSetCursor(w, GetStandardCursor(type));
	}

	ResizeEdge uiWindow::GetResizeEdge(float mx, float my) const
	{
		float s = DockSystem::Get().GetDpiScale();
		const int edge = m_EdgeSize * (int)s;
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
		float titleH = 35.0f * s;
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

		bool handled = false;

		dispatcher.Dispatch<MouseButtonPressedEvent>([this, s, titleH, closeBtnSize, &handled](MouseButtonPressedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

				const float mx = e.GetMouseX();
				const float my = e.GetMouseY();

				if (m_ShowTitleBar)
				{
					const bool inTitle = (mx >= m_RectX && mx <= m_RectX + m_RectWidth && my >= m_RectY && my <= m_RectY + titleH);

					const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
					const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
					const bool inClose = (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize);

					if (inClose)
					{
						e.m_Handled = true;
						m_IsVisible = false;
						if (m_IsDocked) DockSystem::Get().UndockWindow(this);
						handled = true;
						return true;
					}

					if (inTitle)
					{
						StartDrag(mx, my);
						handled = true;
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
						handled = true;
						return true;
					}
				}

				return false;
			});
		if (handled) return true;

		dispatcher.Dispatch<MouseMovedEvent>([this, s, titleH, closeBtnSize, &handled](MouseMovedEvent& e) -> bool
			{
				const float mx = e.GetX();
				const float my = e.GetY();

				if (m_ShowTitleBar)
				{
					const float closeX = m_RectX + m_RectWidth - closeBtnSize - 5.0f * s;
					const float closeY = m_RectY + (30.0f * s - closeBtnSize) * 0.5f;
					if (mx >= closeX && mx <= closeX + closeBtnSize && my >= closeY && my <= closeY + closeBtnSize)
						m_CloseButtonHovered = true;
				}

				if (m_IsDraggingForDock)
				{
					OnDragMove(mx, my);
					handled = true;
					return true;
				}

				if (m_IsDragging)
				{
					const float dx = mx - m_DragStartX;
					const float dy = my - m_DragStartY;
					m_RectX = m_WindowStartX + dx;
					m_RectY = m_WindowStartY + dy;
					handled = true;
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
					case ResizeEdge::Left:		nw = m_ResizeStartWidth - dx; if (nw >= m_MinWidth * s) { nx = m_ResizeStartRectX + dx; m_RectWidth = nw; m_RectX = nx; } break;
					case ResizeEdge::Right:		nw = m_ResizeStartWidth + dx; if (nw >= m_MinWidth * s) m_RectWidth = nw; break;
					case ResizeEdge::Top:		nh = m_ResizeStartHeight - dy; if (nh >= m_MinHeight * s) { ny = m_ResizeStartRectY + dy; m_RectHeight = nh; m_RectY = ny; } break;
					case ResizeEdge::Bottom:	nh = m_ResizeStartHeight + dy; if (nh >= m_MinHeight * s) m_RectHeight = nh; break;
					default: break;
					}
					handled = true;
					return true;
				}

				UpdateResizeCursor(GetResizeEdge(mx, my));
				return false;
			});
		if (handled) return true;

		dispatcher.Dispatch<MouseButtonReleasedEvent>([this, &handled](MouseButtonReleasedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

				if (m_IsDraggingForDock)
				{
					EndDrag(e.GetMouseX(), e.GetMouseY());
					handled = true;
					return true;
				}
				if (m_IsDragging) { m_IsDragging = false; handled = true; return true; }
				if (m_IsResizing) { m_IsResizing = false; UpdateResizeCursor(ResizeEdge::None); handled = true; return true; }
				return false;
			});
		if (handled) return true;

		return false;
	}

}
