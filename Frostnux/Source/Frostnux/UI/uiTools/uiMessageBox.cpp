#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Language.h"
#include "uiMessageBox.h"
#include "TextRenderer.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Events/MouseEvent.h"
#include <GLFW/glfw3.h>
#include <algorithm>

namespace Frostnux {

	uiMessageBox& uiMessageBox::Get()
	{
		static uiMessageBox instance;
		return instance;
	}

	void uiMessageBox::Open(const std::string& title, const std::string& message, std::function<void()> onConfirm)
	{
		m_Title = title;
		m_Message = message;
		m_OnConfirm = onConfirm;
		m_OnDiscard = nullptr;
		m_IsOpen = true;
	}

	void uiMessageBox::OpenWithDiscard(const std::string& title, const std::string& message, std::function<void()> onConfirm, std::function<void()> onDiscard)
	{
		m_Title = title;
		m_Message = message;
		m_OnConfirm = onConfirm;
		m_OnDiscard = onDiscard;
		m_IsOpen = true;
	}

	void uiMessageBox::CalculateLayout(float winW, float winH)
	{
		if (!TextRenderer::Get().IsInitialized())
		{
			m_BoxW = 400.0f;
			m_BoxH = 200.0f;
			m_BoxX = (winW - m_BoxW) * 0.5f;
			m_BoxY = (winH - m_BoxH) * 0.5f;
			return;
		}

		float titleW = TextRenderer::Get().GetTextWidth(m_Title);
		float msgW = TextRenderer::Get().GetTextWidth(m_Message);
		float maxContentW = std::max(titleW, msgW);

		m_BoxW = std::max(300.0f, maxContentW + 60.0f);
		if (m_OnDiscard)
			m_BoxW = std::max(m_BoxW, 400.0f);
		m_BoxW = std::min(m_BoxW, std::min(winW - 80.0f, 600.0f));

		int lines = 1;
		for (char c : m_Message) if (c == '\n') lines++;

		float lineH = TextRenderer::Get().GetLineHeight();
		m_BoxH = 40.0f + lineH + 20.0f + (lines * lineH) + 60.0f;

		m_BoxX = (winW - m_BoxW) * 0.5f;
		m_BoxY = (winH - m_BoxH) * 0.5f;
	}

	void uiMessageBox::Draw()
	{
		if (!m_IsOpen) return;

		auto& app = Application::Get();
		float winW = (float)app.GetWindow().GetWidth();
		float winH = (float)app.GetWindow().GetHeight();

		const nlohmann::json& j = LanguageManager::GetText();

		CalculateLayout(winW, winH);

		Renderer2D::DrawRoundedQuad(0, 0, winW, winH, 12.0f, 0.0f, 0.0f, 0.0f, 0.6f);

		Renderer2D::DrawRoundedQuad(m_BoxX, m_BoxY, m_BoxW, m_BoxH, 12.0f, 0.15f, 0.15f, 0.18f, 1.0f);
		Renderer2D::DrawLine(m_BoxX, m_BoxY, m_BoxX + m_BoxW, m_BoxY, 2.0f, 0.3f, 0.3f, 0.3f, 1.0f);
		Renderer2D::DrawLine(m_BoxX + m_BoxW, m_BoxY, m_BoxX + m_BoxW, m_BoxY + m_BoxH, 2.0f, 0.3f, 0.3f, 0.3f, 1.0f);
		Renderer2D::DrawLine(m_BoxX + m_BoxW, m_BoxY + m_BoxH, m_BoxX, m_BoxY + m_BoxH, 2.0f, 0.3f, 0.3f, 0.3f, 1.0f);
		Renderer2D::DrawLine(m_BoxX, m_BoxY + m_BoxH, m_BoxX, m_BoxY, 2.0f, 0.3f, 0.3f, 0.3f, 1.0f);

		if (TextRenderer::Get().IsInitialized())
		{
			TextRenderer::Get().DrawTextUTF8(m_Title, m_BoxX + 30, m_BoxY + 20, 1.0f, 1.0f, 1.0f, 1.0f);
			TextRenderer::Get().DrawTextUTF8(m_Message, m_BoxX + 30, m_BoxY + 60, 0.8f, 0.8f, 0.8f, 1.0f);
		}

		double mx, my;
		glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);
		float mouseX = (float)mx;
		float mouseY = (float)my;

		float btnW = 100.0f;
		float btnH = 36.0f;
		float btnY = m_BoxY + m_BoxH - 56.0f;

