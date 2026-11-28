//#include <fxpch.h>
//#include "PropertiesWindow.h"
//#include "Frostnux/Core/Log.h"
//#include "TextRenderer.h"
//#include "Frostnux/Core/Application.h"
//#include "Frostnux/Renderer/Renderer2D.h"
//
//namespace Frostnux {
//
//	PropertiesWindow::PropertiesWindow(const std::string& name)
//		: uiWindow(name)
//	{
//		RefreshText();
//	}
//
//	PropertiesWindow::~PropertiesWindow()
//	{
//	}
//
//	void PropertiesWindow::SetFileProperties(const std::string& filepath)
//	{
//		namespace fs = std::filesystem;
//		if (!fs::exists(filepath))
//		{
//			ClearProperties();
//			return;
//		}
//
//		fs::path p(filepath);
//		fs::file_status status = fs::status(p);
//		std::string type = fs::is_directory(p) ? "Folder" : "File";
//		std::string size = fs::is_regular_file(p) ? std::to_string(fs::file_size(p)) + " bytes" : "—";
//		auto ftime = fs::last_write_time(p);
//
//		std::string modTime = "—";
//
//		m_Properties =
//		{
//			{"Name", p.filename().string()},
//			{"Type", type},
//			{"Size", size},
//			{"Location", p.parent_path().string()},
//			{"Modified", modTime},
//			{"Read-only", (status.permissions() & fs::perms::owner_write) == fs::perms::none ? "Yes" : "No"}
//		};
//		m_ScrollY = 0.0f;
//	}
//
//	void PropertiesWindow::ClearProperties()
//	{
//		m_Properties =
//		{
//			{"Selection", "None"},
//			{"Type", "—"},
//			{"Size", "—"},
//			{"Location", "—"},
//			{"Modified", "—"}
//		};
//	}
//
//	void PropertiesWindow::OnUpdate(float deltaTime)
//	{
//		DrawContent();
//		DrawProperties();
//	}
//
//	bool PropertiesWindow::OnEvent(Event& event)
//	{
//		if (event.GetEventType() == EventType::MouseScrolled)
//		{
//			MouseScrolledEvent& e = (MouseScrolledEvent&)event;
//			float totalHeight = m_Properties.size() * m_ItemHeight;
//			float maxScroll = std::max(0.0f, totalHeight - (m_RectHeight - 30));
//			m_ScrollY -= e.GetYOffset() * 20.0f;
//			m_ScrollY = std::max(0.0f, std::min(m_ScrollY, maxScroll));
//			return true;
//		}
//		return uiWindow::OnEvent(event);
//	}
//
//	void PropertiesWindow::DrawProperties()
//	{
//		float startX = m_RectX + 10;
//		float startY = m_RectY + 30 - m_ScrollY;
//		float width = m_RectWidth - 20;
//
//		Application& app = Application::Get();
//		int winHeight = app.GetWindow().GetHeight();
//		int scissorX = (int)m_RectX;
//		int scissorY = winHeight - (int)(m_RectY + m_RectHeight);
//		int scissorW = (int)m_RectWidth;
//		int scissorH = (int)(m_RectHeight - 30);
//		glEnable(GL_SCISSOR_TEST);
//		glScissor(scissorX, scissorY, scissorW, scissorH);
//
//		for (size_t i = 0; i < m_Properties.size(); ++i)
//		{
//			float y = startY + i * m_ItemHeight;
//			if (y + m_ItemHeight < m_RectY + 30 || y > m_RectY + m_RectHeight)
//			{
//				continue;
//			}
//			DrawPropertyItem(m_Properties[i], startX, y, width);
//		}
//
//		glDisable(GL_SCISSOR_TEST);
//	}
//
//	void PropertiesWindow::DrawPropertyItem(const PropertyItem& item, float x, float y, float width) const
//	{
//		float keyWidth = width * 0.35f;
//		float valueX = x + keyWidth + 10;
//
//
//		if (ThemeManager::IsDarkTheme())
//		{
//			TextRenderer::Get().DrawTextUTF8(item.key, x, y + 4, 0.7f, 0.7f, 0.8f, 1.0f);
//			TextRenderer::Get().DrawTextUTF8(item.value, valueX, y + 4, 0.9f, 0.9f, 0.9f, 1.0f);
//
//			Renderer2D::DrawLine(x, y + m_ItemHeight - 1, x + width, y + m_ItemHeight - 1, 1.0f, 0.3f, 0.3f, 0.35f, 1.0f);
//		}
//		else
//		{
//			TextRenderer::Get().DrawTextUTF8(item.key, x, y + 4, 0.3f, 0.3f, 0.35f, 1.0f);
//			TextRenderer::Get().DrawTextUTF8(item.value, valueX, y + 4, 0.1f, 0.1f, 0.1f, 1.0f);
//
//			Renderer2D::DrawLine(x, y + m_ItemHeight - 1, x + width, y + m_ItemHeight - 1, 1.0f, 0.7f, 0.7f, 0.75f, 1.0f);
//		}
//	}
//
//	void PropertiesWindow::RefreshText()
//	{
//		nlohmann::json j;
//		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
//		std::ifstream file(path);
//		file >> j;
//
//		std::string selection = j.value("Selection", "Selection");
//		std::string type = j.value("Type", "Type");
//		std::string size = j.value("Size", "Size");
//		std::string location = j.value("Location", "Location");
//		std::string modified = j.value("Modified", "Modified");
//
//		m_Properties =
//		{
//			{ selection, "None" },
//			{ type, "—" },
//			{ size, "—" },
//			{ location, "—" },
//			{ modified, "—" }
//		};
//	}
//
//}

