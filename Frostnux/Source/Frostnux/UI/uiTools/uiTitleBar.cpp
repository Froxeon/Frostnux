#include <fxpch.h>
#include "Global.h"
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "Frostnux/Managers/SettingsManager.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "uiTitleBar.h"
#include "PhotoRenderer.h"
#include "TextRenderer.h"
#include "PopupMenu.h"
#include "uiButton.h"
#include "../uiLayer.h"
#include "../CodeEditor/CodeEditor.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Events/Event.h"
#include "Frostnux/Core/FileDialog.h"

namespace Frostnux
{

	namespace
	{
		constexpr float kTitleBarHeight = 40.0f;
		constexpr float kMenuRowTop = 40.0f;
		constexpr float kMenuRowHeight = 40.0f;
		constexpr float kMenuStartX = 90.0f;
		constexpr float kLogoSide = 80.0f;
		constexpr float kHairlineAlpha = 0.65f;
		constexpr float kSeparatorAlpha = 0.7f;
		constexpr float kSeparatorAlphaNormal = 0.8f;
		constexpr float kSeparatorInset = 5.0f;
		constexpr float kSeparatorBottom = 30.0f;
		constexpr float kWindowButtonRadius = 3.0f;
		constexpr float kWindowHoverPlateDark = 0.3f;
		constexpr float kWindowHoverPlateLight = 0.7f;
		constexpr float kWindowGlyphThickness = 2.0f;

		constexpr float kBuildStripWidth = 12.0f;
		constexpr float kBuildStripHeight = 3.0f;
		constexpr float kBuildStripSkew = 6.0f;
		constexpr float kBuildStripPitch = 30.0f;
		constexpr float kBuildStripSpeed = 24.0f;
		constexpr float kBuildStripCoreAlpha = 0.92f;
		constexpr float kBuildStripGlowAlpha = 0.34f;
		constexpr float kBuildStripGlowWidth = 2.00f;
		constexpr float kBuildStripGlowSpan = 3.40f;
		constexpr float kBuildStripPulsePeriod = 1.90f;
		constexpr float kBuildStripPulseDepth = 0.38f;
		constexpr float kBuildStripTwoPi = 6.2831853f;

		std::tuple<float, float, float> BuildStripTint()
		{
			if (ThemeManager::IsContrastTheme())
				return { 1.0f, 1.0f, 1.0f };

			if (ThemeManager::IsLightTheme())
				return { 0.09f, 0.38f, 0.74f };

			return { 0.34f, 0.79f, 1.0f };
		}
	}

	uiTitleBar::uiTitleBar()
	{}
	uiTitleBar::~uiTitleBar()
	{}

	void uiTitleBar::OnAttach()
	{
		m_Logo.reset(new PhotoRenderer());
		m_Logo->LoadFromFile("Resources/Images/Frostnux.png");

		FX_INFO("Logo loaded: {0}", m_Logo->IsLoaded());

		BuildMenuButtons();
		m_CurrentLangCode = LanguageManager::GetLanguageCode();
	}

