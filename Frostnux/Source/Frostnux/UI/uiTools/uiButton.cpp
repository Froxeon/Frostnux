#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Theme.h"
#include "uiButton.h"
#include "MouseCircle.h"
#include "TextRenderer.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/MouseButtonCodes.h"

namespace Frostnux {

	namespace
	{
		constexpr float kCornerRadius = 12.0f;
		constexpr float kHoverFillContrast = 0.30f;
		constexpr float kHoverAlphaDrop = 0.1f;
		constexpr float kOutlineThickness = 1.0f;
		constexpr float kTooltipPadding = 8.0f;
		constexpr float kTooltipGap = 5.0f;
		constexpr float kTooltipDelay = 0.5f;
		constexpr float kTooltipAlphaDark = 0.85f;
		constexpr float kTooltipAlphaLight = 0.95f;
		constexpr float kTooltipInkAlpha = 0.9f;
	}

	// uiButton
	uiButton::uiButton(const std::string& text, float x, float y, float width, float height, ButtonStyles style)
		: m_Text(text), m_X(x), m_Y(y), m_Width(width), m_Height(height), m_ButtonStyle(style)
	{
		const float surface = ThemeManager::SurfaceBase();
		m_Color[0] = surface;
		m_Color[1] = surface;
		m_Color[2] = surface;
		m_Color[3] = 1.0f;
	}

	uiButton::~uiButton() {}

	static bool IsSegmentIntersectCircle(float x1, float y1, float x2, float y2,
		float cx, float cy, float radius)
	{
		float dx = x2 - x1;
		float dy = y2 - y1;
		float t = ((cx - x1) * dx + (cy - y1) * dy) / (dx * dx + dy * dy);
		t = std::max(0.0f, std::min(1.0f, t));
		float closestX = x1 + t * dx;
		float closestY = y1 + t * dy;
		float distSq = (closestX - cx) * (closestX - cx) + (closestY - cy) * (closestY - cy);
		return distSq <= radius * radius;
	}