#include <fxpch.h>
#include "PropertiesWindow.h"
#include "Frostnux/Core/Log.h"
#include "TextRenderer.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Renderer/Renderer2D.h"

namespace Frostnux {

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

		// 注：ftime 暂未格式化为可读时间，Modified 行先维持占位符（与原版行为一致）。
		// 如需显示真实时间，可在此把 ftime 转成字符串后再赋给 modTime，不影响其余行显示。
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
			// 与 DrawProperties 的可视高度口径保持一致：内容区高度 = GetHeight() - 40
			float maxScroll = std::max(0.0f, totalHeight - (GetHeight() - 40));
			m_ScrollY -= e.GetYOffset() * 20.0f;
			m_ScrollY = std::max(0.0f, std::min(m_ScrollY, maxScroll));
			return true;
		}
		return uiWindow::OnEvent(event);
	}

	void PropertiesWindow::DrawProperties()
	{
		// 坐标口径与 SolutionExplorer::DrawContent 完全对齐：
		// 统一使用 GetX()/GetY()/GetWidth()/GetHeight()（含 DPI 缩放/标题栏偏移），
		// 不再裸用 m_RectX/m_RectY/m_RectWidth/m_RectHeight，避免缩放≠100% 时
		// 绘制坐标与 glScissor 裁剪坐标分叉，导致整块内容被裁没。
		float startX = GetX() + 10;
		float startY = GetY() + 40 - m_ScrollY;
		float width = GetWidth() - 20;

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
			// 可视区上下边界同样改用 GetY() 口径，与绘制/scissor 自洽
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

		if (ThemeManager::IsDarkTheme())
		{
			TextRenderer::Get().DrawTextUTF8(item.key, x, y + 4, 0.7f, 0.7f, 0.8f, 1.0f);
			TextRenderer::Get().DrawTextUTF8(item.value, valueX, y + 4, 0.9f, 0.9f, 0.9f, 1.0f);

			Renderer2D::DrawLine(x, y + m_ItemHeight - 1, x + width, y + m_ItemHeight - 1, 1.0f, 0.3f, 0.3f, 0.35f, 1.0f);
		}
		else
		{
			TextRenderer::Get().DrawTextUTF8(item.key, x, y + 4, 0.3f, 0.3f, 0.35f, 1.0f);
			TextRenderer::Get().DrawTextUTF8(item.value, valueX, y + 4, 0.1f, 0.1f, 0.1f, 1.0f);

			Renderer2D::DrawLine(x, y + m_ItemHeight - 1, x + width, y + m_ItemHeight - 1, 1.0f, 0.7f, 0.7f, 0.75f, 1.0f);
		}
	}

	void PropertiesWindow::RefreshText()
	{
		nlohmann::json j;
		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		file >> j;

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
