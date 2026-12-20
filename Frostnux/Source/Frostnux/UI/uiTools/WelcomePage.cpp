#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "WelcomePage.h"
#include "TextRenderer.h"
#include "PhotoRenderer.h"
#include "Frostnux/Events/Event.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/MouseButtonCodes.h"

namespace Frostnux {

	namespace
	{
		struct CardTint
		{
			Color surface;
			Color border;
			Color label;
			Color description;
		};

		CardTint ResolveCardTint(bool hovered)
		{
			if (ThemeManager::IsContrastTheme())
			{
				return {
					hovered ? Color{ 0.106f, 0.310f, 0.780f, 1.0f } : Color{ 0.040f, 0.040f, 0.045f, 1.0f },
					Color{ 0.55f, 0.55f, 0.60f, 1.0f },
					Color{ 1.00f, 1.00f, 1.00f, 1.0f },
					Color{ 0.80f, 0.80f, 0.82f, 1.0f }
				};
			}

			if (ThemeManager::IsDarkTheme())
			{
				return {
					hovered ? Color{ 0.22f, 0.36f, 0.55f, 1.0f } : Color{ 0.15f, 0.15f, 0.17f, 1.0f },
					Color{ 0.35f, 0.35f, 0.40f, 1.0f },
					Color{ 0.95f, 0.95f, 0.95f, 1.0f },
					Color{ 0.55f, 0.55f, 0.60f, 1.0f }
				};
			}

			return {
				hovered ? Color{ 0.65f, 0.80f, 0.95f, 1.0f } : Color{ 0.95f, 0.95f, 0.97f, 1.0f },
				Color{ 0.70f, 0.70f, 0.75f, 1.0f },
				Color{ 0.10f, 0.10f, 0.10f, 1.0f },
				Color{ 0.40f, 0.40f, 0.45f, 1.0f }
			};
		}
	}

	WelcomePage::WelcomePage() {}
	WelcomePage::~WelcomePage() {}

	void WelcomePage::OnAttach()
	{
		m_Logo.reset(new PhotoRenderer());
		m_Logo->LoadFromFile("Resources/Images/Frostnux.png");

		const nlohmann::json& j = LanguageManager::GetText();

		m_Buttons.resize(3);
		RefreshText();
		m_LanguageCode = LanguageManager::GetLanguageCode();
	}

	void WelcomePage::SetCallbacks(std::function<void()> onNewProject, std::function<void()> onOpenProject, std::function<void()> onOpenFolder)
	{
		m_Buttons[0].onClick = onNewProject;
		m_Buttons[1].onClick = onOpenProject;
		m_Buttons[2].onClick = onOpenFolder;
	}

	void WelcomePage::Layout(float x, float y, float w, float h)
	{
		const float contentW = 400.0f;
		const float contentH = 400.0f;
		const float startX = x + (w - contentW) / 2.0f;
		const float startY = y + (h - contentH) / 2.0f;

		const float btnW = 400.0f;
		const float btnH = 50.0f;
		const float gap = 10.0f;

		float currentY = startY + 180.0f;
		for (size_t i = 0; i < m_Buttons.size(); ++i)
		{
			m_Buttons[i].rect = { startX, currentY, btnW, btnH };
			currentY += btnH + gap;
		}
	}

	void WelcomePage::Draw(float x, float y, float w, float h)
	{
		Layout(x, y, w, h);

		if (m_LanguageCode != LanguageManager::GetLanguageCode())
		{
			m_LanguageCode = LanguageManager::GetLanguageCode();
			RefreshText();
		}

		auto [r, g, b] = ThemeManager::GetBGColor();
		DrawRect(x, y, w, h, { r, g, b, 1.0f });

		if (m_Logo && m_Logo->IsLoaded())
		{
			float logoSize = 100.0f;
			float lx = x + (w - logoSize) / 2.0f;
			float ly = y + h / 2.0f - 250.0f;
			m_Logo->Draw(lx, ly, logoSize, logoSize);
		}

		const nlohmann::json& j = LanguageManager::GetText();

		std::string title = j.value("Welcome", "Welcome to Frostnux!");
		float titleW = TextRenderer::Get().GetTextWidth(title);
		float tx = x + (w - titleW) / 2.0f;
		float ty = y + h / 2.0f - 120.0f;
		const float titleInk = ThemeManager::Tone(1.0f, 1.0f, 0.0f);
		TextRenderer::Get().DrawTextUTF8(title, tx, ty, titleInk, titleInk, titleInk, 1.0f);

		for (const auto& btn : m_Buttons)
		{
			const CardTint tint = ResolveCardTint(btn.hovered);
			const Color bgColor = tint.surface;
			const Color borderColor = tint.border;
			const Color labelColor = tint.label;
			const Color descColor = tint.description;

			DrawRect(btn.rect.x - 1, btn.rect.y - 1, btn.rect.w + 2, btn.rect.h + 2, borderColor);
			DrawRect(btn.rect.x, btn.rect.y, btn.rect.w, btn.rect.h, bgColor);

			float textY = btn.rect.y + (btn.rect.h - TextRenderer::Get().GetTextHeight()) / 2.0f - 6.0f;
			TextRenderer::Get().DrawTextUTF8(btn.label, btn.rect.x + 16.0f, textY, labelColor.r, labelColor.g, labelColor.b, labelColor.a);
			TextRenderer::Get().DrawTextUTF8(btn.desc, btn.rect.x + 160.0f, textY + 2.0f, descColor.r, descColor.g, descColor.b, descColor.a);
		}
	}

	bool WelcomePage::OnEvent(Event& event)
	{
		if (event.GetEventType() == EventType::MouseMoved)
		{
			auto& me = static_cast<MouseMovedEvent&>(event);
			bool handled = false;
			for (auto& btn : m_Buttons)
			{
				btn.hovered = btn.rect.contains(me.GetX(), me.GetY());
				if (btn.hovered) handled = true;
			}
			return handled;
		}

		if (event.GetEventType() == EventType::MouseButtonPressed)
		{
			auto& me = static_cast<MouseButtonPressedEvent&>(event);
			if (me.GetMouseButton() != FX_MOUSE_BUTTON_LEFT) return false;

			for (auto& btn : m_Buttons)
			{
				if (btn.rect.contains(me.GetMouseX(), me.GetMouseY()))
				{
					if (btn.onClick) btn.onClick();
					return true;
				}
			}
		}

		return false;
	}

	void WelcomePage::DrawRect(float x, float y, float w, float h, Color c)
	{
		Renderer2D::DrawRoundedQuad(x, y, w, h, 12.0f, c.r, c.g, c.b, c.a);
	}

	void WelcomePage::RefreshText()
	{
		const nlohmann::json& j = LanguageManager::GetText();

		m_Buttons[0].label = j.value("New Project", "New Project");
		m_Buttons[0].desc = j.value("New Project Desc", "Create a new C++ project");
		m_Buttons[1].label = j.value("Open Project...", "Open Project...");
		m_Buttons[1].desc = j.value("Open Project Desc", "Open a .frostnux or .fxproject");
		m_Buttons[2].label = j.value("Open Folder", "Open Folder");
		m_Buttons[2].desc = j.value("Open Folder Desc", "Open any folder as a workspace");
	}

}