	void uiTitleBar::BuildMenuButtons()
	{
		m_Buttons.clear();

		float x = kMenuStartX;
		float y = kMenuRowTop;
		float buttonHeight = kMenuRowHeight;

		std::string Names[] = { "File", "Edit", "View", "Project", "Build", "Debug", "Tools", "Help", "Search" };
		const nlohmann::json& j = LanguageManager::GetText();
		Names[0] = j.value("File", "File");
		Names[1] = j.value("Edit", "Edit");
		Names[2] = j.value("View", "View");
		Names[3] = j.value("Project", "Project");
		Names[4] = j.value("Build", "Build");
		Names[5] = j.value("Debug", "Debug");
		Names[6] = j.value("Tools", "Tools");
		Names[7] = j.value("Help", "Help");
		Names[8] = j.value("Search", "Search");

		CodeEditor& editorRef = uiLayer::GetCodeEditor();
		CodeEditor* editor = &editorRef;

		// File
		float buttonWidth = TextRenderer::Get().GetTextWidth(Names[0]) + 30.0f;
		auto Filebtn = std::make_unique<uiButton>(Names[0], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Filebtn->SetCallback([editor, j, x, y, buttonHeight]() mutable
			{
				auto sNew = j.value("New", "New");
				auto sProject = j.value("Project", "Project");
				auto sFile = j.value("File", "File");
				auto sOpen = j.value("Open", "Open");
				auto sSave = j.value("SaveFile", "Save File");
				auto sSaveAs = j.value("SaveAs", "Save As");
				auto sSaveAll = j.value("SaveAllFiles", "Save All Files");

				uiLayer& uiLayerInstance = uiLayer::Get();

				std::vector<PopupMenu::Item> newSub;
				{
					PopupMenu::Item i1;
					i1.label = sProject;
					i1.onClick = [&uiLayerInstance]()
						{
							FX_CORE_INFO("New Project");
							const std::string path = SaveFileDialog("Untitled.frostnux", "Frostnux Solution|*.frostnux");
							if (!path.empty())
								uiLayerInstance.CreateNewSolution(path);
						};
					newSub.push_back(i1);
				}

				std::vector<PopupMenu::Item> openSub;
				{
					PopupMenu::Item i1;
					i1.label = sProject;
					i1.onClick = [&uiLayerInstance]()
						{
							FX_CORE_INFO("Open Project");
							const std::string path = OpenFileDialog("Frostnux Solution|*.frostnux");
							if (!path.empty())
								uiLayerInstance.LoadSolution(path);
						};

					PopupMenu::Item i2;
					i2.label = j.value("Folder", "Folder");
					i2.onClick = [&uiLayerInstance]()
						{
							FX_CORE_INFO("Open Folder");
							const std::string path = SelectFolderDialog();
							if (!path.empty())
								uiLayerInstance.OpenFolder(path);
						};

					openSub.push_back(i1);
					openSub.push_back(i2);
				}

				std::vector<PopupMenu::Item> mainMenu;

				PopupMenu::Item itemNew;
				itemNew.label = sNew;
				itemNew.submenu = std::move(newSub);
				mainMenu.push_back(std::move(itemNew));

				PopupMenu::Item itemOpen;
				itemOpen.label = sOpen;
				itemOpen.submenu = std::move(openSub);
				mainMenu.push_back(std::move(itemOpen));

				PopupMenu::Item itemSave;
				itemSave.label = sSave;
				itemSave.shortcut = "Ctrl+S";
				itemSave.onClick = [editor]() { FX_CORE_INFO("Save"); editor->SaveActiveTab(false); };
				mainMenu.push_back(std::move(itemSave));

				PopupMenu::Item itemSaveAs;
				itemSaveAs.label = sSaveAs;
				itemSaveAs.onClick = [editor]() { FX_CORE_INFO("Save As"); editor->SaveActiveTab(true); };
				mainMenu.push_back(std::move(itemSaveAs));

				PopupMenu::Item itemSaveAll;
				itemSaveAll.label = sSaveAll;
				itemSaveAll.shortcut = "Ctrl+Shift+S";
				itemSaveAll.onClick = [editor]() { FX_CORE_INFO("Save All Files"); editor->SaveAllTabs(); };
				mainMenu.push_back(std::move(itemSaveAll));

				PopupMenu::Get().Open(x, y + buttonHeight, std::move(mainMenu));
			});
		m_Buttons.push_back(std::move(Filebtn));
		x += buttonWidth + 10;

		// Edit
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[1]) + 30.0f;
		auto Editbtn = std::make_unique<uiButton>(Names[1], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Editbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				FX_INFO("Clicked \"Edit\"");
				std::vector<PopupMenu::Item> mainMenu;

				PopupMenu::Item undo;
				undo.label = j.value("Undo", "Undo");
				undo.shortcut = "Ctrl+Z";
				undo.onClick = []()
					{
						static CodeEditor& editor = uiLayer::Get().GetCodeEditor();
						Tab* t = editor.GetTab(editor.activeIndex());
						if (t) editor.doUndo(*t);
					};
				mainMenu.push_back(std::move(undo));

				PopupMenu::Item redo;
				redo.label = j.value("Redo", "Redo");
				redo.shortcut = "Ctrl+Y";
				redo.onClick = []()
					{
						static CodeEditor& editor = uiLayer::Get().GetCodeEditor();
						Tab* t = editor.GetTab(editor.activeIndex());
						if (t) editor.doRedo(*t);
					};
				mainMenu.push_back(std::move(redo));

				PopupMenu::Item copy;
				copy.label = j.value("Copy", "Copy");
				copy.shortcut = "Ctrl+C";
				copy.onClick = []()
					{
						static CodeEditor& editor = uiLayer::Get().GetCodeEditor();
						Tab* t = editor.GetTab(editor.activeIndex());
						if (t) editor.doCopy(*t);
					};
				mainMenu.push_back(std::move(copy));

				PopupMenu::Item cut;
				cut.label = j.value("Cut", "Cut");
				cut.shortcut = "Ctrl+X";
				cut.onClick = []()
					{
						static CodeEditor& editor = uiLayer::Get().GetCodeEditor();
						Tab* t = editor.GetTab(editor.activeIndex());
						if (t) editor.doCut(*t);
					};
				mainMenu.push_back(std::move(cut));

				PopupMenu::Item paste;
				paste.label = j.value("Paste", "Paste");
				paste.shortcut = "Ctrl+V";
				paste.onClick = []()
					{
						static CodeEditor& editor = uiLayer::Get().GetCodeEditor();
						Tab* t = editor.GetTab(editor.activeIndex());
						if (t) editor.doPaste(*t);
					};
				mainMenu.push_back(std::move(paste));

				PopupMenu::Get().Open(x, y + buttonHeight, std::move(mainMenu));
			});
		m_Buttons.push_back(std::move(Editbtn));
		x += buttonWidth + 10;

