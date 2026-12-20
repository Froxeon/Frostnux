#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "TextInputDialog.h"
#include "TextRenderer.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Frostnux/Core/Application.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "../CodeEditor/CodeEditor.h"

namespace Frostnux {

	namespace
	{
		Color DialogSurface()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.020f, 0.020f, 0.020f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.16f, 0.16f, 0.18f, 1.0f } : Color{ 0.95f, 0.95f, 0.97f, 1.0f };
		}

		Color DialogBorder()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.550f, 0.550f, 0.600f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.35f, 0.35f, 0.40f, 1.0f } : Color{ 0.70f, 0.70f, 0.75f, 1.0f };
		}

		Color DialogInputSurface()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.080f, 0.080f, 0.090f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.10f, 0.10f, 0.10f, 1.0f } : Color{ 1.00f, 1.00f, 1.00f, 1.0f };
		}

		Color DialogInk()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 1.000f, 1.000f, 1.000f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.90f, 0.90f, 0.90f, 1.0f } : Color{ 0.10f, 0.10f, 0.10f, 1.0f };
		}

		Color DialogInkDim()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.800f, 0.800f, 0.820f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.50f, 0.50f, 0.50f, 1.0f } : Color{ 0.40f, 0.40f, 0.40f, 1.0f };
		}
	}

	void TextInputDialog::ComputeLayout()
	{
		auto& tr = TextRenderer::Get();
		const float fontH = std::max(20.0f, tr.GetTextHeight());
		m_W = std::max(400.0f, std::max(tr.GetTextWidth(m_Title), tr.GetTextWidth(m_Tip)) + 44.0f);
		m_TitleY = 18.0f;
		m_InputY = m_TitleY + fontH + 16.0f;
		m_InputH = fontH + 12.0f;
		m_TipY = m_InputY + m_InputH + 16.0f;
		m_H = m_TipY + fontH + 18.0f;

		auto& app = Application::Get();
		m_X = (app.GetWindow().GetWidth() - m_W) / 2.0f;
		m_Y = (app.GetWindow().GetHeight() - m_H) / 2.0f;
	}
	TextInputDialog& TextInputDialog::Get()
	{
		static TextInputDialog instance;
		return instance;
	}

	void TextInputDialog::Open(const std::string& title, const std::string& defaultText, std::function<void(const std::string&)> onConfirm)
	{
		m_Title = title;
		m_Text = defaultText;
		m_Caret = static_cast<int>(m_Text.size());
		m_OnConfirm = std::move(onConfirm);
		m_IsOpen = true;

		m_Tip = LanguageManager::GetText().value("Input Tip", "Press Enter to confirm, Esc to cancel.");
		ComputeLayout();
	}

	void TextInputDialog::Close()
	{
		m_IsOpen = false;
		m_OnConfirm = nullptr;
	}

	bool TextInputDialog::OnEvent(Event& event)
	{
		if (!m_IsOpen) return false;

		if (event.GetEventType() == EventType::Char)
		{
			auto& e = static_cast<CharEvent&>(event);
			if (e.GetCharCode() >= 32 && e.GetCharCode() <= 126)
			{
				m_Text.insert(m_Text.begin() + m_Caret, static_cast<char>(e.GetCharCode()));
				m_Caret++;
			}
			return true;
		}

		if (event.GetEventType() == EventType::KeyPressed)
		{
			auto& e = static_cast<KeyPressedEvent&>(event);
			int key = e.GetKeyCode();

			if (key == GLFW_KEY_ESCAPE)
			{
				Close();
				return true;
			}
			if (key == GLFW_KEY_ENTER)
			{
				if (!m_Text.empty() && m_OnConfirm)
				{
					auto& fn = m_OnConfirm;
					std::string text = m_Text;
					fn(text);
					Close();
				}
				else Close();
				return true;
			}
			if (key == GLFW_KEY_BACKSPACE)
			{
				if (m_Caret > 0)
				{
					m_Text.erase(m_Caret - 1, 1);
					m_Caret--;
				}
				return true;
			}
			if (key == GLFW_KEY_LEFT)
			{
				if (m_Caret > 0) m_Caret--;
				return true;
			}
			if (key == GLFW_KEY_RIGHT)
			{
				if (m_Caret < m_Text.size()) m_Caret++;
				return true;
			}
			return true;
		}

		if (event.GetEventType() == EventType::MouseButtonPressed || event.GetEventType() == EventType::MouseMoved)
		{
			return true;
		}

		return true;
	}

	void TextInputDialog::Draw()
	{
		if (!m_IsOpen) return;

		auto& app = Application::Get();
		float winW = (float)app.GetWindow().GetWidth();
		float winH = (float)app.GetWindow().GetHeight();
		Renderer2D::DrawRoundedQuad(0.0f, 0.0f, winW, winH, 12.0f, 0.0f, 0.0f, 0.0f, 0.4f);

		const nlohmann::json& j = LanguageManager::GetText();

		m_Tip = j.value("Input Tip", "Press Enter to confirm, Esc to cancel.");
		ComputeLayout();

		const Color bg = DialogSurface();
		const Color border = DialogBorder();
		const Color inputBg = DialogInputSurface();
		const Color textCol = DialogInk();
		const Color textDim = DialogInkDim();

		Renderer2D::DrawRoundedQuad(m_X - 2, m_Y - 2, m_W + 4, m_H + 4, 12.0f, border.r, border.g, border.b, border.a);
		Renderer2D::DrawRoundedQuad(m_X, m_Y, m_W, m_H, 12.0f, bg.r, bg.g, bg.b, bg.a);

		TextRenderer::Get().DrawTextUTF8(m_Title, m_X + 20, m_Y + m_TitleY, textCol.r, textCol.g, textCol.b, textCol.a);

		const float fontH = std::max(20.0f, TextRenderer::Get().GetTextHeight());
		float inputY = m_Y + m_InputY;
		const float inputTextY = inputY + (m_InputH - fontH) * 0.5f;
		Renderer2D::DrawRoundedQuad(m_X + 20, inputY, m_W - 40, m_InputH, 12.0f, inputBg.r, inputBg.g, inputBg.b, inputBg.a);

		TextRenderer::Get().DrawTextUTF8(m_Text, m_X + 25, inputTextY, textCol.r, textCol.g, textCol.b, textCol.a);

		float caretX = m_X + 25 + TextRenderer::Get().GetTextWidth(m_Text.substr(0, m_Caret));
		if (std::fmod(glfwGetTime(), 1.0) < 0.5)
		{
			Renderer2D::DrawRoundedQuad(caretX, inputTextY, 2.0f, fontH, 12.0f, textCol.r, textCol.g, textCol.b, textCol.a);
		}

		TextRenderer::Get().DrawTextUTF8(m_Tip, m_X + 20, m_Y + m_TipY, textDim.r, textDim.g, textDim.b, textDim.a);
	}

}
