#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "uiStatusBar.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Core/Log.h"
#include "TextRenderer.h"
#include "Frostnux/Managers/Theme.h"
#include "../uiLayer.h"

namespace Frostnux
{

	uiStatusBar::uiStatusBar()
		: Layer("StatusBar")
	{
	}

	uiStatusBar::~uiStatusBar()
	{
	}

	void uiStatusBar::OnAttach()
	{
		FX_CORE_INFO("uiStatusBar attached");
	}

	void uiStatusBar::OnDetach()
	{
		FX_CORE_INFO("uiStatusBar detached");
	}

	void uiStatusBar::OnUpdate(float deltaTime)
	{
		Application &app = Application::Get();
		int width = (int)app.GetWindow().GetWidth();
		int height = (int)app.GetWindow().GetHeight();
		if (width == 0 || height == 0)
			return;

		DrawProgress();
		DrawText();
	}

	bool uiStatusBar::OnEvent(Event &event)
	{
		return false;
	}

	void uiStatusBar::SetStatusText(const std::string &text)
	{
		m_StatusText = text;
	}

	void uiStatusBar::SetProgress(float progress)
	{
		m_Progress = std::clamp(progress, -1.0f, 1.0f);
	}

	void uiStatusBar::DrawText()
	{
		Application &app = Application::Get();
		m_Height = 35.0f * uiLayer::GetDpiScale();
		float width = (float)app.GetWindow().GetWidth();
		float height = (float)app.GetWindow().GetHeight();
		float y = height - m_Height;

		auto [r, g, b] = ThemeManager::GetBGColor();
		const int kSteps = 6;
		for (int i = 0; i < kSteps; ++i)
		{
			const float t = static_cast<float>(i) / kSteps;
			const float segY = y + t * m_Height;
			const float segH = m_Height / kSteps + 1.0f;
			const float dim = 1.0f - t * 0.15f;
			Renderer2D::DrawRoundedQuad(0.0f, segY, width, segH, 12.0f, std::min((r + 0.01f) * dim, 1.0f), std::min((g + 0.01f) * dim, 1.0f), std::min((b + 0.03f) * dim, 1.0f), 1.0f);
		}

		float textY = y + (m_Height - TextRenderer::Get().GetTextHeight()) / 2;

		if (ThemeManager::IsContrastTheme())
		{
			r = g = b = 1.0f;
		}
		else if (ThemeManager::IsDarkTheme())
		{
			r = g = b = 0.85f;
		}
		else
		{
			r = g = b = 0.15f;
		}

		float leftX = 10.0f;
		TextRenderer::Get().DrawTextUTF8(m_StatusText, leftX, textY, r, g, b, 1.0f);
		
		float rightTextOffset = 10.0f;
		GLFWwindow* win = static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow());
		if (glfwGetWindowAttrib(win, GLFW_MAXIMIZED) != GLFW_TRUE)
		{
			rightTextOffset = 40.0f;

			float gripSize = 25.0f;
			float startX = width - 5.0f - gripSize;
			float startY = textY + m_Height - gripSize;

			Renderer2D::DrawTriangle(startX + 2.5f, textY + m_Height - 15.0f, width - 5.0f, startY - 10.0f, width - 5.0f, textY + m_Height - 15.0f, 0.5f, 0.5f, 0.5f, 1.0f);
		}

		if (!m_RightText.empty())
		{
			const float tw = TextRenderer::Get().GetTextWidth(m_RightText);
			TextRenderer::Get().DrawTextUTF8(m_RightText, width - rightTextOffset - tw - 6.0f, textY, 0.92f, 0.58f, 0.36f, 1.0f);
		}
	}

	void uiStatusBar::DrawProgress() const
	{
		if (m_Progress < 0.0f)
			return;

		Application& app = Application::Get();
		float width = (float)app.GetWindow().GetWidth();
		float height = (float)app.GetWindow().GetHeight();

		float barW = 200.0f;
		float barH = 18.0f;
		float barX = width - 150.0f - barW;
		float barY = height - 10.0f - barH;

		Renderer2D::DrawRoundedQuad(barX, barY, barW, barH, 12.0f, 0.12f, 0.12f, 0.15f, 1.0f);

		float fillW = barW * m_Progress;
		if (fillW > 0.0f)
		{
			Color fillColor = { 0.0f, 0.8f, 1.0f, 1.0f };
			Renderer2D::DrawRoundedQuad(barX, barY, fillW, barH, 12.0f, fillColor.r, fillColor.g, fillColor.b, fillColor.a);

			Color glowColor = { 0.0f, 0.8f, 1.0f, 0.5f };
			Renderer2D::DrawRoundedQuad(barX + fillW - 4.0f, barY - 2.0f, 4.0f, barH + 4.0f, 12.0f, glowColor.r, glowColor.g, glowColor.b, glowColor.a);
		}

		Color borderColor = { 0.3f, 0.3f, 0.35f, 1.0f };
		Renderer2D::DrawLine(barX, barY, barX + barW, barY, 1.0f, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
		Renderer2D::DrawLine(barX, barY + barH, barX + barW, barY + barH, 1.0f, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
		Renderer2D::DrawLine(barX, barY, barX, barY + barH, 1.0f, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
		Renderer2D::DrawLine(barX + barW, barY, barX + barW, barY + barH, 1.0f, borderColor.r, borderColor.g, borderColor.b, borderColor.a);

		char buf[32];
		snprintf(buf, sizeof(buf), "%d%%", (int)(m_Progress * 100.0f));

		float textW = TextRenderer::Get().GetTextWidth(buf);
		float textX = barX + (barW - textW) * 0.5f;
		float textY = barY + (barH - TextRenderer::Get().GetTextHeight()) * 0.5f;

		TextRenderer::Get().DrawTextUTF8(buf, textX, textY, 1.0f, 1.0f, 1.0f, 1.0f);
	}

	void uiStatusBar::SetRightText(const std::string& text)
	{
		m_RightText = text;
	}

}
