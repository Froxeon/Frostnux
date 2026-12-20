#include "fxpch.h"
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "ProjectSettingsWindow.h"
#include "TextRenderer.h"
#include "uiButton.h"
#include "TextInputDialog.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "../CodeEditor/CodeEditor.h"
#include <GLFW/glfw3.h>

namespace Frostnux {

	namespace
	{
		Color NavSurface()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.020f, 0.020f, 0.024f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.12f, 0.12f, 0.14f, 1.0f } : Color{ 0.90f, 0.90f, 0.92f, 1.0f };
		}

		Color RowSurface()
		{
			if (ThemeManager::IsContrastTheme()) return Color{ 0.040f, 0.040f, 0.045f, 1.0f };
			return ThemeManager::IsDarkTheme() ? Color{ 0.15f, 0.15f, 0.17f, 1.0f } : Color{ 0.92f, 0.92f, 0.94f, 1.0f };
		}
	}

	ProjectSettingsWindow::ProjectSettingsWindow(const std::string& name)
		: uiWindow(name)
	{
		SetSize(200, 100, 700, 500);
	}

	void ProjectSettingsWindow::SetTargetProject(Project* project)
	{
		m_Project = project;
		if (m_Project)
		{
			SetTitle("Properties: " + m_Project->name);
			m_CurrentTab = 0;
			m_IsVisible = true;
		}
	}

	ProjectConfig* ProjectSettingsWindow::GetActiveConfig() const
	{
		if (!m_Project) return nullptr;
		for (auto& cfg : m_Project->configurations)
		{
			if (cfg.name == m_Project->activeConfig) return &cfg;
		}
		return m_Project->configurations.empty() ? nullptr : &m_Project->configurations[0];
	}

	void ProjectSettingsWindow::OnUpdate(float deltaTime)
	{
		uiWindow::OnUpdate(deltaTime);
	}

	void ProjectSettingsWindow::DrawContent()
	{
		const nlohmann::json& j = LanguageManager::GetText();
		uiWindow::DrawContent();
		if (!m_Project) return;

		float startX = (float)GetX();
		float startY = (float)GetY() + 30.0f;
		float totalW = (float)GetWidth();
		float totalH = (float)GetHeight() - 30.0f;

		float navW = 150.0f;
		const Color navBg = NavSurface();
		Renderer2D::DrawRoundedQuad(startX, startY, navW, totalH, 12.0f, navBg.r, navBg.g, navBg.b, navBg.a);

		std::string tabs[] = { j.value("General", "General"), j.value("Compiler", "Compiler"), j.value("Linker", "Linker")};
		for (int i = 0; i < 3; ++i)
		{
			float tabY = startY + 10.0f + i * 35.0f;
			if (i == m_CurrentTab)
				Renderer2D::DrawRoundedQuad(startX, tabY, navW, 30.0f, 12.0f, 0.22f, 0.36f, 0.55f, 1.0f);

			TextRenderer::Get().DrawTextUTF8(tabs[i], startX + 15.0f, tabY + 6.0f, 1, 1, 1, 1);
		}

		float contentX = startX + navW + 20.0f;
		float contentY = startY + 20.0f;
		float contentW = totalW - navW - 40.0f;

		if (m_CurrentTab == 0) DrawGeneralTab(contentX, contentY, contentW);
		else if (m_CurrentTab == 1) DrawCompilerTab(contentX, contentY, contentW);
		else if (m_CurrentTab == 2) DrawLinkerTab(contentX, contentY, contentW);
	}

	void ProjectSettingsWindow::DrawGeneralTab(float x, float y, float w)
	{
		const nlohmann::json& j = LanguageManager::GetText();

		TextRenderer::Get().DrawTextUTF8(j.value("Project Type", "Project Type"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		const std::string types[] = { j.value("Console App", "Console App"), j.value("Static Library", "Static Library"), j.value("Dynamic Library", "Dynamic Library") };

		float btnW = 120.0f;
		for (int i = 0; i < 3; ++i)
		{
			bool active = (static_cast<int>(m_Project->kind) == i);
			if (DrawButton(types[i], x + i * (btnW + 10), y, btnW, 30))
			{
				m_Project->kind = static_cast<ProjectKind>(i);
				m_Project->Save();
			}
			if (active) Renderer2D::DrawRoundedQuad(x + i * (btnW + 10), y, btnW, 30, 12.0f, 0.0f, 0.5f, 0.8f, 0.3f);
		}
		y += 60;

		TextRenderer::Get().DrawTextUTF8(j.value("Active Configuration", "Active Configuration"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		float cfgBtnW = 100.0f;
		for (size_t i = 0; i < m_Project->configurations.size(); ++i)
		{
			bool active = (m_Project->activeConfig == m_Project->configurations[i].name);
			if (DrawButton(m_Project->configurations[i].name, x + i * (cfgBtnW + 10), y, cfgBtnW, 30))
			{
				m_Project->activeConfig = m_Project->configurations[i].name;
				m_Project->Save();
			}
			if (active) Renderer2D::DrawRoundedQuad(x + i * (cfgBtnW + 10), y, cfgBtnW, 30, 12.0f, 0.0f, 0.5f, 0.8f, 0.3f);
		}
	}

	void ProjectSettingsWindow::DrawCompilerTab(float x, float y, float w)
	{
		const nlohmann::json& j = LanguageManager::GetText();

		ProjectConfig* cfg = GetActiveConfig();
		if (!cfg) return;

		TextRenderer::Get().DrawTextUTF8(j.value("Preprocessor Defines (-D)", "Preprocessor Defines (-D)"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		DrawStringList(cfg->defines, x, y, w,
			[this, cfg](int index)
			{
				cfg->defines.erase(cfg->defines.begin() + index);
				m_Project->Save();
			},
			[this, cfg, x, y, j]()
			{
				TextInputDialog::Get().Open(j.value("Add Define", "Add Define"), "NAME=VALUE", [this, cfg](const std::string& text)
					{
					if (!text.empty())
					{
						cfg->defines.push_back(text);
						m_Project->Save();
					}
					});
			}
		);
		y += std::max(60.0f, cfg->defines.size() * 35.0f + 50.0f);

		TextRenderer::Get().DrawTextUTF8(j.value("Include Directories (-I)", "Include Directories (-I)"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		DrawStringList(cfg->includeDirs, x, y, w,
			[this, cfg](int index)
			{
				cfg->includeDirs.erase(cfg->includeDirs.begin() + index);
				m_Project->Save();
			},
			[this, cfg, j]()
			{
				TextInputDialog::Get().Open(j.value("Add Include Dir", "Add Include Dir"), "src/include", [this, cfg](const std::string& text)
					{
					if (!text.empty())
					{
						cfg->includeDirs.push_back(text);
						m_Project->Save();
					}
					});
			}
		);
	}

	void ProjectSettingsWindow::DrawLinkerTab(float x, float y, float w)
	{
		const nlohmann::json& j = LanguageManager::GetText();

		ProjectConfig* cfg = GetActiveConfig();
		if (!cfg) return;

		TextRenderer::Get().DrawTextUTF8(j.value("Library Directories (-L)", "Library Directories (-L)"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		DrawStringList(cfg->libraryDirs, x, y, w,
			[this, cfg](int index)
			{
				cfg->libraryDirs.erase(cfg->libraryDirs.begin() + index);
				m_Project->Save();
			},
			[this, cfg, j]()
			{
				TextInputDialog::Get().Open(j.value("Add Library Dir", "Add Library Dir"), "lib", [this, cfg](const std::string& text)
					{
					if (!text.empty())
					{
						cfg->libraryDirs.push_back(text);
						m_Project->Save();
					}
					});
			}
		);
		y += std::max(60.0f, cfg->libraryDirs.size() * 35.0f + 50.0f);

		TextRenderer::Get().DrawTextUTF8(j.value("Libraries (-l)", "Libraries (-l)"), x, y, 0.7f, 0.7f, 0.7f, 1);
		y += 25;

		DrawStringList(cfg->libraries, x, y, w,
			[this, cfg](int index)
			{
				cfg->libraries.erase(cfg->libraries.begin() + index);
				m_Project->Save();
			},
			[this, cfg, j]()
			{
				TextInputDialog::Get().Open(j.value("Add Library", "Add Library"), "opengl32", [this, cfg](const std::string& text)
					{
					if (!text.empty())
					{
						cfg->libraries.push_back(text);
						m_Project->Save();
					}
					});
			}
		);
	}

	void ProjectSettingsWindow::DrawStringList(const std::vector<std::string>& list, float x, float y, float w, std::function<void(int)> onDelete, std::function<void()> onAdd)
	{
		float rowY = y;

		const Color rowSurface = RowSurface();
		for (size_t i = 0; i < list.size(); ++i)
		{
			Renderer2D::DrawRoundedQuad(x, rowY, w - 40, 28, 12.0f, rowSurface.r, rowSurface.g, rowSurface.b, rowSurface.a);

			TextRenderer::Get().DrawTextUTF8(list[i], x + 10, rowY + 5, 0.9f, 0.9f, 0.9f, 1);

			if (DrawButton("X", x + w - 35, rowY, 30, 28))
			{
				onDelete(static_cast<int>(i));
				break;
			}
			rowY += 33;
		}

		if (DrawButton("+ Add", x, rowY + 5, 80, 26))
		{
			onAdd();
		}
	}

	bool ProjectSettingsWindow::DrawButton(const std::string& text, float x, float y, float w, float h)
	{
		Application& app = Application::Get();
		double mx, my;
		glfwGetCursorPos(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), &mx, &my);

		bool hovered = (mx >= x && mx <= x + w && my >= y && my <= y + h);
		Color bg = hovered ? Color{ 0.25f, 0.45f, 0.65f, 1.0f } : Color{ 0.22f, 0.22f, 0.26f, 1.0f };

		Renderer2D::DrawRoundedQuad(x, y, w, h, 12.0f, bg.r, bg.g, bg.b, bg.a);

		float tw = TextRenderer::Get().GetTextWidth(text);
		TextRenderer::Get().DrawTextUTF8(text, x + (w - tw) * 0.5f, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 1, 1, 1, 1);

		if (hovered && glfwGetMouseButton(static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow()), GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
		{
			return true;
		}
		return false;
	}

	bool ProjectSettingsWindow::OnEvent(Event& event)
	{
		if (uiWindow::OnEvent(event)) return true;
		if (!m_Project) return false;

		if (event.GetEventType() == EventType::MouseButtonPressed)
		{
			auto& e = static_cast<MouseButtonPressedEvent&>(event);
			if (e.GetMouseButton() != 0) return false;

			float startX = (float)GetX();
			float startY = (float)GetY() + 30.0f;
			float navW = 150.0f;

			if (e.GetMouseX() >= startX && e.GetMouseX() <= startX + navW)
			{
				for (int i = 0; i < 3; ++i)
				{
					float tabY = startY + 10.0f + i * 35.0f;
					if (e.GetMouseY() >= tabY && e.GetMouseY() <= tabY + 30.0f)
					{
						m_CurrentTab = i;
						return true;
					}
				}
			}
		}
		return false;
	}
}
