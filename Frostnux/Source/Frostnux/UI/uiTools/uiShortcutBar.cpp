#include <fxpch.h>
#include "Frostnux/Managers/Language.h"
#include "uiShortcutBar.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Core/Log.h"
#include "Frostnux/Events/Event.h"
#include "MouseCircle.h"
#include "Frostnux/Renderer/Renderer2D.h"

namespace Frostnux {

	uiShortcutBar::uiShortcutBar() {}

	uiShortcutBar::~uiShortcutBar() {}

	void uiShortcutBar::OnAttach()
	{
		m_CurrentLangCode = LanguageManager::GetLanguageCode();
		RebuildButtons();
	}

	void uiShortcutBar::OnDetach()
	{
		m_Buttons.clear();
		m_Groups.clear();
	}

	void uiShortcutBar::OnUpdate(float deltaTime)
	{
		for (auto& btn : m_Buttons)
		{
			btn->OnTooltipUpdate(deltaTime);
		}
	}

	bool uiShortcutBar::OnEvent(Event& event)
	{
		for (auto& btn : m_Buttons)
		{
			if (btn->OnEvent(event, 0, 0, true))
				return true;
		}
		return false;
	}

	void uiShortcutBar::AddGroup(const std::vector<ShortcutItem>& items, bool separatorAfter)
	{
		ShortcutGroup group;
		group.items = items;
		group.hasSeparatorAfter = separatorAfter;
		m_Groups.push_back(group);
		RebuildButtons();
	}

	void uiShortcutBar::Clear()
	{
		m_Groups.clear();
		m_Buttons.clear();
		m_GroupEndX.clear();
	}

	void uiShortcutBar::RebuildButtons()
	{
		m_Buttons.clear();
		m_GroupEndX.clear();
		for (auto& group : m_Groups)
		{
			group.buttons.clear();
		}

		float x = 10.0f;
		float y = m_OffsetY + (m_BarHeight - m_ButtonHeight) / 2.0f;
		float width = m_ButtonWidth;
		float height = m_ButtonHeight;
		float padding = m_Padding;
		float separatorMargin = m_SeparatorMargin;

		for (size_t g = 0; g < m_Groups.size(); ++g)
		{
			auto& group = m_Groups[g];
			for (auto& item : group.items)
			{
				auto btn = std::make_unique<uiImageButton>(item.path, x, y, width, height, ButtonStyles::NoBackgroundOrLine);
				btn->SetCallback([callback = item.callback]() { if (callback) callback(); });
				btn->SetTooltip(item.tooltip);
				group.buttons.push_back(btn.get());
				m_Buttons.push_back(std::move(btn));
				x += width + padding;
			}
			m_GroupEndX.push_back(x);
			if (group.hasSeparatorAfter && g != m_Groups.size() - 1)
			{
				x += separatorMargin;
			}
		}
	}

	void uiShortcutBar::Draw()
	{
		Application& app = Application::Get();
		int width = app.GetWindow().GetWidth();
		int height = app.GetWindow().GetHeight();
		if (width == 0 || height == 0) return;

		float yStart = m_OffsetY + 10;
		float yEnd = m_OffsetY + m_BarHeight - 5;
		for (size_t i = 0; i + 1 < m_GroupEndX.size(); ++i)
		{
			if (i < m_Groups.size() && m_Groups[i].hasSeparatorAfter)
			{
				float lineX = m_GroupEndX[i] + m_SeparatorMargin / 2.0f;
				Renderer2D::DrawLine(lineX, yStart, lineX, yEnd, 1.0f, 0.4f, 0.4f, 0.45f, 1.0f);
			}
		}

		for (auto& btn : m_Buttons)
		{
			btn->OnUpdate(0, 0, true);
			btn->DrawTooltip(0, 0);
		}
	}

}