	void uiButton::Draw(float parentX, float parentY) const
	{
		float absX = parentX + m_X;
		float absY = parentY + m_Y;

		float r = m_Color[0], g = m_Color[1], b = m_Color[2];

		if (m_UseThemeColor)
		{
			r = g = b = ThemeManager::SurfaceBase();
		}

		if (m_Hovered)
		{
			const float delta = ThemeManager::HoverDelta();
			r = std::clamp(r + delta, 0.0f, 1.0f);
			g = std::clamp(g + delta, 0.0f, 1.0f);
			b = std::clamp(b + delta, 0.0f, 1.0f);
		}

		if (m_ButtonStyle != ButtonStyles::NoBackgroundOrLine)
		{
			if (m_ButtonStyle != ButtonStyles::NoBackground)
			{
				Renderer2D::DrawRoundedQuad(absX, absY, m_Width, m_Height, kCornerRadius, r, g, b, m_Color[3]);
			}
			else
			{
				if (m_Hovered)
				{
					if (ThemeManager::IsContrastTheme())
						Renderer2D::DrawRoundedQuad(absX, absY, m_Width, m_Height, kCornerRadius, kHoverFillContrast, kHoverFillContrast, kHoverFillContrast, 1.0f);
					else
						Renderer2D::DrawRoundedQuad(absX, absY, m_Width, m_Height, kCornerRadius, r, g, b, m_Color[3] - kHoverAlphaDrop);
				}
			}

			if (m_ButtonStyle != ButtonStyles::NoLine)
			{
				auto& circle = MouseCircle::Get();
				float cx = circle.GetX(), cy = circle.GetY();
				float radius = circle.GetRadius();

				const float outlineInk[3] = { 0.3f, 0.3f, 0.3f };
				const float idleAlpha = 0.01f;
				const float hoverAlpha = 0.3f;

				int segments = std::max(4, (int)(std::max(m_Width, m_Height) / 8.0f));

				auto drawSegment = [&](float x1, float y1, float x2, float y2)
					{
						float dx = x2 - x1;
						float dy = y2 - y1;
						const float lenSq = dx * dx + dy * dy;

						float t = 0.0f;
						if (lenSq > 0.0f)
						{
							t = ((cx - x1) * dx + (cy - y1) * dy) / lenSq;
							t = std::max(0.0f, std::min(1.0f, t));
						}

						const float closestX = x1 + t * dx;
						const float closestY = y1 + t * dy;
						const float dist = std::sqrt((closestX - cx) * (closestX - cx) + (closestY - cy) * (closestY - cy));

						float alpha = idleAlpha;
						if (dist < radius)
						{
							const float closeness = 1.0f - (dist / radius);
							alpha = idleAlpha + closeness * (hoverAlpha - idleAlpha);
						}

						Renderer2D::DrawLine(x1, y1, x2, y2, kOutlineThickness, outlineInk[0], outlineInk[1], outlineInk[2], alpha);
					};
				for (int i = 0; i < segments; ++i)
				{
					float t0 = (float)i / segments;
					float t1 = (float)(i + 1) / segments;

					drawSegment(absX + m_Width * t0, absY, absX + m_Width * t1, absY);
					drawSegment(absX + m_Width * t0, absY + m_Height, absX + m_Width * t1, absY + m_Height);
					drawSegment(absX, absY + m_Height * t0, absX, absY + m_Height * t1);
					drawSegment(absX + m_Width, absY + m_Height * t0, absX + m_Width, absY + m_Height * t1);
				}
			}
			else
			{
				auto& circle = MouseCircle::Get();
				const bool spotlightOn = circle.IsIntersectingRect(absX, absY, m_Width, m_Height);

				const float inkLevel = spotlightOn ? 0.5f : 0.3f;
				const float lineAlpha = spotlightOn ? 0.3f : 0.05f;

				Renderer2D::DrawLine(absX, absY, absX + m_Width, absY, kOutlineThickness, inkLevel, inkLevel, inkLevel, lineAlpha);
				Renderer2D::DrawLine(absX, absY + m_Height, absX + m_Width, absY + m_Height, kOutlineThickness, inkLevel, inkLevel, inkLevel, lineAlpha);
				Renderer2D::DrawLine(absX, absY, absX, absY + m_Height, kOutlineThickness, inkLevel, inkLevel, inkLevel, lineAlpha);
				Renderer2D::DrawLine(absX + m_Width, absY, absX + m_Width, absY + m_Height, kOutlineThickness, inkLevel, inkLevel, inkLevel, lineAlpha);
			}
		}
		else
		{
			if (m_Hovered)
			{
				if (ThemeManager::IsContrastTheme())
					Renderer2D::DrawRoundedQuad(absX, absY, m_Width, m_Height, kCornerRadius, kHoverFillContrast, kHoverFillContrast, kHoverFillContrast, 1.0f);
				else
					Renderer2D::DrawRoundedQuad(absX, absY, m_Width, m_Height, kCornerRadius, r, g, b, m_Color[3] - kHoverAlphaDrop);
			}

			auto& circle = MouseCircle::Get();
			float cx = circle.GetX(), cy = circle.GetY(), radius = circle.GetRadius();

			const float outlineInk[3] = { 0.3f, 0.3f, 0.3f };
			const float spotlightInk[3] = { 0.5f, 0.5f, 0.5f };
			const float spotlightAlpha = 0.5f;
			const float idleAlpha = 0.05f;

			int segments = std::max(30, (int)(std::max(m_Width, m_Height) / 5.0f));

			auto drawSegment = [&](float x1, float y1, float x2, float y2)
				{
					const bool spotlighted = IsSegmentIntersectCircle(x1, y1, x2, y2, cx, cy, radius);
					if (spotlighted)
						Renderer2D::DrawLine(x1, y1, x2, y2, kOutlineThickness, spotlightInk[0], spotlightInk[1], spotlightInk[2], spotlightAlpha);
					else
						Renderer2D::DrawLine(x1, y1, x2, y2, kOutlineThickness, outlineInk[0], outlineInk[1], outlineInk[2], idleAlpha);
				};

			for (int i = 0; i < segments; ++i)
			{
				float t0 = (float)i / segments;
				float t1 = (float)(i + 1) / segments;

				drawSegment(absX + m_Width * t0, absY, absX + m_Width * t1, absY);
				drawSegment(absX + m_Width * t0, absY + m_Height, absX + m_Width * t1, absY + m_Height);
				drawSegment(absX, absY + m_Height * t0, absX, absY + m_Height * t1);
				drawSegment(absX + m_Width, absY + m_Height * t0, absX + m_Width, absY + m_Height * t1);
			}
		}

		float textWidth = TextRenderer::Get().GetTextWidth(m_Text);
		float textHeight = TextRenderer::Get().GetTextHeight();
		float textX = absX + (m_Width - textWidth) / 2;
		float textY = absY + (m_Height - textHeight) / 2;

		const float ink = ThemeManager::TextOnSurface();
		TextRenderer::Get().DrawTextUTF8(m_Text, textX, textY, ink, ink, ink, 1.0f);
	}

