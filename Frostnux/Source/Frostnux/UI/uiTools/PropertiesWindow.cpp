#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "PropertiesWindow.h"
#include "Frostnux/Core/Log.h"
#include "TextRenderer.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/ProjectService/TextBuffer.h"

namespace Frostnux {

	namespace
	{
		Color KeyInk()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.850f, 0.850f, 0.880f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.7f, 0.7f, 0.8f, 1.0f } : Color{ 0.3f, 0.3f, 0.35f, 1.0f };
		}

		Color ValueInk()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 1.000f, 1.000f, 1.000f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.9f, 0.9f, 0.9f, 1.0f } : Color{ 0.1f, 0.1f, 0.1f, 1.0f };
		}

		Color SeparatorInk()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.500f, 0.500f, 0.550f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.3f, 0.3f, 0.35f, 1.0f } : Color{ 0.7f, 0.7f, 0.75f, 1.0f };
		}
	}

	PropertiesWindow::PropertiesWindow(const std::string& name)
		: uiWindow(name)
	{
		RefreshText();
	}

	PropertiesWindow::~PropertiesWindow()
	{}

	void PropertiesWindow::SetFileProperties(const std::string& filepath)
	{
		namespace fs = std::filesystem;
		if (!fs::exists(filepath))
		{
			ClearProperties();
			return;
		}

		fs::path p(filepath);
		fs::file_status status = fs::status(p);
		std::string type = fs::is_directory(p) ? "Folder" : "File";
		std::string size = fs::is_regular_file(p) ? std::to_string(fs::file_size(p)) + " bytes" : "—";
		auto ftime = fs::last_write_time(p);

		std::string modTime = "—";

		m_Properties =
		{
			{ "Name", p.filename().string() },
			{ "Type", type },
			{ "Size", size },
			{ "Location", p.parent_path().string() },
			{ "Modified", modTime },
			{ "Read-only", (status.permissions() & fs::perms::owner_write) == fs::perms::none ? "Yes" : "No" }
		};
		m_ScrollY = 0.0f;
	}

	void PropertiesWindow::ClearProperties()
	{
		m_Properties =
		{
			{ "Selection", "None" },
			{ "Type", "—" },
			{ "Size", "—" },
			{ "Location", "—" },
			{ "Modified", "—" }
		};
	}

	void PropertiesWindow::OnUpdate(float deltaTime)
	{
		DrawContent();
		DrawProperties();
	}

	bool PropertiesWindow::OnEvent(Event& event)
	{
		if (event.GetEventType() == EventType::MouseScrolled)
		{
			MouseScrolledEvent& e = (MouseScrolledEvent&)event;
			float totalHeight = m_Properties.size() * m_ItemHeight;
			float maxScroll = std::max(0.0f, totalHeight - (GetHeight() - 40));
			m_ScrollY -= e.GetYOffset() * 20.0f;
			m_ScrollY = std::max(0.0f, std::min(m_ScrollY, maxScroll));
			return true;
		}
		return uiWindow::OnEvent(event);
	}

	void PropertiesWindow::DrawProperties()
	{
		float startX = (float)GetX() + 10.0f;
		float startY = (float)GetY() + 40.0f - m_ScrollY;
		float width = (float)GetWidth() - 20.0f;

		Application& app = Application::Get();
		int winHeight = app.GetWindow().GetHeight();
		int scissorX = (int)GetX();
		int scissorY = winHeight - (int)(GetY() + GetHeight());
		int scissorW = (int)GetWidth();
		int scissorH = (int)(GetHeight() - 40);

		glEnable(GL_SCISSOR_TEST);
		glScissor(scissorX, scissorY, scissorW, scissorH);

		for (size_t i = 0; i < m_Properties.size(); ++i)
		{
			float y = startY + i * m_ItemHeight;
			if (y + m_ItemHeight < GetY() + 40 || y > GetY() + GetHeight())
			{
				continue;
			}
			DrawPropertyItem(m_Properties[i], startX, y, width);
		}

		glDisable(GL_SCISSOR_TEST);
	}

	void PropertiesWindow::DrawPropertyItem(const PropertyItem& item, float x, float y, float width) const
	{
		float keyWidth = width * 0.35f;
		float valueX = x + keyWidth + 10;

		const Color keyInk = KeyInk();
		const Color valueInk = ValueInk();
		const Color separatorInk = SeparatorInk();

		TextRenderer::Get().DrawTextUTF8(item.key, x, y + 4, keyInk.r, keyInk.g, keyInk.b, keyInk.a);
		TextRenderer::Get().DrawTextUTF8(item.value, valueX, y + 4, valueInk.r, valueInk.g, valueInk.b, valueInk.a);

		Renderer2D::DrawLine(x, y + m_ItemHeight - 1, x + width, y + m_ItemHeight - 1, 1.0f, separatorInk.r, separatorInk.g, separatorInk.b, separatorInk.a);
	}

	void PropertiesWindow::RefreshText()
	{
		const nlohmann::json& j = LanguageManager::GetText();

		std::string selection = j.value("Selection", "Selection");
		std::string type = j.value("Type", "Type");
		std::string size = j.value("Size", "Size");
		std::string location = j.value("Location", "Location");
		std::string modified = j.value("Modified", "Modified");

		m_Properties =
		{
			{ selection, "None" },
			{ type, "—" },
			{ size, "—" },
			{ location, "—" },
			{ modified, "—" }
		};
	}

}