		// View
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[2]) + 30.0f;
		auto Viewbtn = std::make_unique<uiButton>(Names[2], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Viewbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				FX_INFO("Clicked \"View\"");
			});
		m_Buttons.push_back(std::move(Viewbtn));
		x += buttonWidth + 10;

		// Project
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[3]) + 30.0f;
		auto Projectbtn = std::make_unique<uiButton>(Names[3], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);

		Projectbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				std::vector<PopupMenu::Item> mainMenu;

				PopupMenu::Item newProj;
				newProj.label = j.value("New Project", "New Project");
				newProj.onClick = []()
					{
						const std::string path = SaveFileDialog("Untitled.frostnux", "Frostnux Solution|*.frostnux");
						if (!path.empty()) uiLayer::Get().CreateNewSolution(path);
					};
				mainMenu.push_back(std::move(newProj));

				PopupMenu::Item openProj;
				openProj.label = j.value("Open Project", "Open Project");
				openProj.onClick = []()
					{
						const std::string path = OpenFileDialog("Frostnux Solution|*.frostnux");
						if (!path.empty()) uiLayer::Get().LoadSolution(path);
					};
				mainMenu.push_back(std::move(openProj));

				PopupMenu::Item openFolder;
				openFolder.label = j.value("Open Folder", "Open Folder");
				openFolder.onClick = []()
					{
						const std::string path = SelectFolderDialog();
						if (!path.empty()) uiLayer::Get().OpenFolder(path);
					};
				mainMenu.push_back(std::move(openFolder));

				PopupMenu::Get().Open(x, y + buttonHeight, std::move(mainMenu));
			});
		m_Buttons.push_back(std::move(Projectbtn));
		x += buttonWidth + 10;

		// Build
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[4]) + 30.0f;
		auto Buildbtn = std::make_unique<uiButton>(Names[4], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Buildbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				FX_INFO("Clicked \"Build\"");
			});
		m_Buttons.push_back(std::move(Buildbtn));
		x += buttonWidth + 10;

		// Debug
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[5]) + 30.0f;
		auto Debugbtn = std::make_unique<uiButton>(Names[5], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Debugbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				FX_INFO("Clicked \"Debug\"");
			});
		m_Buttons.push_back(std::move(Debugbtn));
		x += buttonWidth + 10;

		// Tools
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[6]) + 30.0f;
		auto Toolsbtn = std::make_unique<uiButton>(Names[6], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Toolsbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				std::vector<PopupMenu::Item> themesSub;

				auto addThemeItem = [&](Theme theme, const std::string& label, const char* shortcut)
					{
						PopupMenu::Item item;
						item.label = label;
						item.shortcut = shortcut;
						item.onClick = [theme]()
							{
								ThemeManager::SetTheme(theme);
								SettingsManager::Get().Save();
							};
						themesSub.push_back(std::move(item));
					};

				addThemeItem(Theme::Dark, j.value("Dark", "Dark"), "");
				addThemeItem(Theme::Paper, j.value("Paper", "Paper"), "");
				addThemeItem(Theme::Iron, j.value("Iron", "Iron"), "");
				addThemeItem(Theme::Frost, j.value("Frost", "Frost"), "");
				addThemeItem(Theme::Contrast, j.value("Contrast", "Contrast"), "");

				std::vector<PopupMenu::Item> mainMenu;

				PopupMenu::Item itemTheme;
				itemTheme.label = j.value("Theme", "Theme");
				itemTheme.submenu = std::move(themesSub);
				mainMenu.push_back(std::move(itemTheme));

				std::vector<PopupMenu::Item> languagesSub;

				auto addLanguageItem = [&](UiLocale language, const char* label, const char* shortcut)
					{
						PopupMenu::Item item;
						item.label = label;
						item.shortcut = shortcut;
						item.onClick = [language]()
							{
								LanguageManager::SetLanguage(language);
								SettingsManager::Get().Save();
							};
						languagesSub.push_back(std::move(item));
					};

				addLanguageItem(UiLocale::en_US, "English", "");
				addLanguageItem(UiLocale::zh_CN, "简体中文", "");
				addLanguageItem(UiLocale::zh_TW, "繁體中文", "");
				addLanguageItem(UiLocale::ru_RU, "Русский", "");
				addLanguageItem(UiLocale::hu_HU, "Magyar", "");

				PopupMenu::Item itemLanguage;
				itemLanguage.label = j.value("LanguageSwitch", "Language");
				itemLanguage.submenu = std::move(languagesSub);
				mainMenu.push_back(std::move(itemLanguage));

				PopupMenu::Get().Open(x, y + buttonHeight, std::move(mainMenu));
			});
		m_Buttons.push_back(std::move(Toolsbtn));
		x += buttonWidth + 10;

		// Help
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[7]) + 30.0f;
		auto Helpbtn = std::make_unique<uiButton>(Names[7], x, y, buttonWidth, buttonHeight, ButtonStyles::NoBackgroundOrLine);
		Helpbtn->SetCallback([j, x, y, buttonHeight]() mutable
			{
				std::vector<PopupMenu::Item> mainMenu;

				PopupMenu::Item about;
				about.label = j.value("About", "About");
				about.onClick = []()
					{
						FX_CORE_INFO("Clicked \"About\"");
					};
				mainMenu.push_back(std::move(about));

				PopupMenu::Get().Open(x, y + buttonHeight, std::move(mainMenu));
			});
		m_Buttons.push_back(std::move(Helpbtn));
		x += buttonWidth + 10;

		// Search
		x += 10;
		m_SeparateLineX = x;
		m_SeparateLineY = y;
		x += 20;
		buttonWidth = TextRenderer::Get().GetTextWidth(Names[8]) + 30.0f;
		auto addSearchButton = [&](const std::string& text, float width)
			{
				auto btn = std::make_unique<uiButton>(text, x, y, width, buttonHeight, ButtonStyles::NoBackgroundOrLine);
				btn->SetCallback([=]() mutable
					{
						FX_INFO("Clicked \"Search\".");
					});
				m_Buttons.push_back(std::move(btn));
			};
		addSearchButton(Names[8], buttonWidth);
	}

	void uiTitleBar::OnDetach()
	{
		m_Logo->Unload();
	}

	void uiTitleBar::DrawBuildStrips(float width, float deltaTime)
	{
		const float dpi = uiLayer::GetDpiScale();
		const float pitch = kBuildStripPitch * dpi;

		const bool building = uiLayer::Get().IsBuilding();

		if (building)
		{
			m_CompileStripOffset = std::fmod(m_CompileStripOffset + kBuildStripSpeed * dpi * deltaTime, pitch);
			m_CompileStripPulse = std::fmod(m_CompileStripPulse + kBuildStripTwoPi * deltaTime / kBuildStripPulsePeriod, kBuildStripTwoPi);
		}
		else
			m_CompileStripPulse = 0.0f;

		const float breathe = 1.0f - kBuildStripPulseDepth * (0.5f - 0.5f * std::cos(m_CompileStripPulse));

		const auto [tr, tg, tb] = BuildStripTint();

		const float stripW = kBuildStripWidth * dpi;
		const float stripH = kBuildStripHeight * dpi;
		const float skew = kBuildStripSkew * dpi;
		const float glowHalf = stripW * kBuildStripGlowWidth * 0.5f;
		const float glowH = stripH * kBuildStripGlowSpan;
		const float glowLean = skew * 0.5f;
		const float coreAlpha = kBuildStripCoreAlpha * breathe;
		const float glowAlpha = kBuildStripGlowAlpha * breathe;
		const float startX = std::fmod(m_CompileStripOffset, pitch) - pitch;

		Renderer2D::PushClip(0.0f, 0.0f, width, kTitleBarHeight);

		for (float x = startX; x < width + pitch; x += pitch)
		{
			const float centerX = x + stripW * 0.5f;

			Renderer2D::DrawParallelogramGradient(centerX - glowHalf, 0.0f, glowHalf, glowH, glowLean, tr, tg, tb,
				0.0f, glowAlpha, 0.0f, 0.0f);
			Renderer2D::DrawParallelogramGradient(centerX, 0.0f, glowHalf, glowH, glowLean, tr, tg, tb,
				glowAlpha, 0.0f, 0.0f, 0.0f);

			Renderer2D::DrawParallelogram(x, 0.0f, stripW, stripH, skew, tr, tg, tb, coreAlpha);
		}

		Renderer2D::PopClip();
	}

	void uiTitleBar::OnUpdate(float deltaTime)
	{
		std::string langCode = LanguageManager::GetLanguageCode();
		if (m_CurrentLangCode != langCode)
		{
			m_CurrentLangCode = langCode;
			BuildMenuButtons();
		}

		auto& app = Application::Get();
		float width = static_cast<float>(app.GetWindow().GetWidth());
		auto [r, g, b] = ThemeManager::GetBGColor();

		const nlohmann::json& j = LanguageManager::GetText();

		const int	kSteps = 8;
		const float	kH = kTitleBarHeight;

		if (ThemeManager::IsContrastTheme())
		{
			Renderer2D::DrawQuad(0.0f, 0.0f, width, kH, 0.0f, 0.0f, 0.0f, 1.0f);
			Renderer2D::DrawLine(0.0f, kH, width, kH, 1.0f, 1.0f, 1.0f, 1.0f, kHairlineAlpha);
		}
		else
		{
			for (int i = 0; i < kSteps; ++i)
			{
				const float t = static_cast<float>(i) / kSteps;
				const float y = t * kH;
				const float h = (kH / kSteps + 1.0f) * uiLayer::GetDpiScale();
				const float dim = 1.0f - t * 0.25f;
				Renderer2D::DrawRoundedQuad(0.0f, y, width, h, 12.0f, std::min((r + 0.015f) * dim, 1.0f), std::min((g + 0.020f) * dim, 1.0f), std::min((b + 0.045f) * dim, 1.0f), 1.0f);
			}
		}

		DrawBuildStrips(width, deltaTime);

		if (m_Logo && m_Logo->IsLoaded())
		{
			m_Logo->Draw(5, 5, kLogoSide, kLogoSide);
		}

		const float versionInk = ThemeManager::Foreground();
		const float versionX = width / 2.0f - TextRenderer::Get().GetTextWidth(s_DetailedVersion) / 2.0f;
		const float versionY = (kTitleBarHeight - TextRenderer::Get().GetTextHeight()) / 2.0f;
		TextRenderer::Get().DrawTextUTF8(s_DetailedVersion, versionX, versionY, versionInk, versionInk, versionInk, 1.0f);

		for (auto& btn : m_Buttons)
		{
			btn->OnUpdate(0, 0, true);
		}

		const float sepColor = ThemeManager::IsContrastTheme() ? 1.0f : ThemeManager::ForegroundSoft();
		const float sepAlpha = ThemeManager::IsContrastTheme() ? kSeparatorAlpha : kSeparatorAlphaNormal;

		Renderer2D::DrawLine(m_SeparateLineX, m_SeparateLineY + kSeparatorInset, m_SeparateLineX, m_SeparateLineY + kSeparatorBottom, 1.0f, sepColor, sepColor, sepColor, sepAlpha);

		UpdateWindowButtonsPosition((int)width);

		GLFWwindow* win = static_cast<GLFWwindow*>(app.GetWindow().GetNativeWindow());
		m_IsMaximized = glfwGetWindowAttrib(win, GLFW_MAXIMIZED) == GLFW_TRUE;
		DrawMinimizeButton(m_MinimizeRect.x, m_MinimizeRect.y, m_MinimizeRect.w, m_MinimizeRect.h, m_MinimizeHovered);
		DrawMaximizeButton(m_MaximizeRect.x, m_MaximizeRect.y, m_MaximizeRect.w, m_MaximizeRect.h, m_MaximizeHovered, m_IsMaximized);
		DrawCloseButton(m_CloseRect.x, m_CloseRect.y, m_CloseRect.w, m_CloseRect.h, m_CloseHovered);
	}

	bool uiTitleBar::OnEvent(Event& event)
	{
		for (auto& btn : m_Buttons)
		{
			if (btn->OnEvent(event, 0, 0, true))
				return true;
		}

		if (event.GetEventType() == EventType::MouseMoved)
		{
			MouseMovedEvent& e = (MouseMovedEvent&)event;
			float mx = e.GetX(), my = e.GetY();

			if (m_DraggingMainWindow)
			{
				auto* window = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				int windowPosX, windowPosY;

				glfwRestoreWindow(window);
				glfwGetWindowPos(window, &windowPosX, &windowPosY);

				int newX = static_cast<int>(windowPosX + mx - m_DragStartX);
				int newY = static_cast<int>(windowPosY + my - m_DragStartY);
				glfwSetWindowPos(window, newX, newY);
				return true;
			}

			auto updateHover = [&](ButtonRect& rect, bool& hover)
				{
					hover = (mx >= rect.x && mx <= rect.x + rect.w && my >= rect.y && my <= rect.y + rect.h);
				};
			updateHover(m_MinimizeRect, m_MinimizeHovered);
			updateHover(m_MaximizeRect, m_MaximizeHovered);
			updateHover(m_CloseRect, m_CloseHovered);
			return false;
		}
		else if (event.GetEventType() == EventType::MouseButtonPressed)
		{
			MouseButtonPressedEvent& e = (MouseButtonPressedEvent&)event;
			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
			float mx = e.GetMouseX(), my = e.GetMouseY();

			if (mx >= m_MinimizeRect.x && mx <= m_MinimizeRect.x + m_MinimizeRect.w && my >= m_MinimizeRect.y && my <= m_MinimizeRect.y + m_MinimizeRect.h)
			{
				auto* window = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				glfwIconifyWindow(window);
				return true;
			}

			if (mx >= m_MaximizeRect.x && mx <= m_MaximizeRect.x + m_MaximizeRect.w && my >= m_MaximizeRect.y && my <= m_MaximizeRect.y + m_MaximizeRect.h)
			{
				auto* window = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED))
				{
					glfwRestoreWindow(window);
					SettingsManager::Get().Save();
				}
				else
				{
					glfwMaximizeWindow(window);
					SettingsManager::Get().Save();
				}
				return true;
			}

			if (mx >= m_CloseRect.x && mx <= m_CloseRect.x + m_CloseRect.w && my >= m_CloseRect.y && my <= m_CloseRect.y + m_CloseRect.h)
			{
				auto* window = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				glfwSetWindowShouldClose(window, GLFW_TRUE);
				FX_CORE_INFO("Close button clicked!");
				return true;
			}

			if (my < 50)
			{
				bool hitButton = false;

				for (auto& btn : m_Buttons)
				{
					float bx = btn->GetX(), by = btn->GetY(), bw = btn->GetWidth(), bh = btn->GetHeight();
					if (mx >= bx && mx <= bx + bw && my >= by && my <= by + bh)
					{
						hitButton = true;
						break;
					}
				}

				if (!hitButton && ((mx >= m_MinimizeRect.x && mx <= m_MinimizeRect.x + m_MinimizeRect.w && my >= m_MinimizeRect.y && my <= m_MinimizeRect.y + m_MinimizeRect.h) || (mx >= m_MaximizeRect.x && mx <= m_MaximizeRect.x + m_MaximizeRect.w && my >= m_MaximizeRect.y && my <= m_MaximizeRect.y + m_MaximizeRect.h) || (mx >= m_CloseRect.x && mx <= m_CloseRect.x + m_CloseRect.w && my >= m_CloseRect.y && my <= m_CloseRect.y + m_CloseRect.h)))
				{
					hitButton = true;
				}

				if (!hitButton)
				{
					auto* window = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
					glfwGetWindowPos(window, &m_WindowStartX, &m_WindowStartY);
					m_DragStartX = mx;
					m_DragStartY = my;
					m_DraggingMainWindow = true;
					return true;
				}
			}
		}
		else if (event.GetEventType() == EventType::MouseButtonReleased)
		{
			MouseButtonReleasedEvent& e = (MouseButtonReleasedEvent&)event;
			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
			if (m_DraggingMainWindow)
			{
				m_DraggingMainWindow = false;
				return true;
			}
			return false;
		}

		return false;
	}

	void uiTitleBar::UpdateWindowButtonsPosition(int windowWidth)
	{
		const float s = uiLayer::GetDpiScale();
		float btnWidth = 45.0f * s;
		float btnHeight = 45.0f * s;
		float y = 0;
		float rightMargin = 0;
		float startX = windowWidth - 3 * btnWidth - rightMargin;

		m_MinimizeRect = { startX, y, btnWidth, btnHeight };
		m_MaximizeRect = { startX + btnWidth, y, btnWidth, btnHeight };
		m_CloseRect = { startX + 2 * btnWidth, y, btnWidth, btnHeight };
	}

	void uiTitleBar::OnWindowResize(int width, int height)
	{
		UpdateWindowButtonsPosition(width);
	}

	void uiTitleBar::DrawMinimizeButton(float x, float y, float w, float h, bool hovered)
	{
		if (hovered)
		{
			const float hoverPlate = ThemeManager::IsDarkTheme() ? kWindowHoverPlateDark : kWindowHoverPlateLight;
			Renderer2D::DrawRoundedQuad(x, y, w, h, kWindowButtonRadius, hoverPlate, hoverPlate, hoverPlate, 1.0f);
		}
		else
		{
			Renderer2D::DrawRoundedQuad(x, y, w, h, kWindowButtonRadius, 0.0f, 0.0f, 0.0f, 0.0f);
		}

		const float lineY = y + h / 2;
		const float left = x + w * 0.25f;
		const float right = x + w * 0.75f;
		const float ink = ThemeManager::Foreground();

		Renderer2D::DrawLine(left, lineY, right, lineY, kWindowGlyphThickness, ink, ink, ink, 1.0f);
	}

	void uiTitleBar::DrawMaximizeButton(float x, float y, float w, float h, bool hovered, bool isMaximized)
	{
		if (hovered)
		{
			const float hoverPlate = ThemeManager::IsDarkTheme() ? kWindowHoverPlateDark : kWindowHoverPlateLight;
			Renderer2D::DrawRoundedQuad(x, y, w, h, kWindowButtonRadius, hoverPlate, hoverPlate, hoverPlate, 1.0f);
		}

		const float c = ThemeManager::Foreground();

		float margin;
		if (isMaximized)	margin = w * 0.27f;
		else				margin = w * 0.25f;

		float left = x + margin;
		float right = x + w - margin;
		float top = y + margin;
		float bottom = y + h - margin;

		if (isMaximized)
		{
			float offsetOuterX = 1.7f;
			float offsetOuterY = -1.7f;
			float outerX = left + offsetOuterX;
			float outerY = top + offsetOuterY;
			float outerW = right - left;
			float outerH = bottom - top;

			Renderer2D::DrawLine(outerX, outerY, outerX + outerW, outerY, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(outerX + outerW, outerY, outerX + outerW, outerY + outerH, kWindowGlyphThickness, c, c, c, 1.0f);

			float offsetInnerX = -3.4f;
			float offsetInnerY = 3.4f;
			float innerX = outerX + offsetInnerX;
			float innerY = outerY + offsetInnerY;

			Renderer2D::DrawLine(innerX, innerY, innerX + outerW, innerY, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(innerX + outerW, innerY, innerX + outerW, innerY + outerH, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(innerX + outerW, innerY + outerH, innerX, innerY + outerH, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(innerX, innerY + outerH, innerX, innerY, kWindowGlyphThickness, c, c, c, 1.0f);
		}
		else
		{
			Renderer2D::DrawLine(left, top, right, top, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(right, top, right, bottom, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(right, bottom, left, bottom, kWindowGlyphThickness, c, c, c, 1.0f);
			Renderer2D::DrawLine(left, bottom, left, top, kWindowGlyphThickness, c, c, c, 1.0f);
		}
	}

	void uiTitleBar::DrawCloseButton(float x, float y, float w, float h, bool hovered)
	{
		if (hovered)
		{
			Renderer2D::DrawRoundedQuad(x, y, w, h, kWindowButtonRadius, 1.0f, 0.0f, 0.0f, 1.0f);
		}

		float margin = w * 0.25f;
		float left = x + margin;
		float right = x + w - margin;
		float top = y + margin;
		float bottom = y + h - margin;

		float c = ThemeManager::Foreground();

		Renderer2D::DrawLine(left, top, right, bottom, kWindowGlyphThickness, c, c, c, 1.0f);
		Renderer2D::DrawLine(right, top, left, bottom, kWindowGlyphThickness, c, c, c, 1.0f);
	}

	void uiTitleBar::RefreshText()
	{
		BuildMenuButtons();
	}

}