		const bool hasDiscard = static_cast<bool>(m_OnDiscard);

		float confirmX = m_BoxX + m_BoxW - (hasDiscard ? 360.0f : 240.0f);
		float discardX = m_BoxX + m_BoxW - 240.0f;
		float cancelX = m_BoxX + m_BoxW - 120.0f;

		m_HoverConfirm = (mouseX >= confirmX && mouseX <= confirmX + btnW && mouseY >= btnY && mouseY <= btnY + btnH);
		m_HoverDiscard = hasDiscard && (mouseX >= discardX && mouseX <= discardX + btnW && mouseY >= btnY && mouseY <= btnY + btnH);
		m_HoverCancel = (mouseX >= cancelX && mouseX <= cancelX + btnW && mouseY >= btnY && mouseY <= btnY + btnH);

		Renderer2D::DrawRoundedQuad(confirmX, btnY, btnW, btnH, 12.0f, m_HoverConfirm ? 0.8f : 0.5f, 0.2f, 0.2f, 1.0f);
		if (TextRenderer::Get().IsInitialized())
		{
			std::string confirmText = j.value("Confirm", "Confirm");
			float textW = TextRenderer::Get().GetTextWidth(confirmText);
			float textX = confirmX + (btnW - textW) * 0.5f;
			TextRenderer::Get().DrawTextUTF8(confirmText, textX, btnY + (btnH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1.0f, 1.0f, 1.0f, 1.0f);
		}

		if (hasDiscard)
		{
			Renderer2D::DrawRoundedQuad(discardX, btnY, btnW, btnH, 12.0f, m_HoverDiscard ? 0.4f : 0.3f, 0.3f, 0.3f, 1.0f);
			if (TextRenderer::Get().IsInitialized())
			{
				std::string discardText = j.value("Discard", "Don't Save");
				float textW = TextRenderer::Get().GetTextWidth(discardText);
				float textX = discardX + (btnW - textW) * 0.5f;
				TextRenderer::Get().DrawTextUTF8(discardText, textX, btnY + (btnH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1.0f, 1.0f, 1.0f, 1.0f);
			}
		}

		Renderer2D::DrawRoundedQuad(cancelX, btnY, btnW, btnH, 12.0f, m_HoverCancel ? 0.4f : 0.3f, 0.3f, 0.3f, 1.0f);
		if (TextRenderer::Get().IsInitialized())
		{
			std::string cancelText = j.value("Cancel", "Cancel");
			float textW = TextRenderer::Get().GetTextWidth(cancelText);
			float textX = cancelX + (btnW - textW) * 0.5f;
			TextRenderer::Get().DrawTextUTF8(cancelText, textX, btnY + (btnH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1.0f, 1.0f, 1.0f, 1.0f);
		}
	}

	bool uiMessageBox::OnEvent(Event& event)
	{
		if (!m_IsOpen) return false;

		EventDispatcher dispatcher(event);
		dispatcher.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& e)
			{
				if (e.GetMouseButton() == GLFW_MOUSE_BUTTON_LEFT)
				{
					float mx = e.GetMouseX();
					float my = e.GetMouseY();

					auto& app = Application::Get();
					float winW = (float)app.GetWindow().GetWidth();
					float winH = (float)app.GetWindow().GetHeight();

					CalculateLayout(winW, winH);

					float btnW = 100.0f;
					float btnH = 36.0f;
					float btnY = m_BoxY + m_BoxH - 56.0f;

					const bool hasDiscard = static_cast<bool>(m_OnDiscard);

					float confirmX = m_BoxX + m_BoxW - (hasDiscard ? 360.0f : 240.0f);
					float discardX = m_BoxX + m_BoxW - 240.0f;
					float cancelX = m_BoxX + m_BoxW - 120.0f;

					if (mx >= confirmX && mx <= confirmX + btnW && my >= btnY && my <= btnY + btnH)
					{
						m_IsOpen = false;
						if (m_OnConfirm) m_OnConfirm();
						return true;
					}

					if (hasDiscard && mx >= discardX && mx <= discardX + btnW && my >= btnY && my <= btnY + btnH)
					{
						m_IsOpen = false;
						if (m_OnDiscard) m_OnDiscard();
						return true;
					}

					if (mx >= cancelX && mx <= cancelX + btnW && my >= btnY && my <= btnY + btnH)
					{
						m_IsOpen = false;
						return true;
					}
				}

				return true;
			});

		return true;
	}
}