	bool uiButton::IsPointInside(float px, float py, float parentX, float parentY) const
	{
		float absX = parentX + m_X;
		float absY = parentY + m_Y;
		return (px >= absX && px <= absX + m_Width && py >= absY && py <= absY + m_Height);
	}

	void uiButton::OnUpdate(float parentX, float parentY, bool parentVisible)
	{
		if (!parentVisible) return;
		Draw(parentX, parentY);
	}

	bool uiButton::OnEvent(Event& event, float parentX, float parentY, bool parentVisible)
	{
		if (!parentVisible) return false;

		if (event.GetEventType() == EventType::MouseMoved)
		{
			MouseMovedEvent& e = (MouseMovedEvent&)event;
			bool inside = IsPointInside(e.GetX(), e.GetY(), parentX, parentY);
			if (inside != m_Hovered)
			{
				m_Hovered = inside;
				if (inside)
				{
					m_HoverTimer = 0.0f;
					m_ShowTooltip = false;
				}
				else
				{
					m_ShowTooltip = false;
				}
			}
			return false;
		}
		else if (event.GetEventType() == EventType::MouseButtonPressed)
		{
			MouseButtonPressedEvent& e = (MouseButtonPressedEvent&)event;
			if (e.GetMouseButton() == FX_MOUSE_BUTTON_LEFT && IsPointInside(e.GetMouseX(), e.GetMouseY(), parentX, parentY))
			{
				m_Pressed = true;
				m_Hovered = true;
				return true;
			}
		}
		else if (event.GetEventType() == EventType::MouseButtonReleased)
		{
			MouseButtonReleasedEvent& e = (MouseButtonReleasedEvent&)event;
			if (e.GetMouseButton() == FX_MOUSE_BUTTON_LEFT)
			{
				const bool fire = m_Pressed && IsPointInside(e.GetMouseX(), e.GetMouseY(), parentX, parentY);
				const bool wasPressed = m_Pressed;
				m_Pressed = false;
				if (fire && m_Callback) m_Callback();
				return wasPressed;
			}
		}
		return false;
	}

	void uiButton::OnTooltipUpdate(float deltaTime) 
	{
		if (m_Hovered && !m_ShowTooltip)
		{
			m_HoverTimer += deltaTime;
			if (m_HoverTimer >= kTooltipDelay)
			{
				m_ShowTooltip = true;
			}
		}
	}

	void uiButton::DrawTooltip(float parentX, float parentY) const
	{
		if (!m_ShowTooltip || m_Tooltip.empty()) return;
		float absX = parentX + m_X;
		float absY = parentY + m_Y;

		float textWidth = TextRenderer::Get().GetTextWidth(m_Tooltip);
		float textHeight = TextRenderer::Get().GetTextHeight();
		const float tooltipW = textWidth + kTooltipPadding * 2;
		const float tooltipH = textHeight + kTooltipPadding * 2;
		const float tooltipX = absX + m_Width / 2 - tooltipW / 2;

		float tooltipY = absY + tooltipH - kTooltipGap;
		if (tooltipY < 0) tooltipY = absY + m_Height + kTooltipGap;

		const bool isDark = ThemeManager::IsDarkTheme();
		const float surface = isDark ? 0.10f : 0.98f;
		const float surfaceAlpha = isDark ? kTooltipAlphaDark : kTooltipAlphaLight;
		Renderer2D::DrawRoundedQuad(tooltipX, tooltipY, tooltipW, tooltipH, kCornerRadius, surface, surface, surface, surfaceAlpha);

		const float textCol = isDark ? 1.0f : 0.05f;
		const float textX = tooltipX + kTooltipPadding;
		const float textY = tooltipY + (tooltipH - textHeight) / 2;
		TextRenderer::Get().DrawTextUTF8(m_Tooltip, textX, textY, textCol, textCol, textCol, kTooltipInkAlpha);
	}

}
