#include <fxpch.h>
#include "uiLayer.h"
#include "uiTools/ui.h"
#include "Frostnux/Core/Log.h"
#include "Frostnux/Core/Application.h"
#include "uiTools/DockSystem.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Frostnux/Managers/SettingsManager.h"
#include "Frostnux/Core/FileDialog.h"
#include "uiTools/TextInputDialog.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/BuildSystem/ProcessRunner.h"
#include "uiTools/uiMessageBox.h"

namespace Frostnux
{
	float uiLayer::s_DpiScale = 1.0f;

	namespace {

		struct BuildToolchain
		{
			std::filesystem::path	compiler;
			std::filesystem::path	archiver;
			std::string				compilerExtraFlags;
		};

		BuildToolchain LocateToolchain()
		{
			BuildToolchain tc;
			std::error_code ec;
			const auto root = std::filesystem::current_path(ec);

#ifdef FX_PLATFORM_WINDOWS
			const auto bundledBin = root / "Resources" / "Compilers" / "bin";
			const auto bundledGpp = bundledBin / "g++.exe";
			if (std::filesystem::exists(bundledGpp, ec))
			{
				tc.compiler = bundledGpp;

				const auto bundledAr = bundledBin / "ar.exe";
				tc.archiver = std::filesystem::exists(bundledAr, ec) ? bundledAr : bundledBin / "ar.exe";

				const auto libexec = root / "Resources" / "Compilers" / "libexec" / "gcc" / "x86_64-w64-mingw32";
				if (std::filesystem::exists(libexec, ec))
				{
					for (auto it = std::filesystem::directory_iterator(libexec, ec);
						!ec && it != std::filesystem::directory_iterator(); it.increment(ec))
					{
						if (it->is_directory(ec))
						{
							tc.compilerExtraFlags = " -B \"" + it->path().generic_string() + "\" ";
							break;
						}
					}
				}
				return tc;
			}

			tc.compiler = "g++.exe";
			tc.archiver = "ar.exe";
#else
			tc.compiler = "g++";
			tc.archiver = "ar";
#endif
			return tc;
		}

		std::string QuotePath(const std::filesystem::path& p)
		{
			return "\"" + p.generic_string() + "\"";
		}

		std::string OptimizationFlags(const std::string& ms)
		{
			if (ms == "/O2" || ms == "-O2")  return "-O2 -march=native -flto -DNDEBUG";
			if (ms == "/O1" || ms == "-O1")  return "-O1";
			if (ms == "/Ox" || ms == "-O3")  return "-O3 -march=native -flto -DNDEBUG";
			if (ms == "/Os" || ms == "-Os")  return "-Os -flto -DNDEBUG";
			if (ms == "/Od" || ms == "-O0")  return "-O0 -g";
			return ms.empty() ? std::string("-O2") : ms;
		}

#ifdef FX_PLATFORM_WINDOWS
		constexpr const char* kExeExt = ".exe";
		constexpr const char* kSharedLibPrefix = "";
		constexpr const char* kSharedLibExt = ".dll";
		constexpr const char* kStaticLibPrefix = "lib";
		constexpr const char* kStaticLibExt = ".a";
#else
		constexpr const char* kExeExt = "";
		constexpr const char* kSharedLibPrefix = "lib";
		constexpr const char* kSharedLibExt = ".so";
		constexpr const char* kStaticLibPrefix = "lib";
		constexpr const char* kStaticLibExt = ".a";
#endif

		const char* KindToStr(ProjectKind k)
		{
			switch (k)
			{
			case ProjectKind::StaticLib:	return "static lib";
			case ProjectKind::DynamicLib:	return "dynamic lib";
			default:						return "console app";
			}
		}

		uint64_t GetFileTimestamp(const std::filesystem::path& p)
		{
			std::error_code ec;
			if (!std::filesystem::exists(p, ec)) return 0;
			auto time = std::filesystem::last_write_time(p, ec);
			if (ec) return 0;
			return time.time_since_epoch().count();
		}

		uint64_t GetLatestHeaderTimestamp(Project* proj)
		{
			uint64_t latest = 0;
			std::error_code ec;
			auto base = proj->Directory();
			for (auto it = std::filesystem::recursive_directory_iterator(base, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
			{
				if (it->is_regular_file())
				{
					auto ext = it->path().extension().string();
					if (ext == ".h" || ext == ".hpp" || ext == ".hxx")
					{
						uint64_t t = GetFileTimestamp(it->path());
						if (t > latest) latest = t;
					}
				}
			}
			return latest;
		}

	}

	GLRenderer uiLayer::m_EditorRenderer;
	CodeEditor uiLayer::m_Editor{ &m_EditorRenderer };

	uiLayer& uiLayer::Get()
	{
		static uiLayer instance;
		return instance;
	}

	CodeEditor& uiLayer::GetCodeEditor()
	{
		return m_Editor;
	}

	uiLayer::uiLayer() : Layer("UILayer")
	{}

	uiLayer::~uiLayer()
	{
		if (m_BuildThread.joinable())
			m_BuildThread.join();

		if (m_Debugger)
		{
			m_Debugger->Shutdown();
			m_Debugger.reset();
		}

		for (auto* win : m_Windows)
			delete win;
		m_Windows.clear();
		if (m_TitleBar) delete m_TitleBar;
		if (m_StatusBar) delete m_StatusBar;
		if (m_ShortcutBar) delete m_ShortcutBar;
		FontManager::Get().UnloadAll();
	}

	void uiLayer::LoadSolution(const std::string& path)
	{
		namespace fs = std::filesystem;

		SettingsManager::Get().CloseProject();

		Solution newSol;
		if (!newSol.Load(path))
		{
			FX_CORE_ERROR("Failed to load solution: {}", path);
			return;
		}

		m_Solution = std::move(newSol);
		if (m_SolutionExplorer)
			m_SolutionExplorer->SetSolution(&m_Solution);

		FX_CORE_INFO("Loaded Solution: {}", m_Solution.name);
		m_ProjectIndex.SetRoot(path);
		m_ProjectIndex.Scan();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: indexed {} files", m_ProjectIndex.FileCount());

		const std::string projectRoot = fs::path(path).parent_path().string();
		if (SettingsManager::Get().OpenProject(projectRoot))
			RestoreEditorState();
	}

	void uiLayer::CreateNewSolution(const std::string& path)
	{
		namespace fs = std::filesystem;

		SettingsManager::Get().CloseProject();

		m_Solution = Solution();
		m_Solution.path = path;
		m_Solution.name = fs::path(path).stem().string();

		auto* proj = m_Solution.AddProject(m_Solution.name, ProjectKind::ConsoleApp);

		auto baseDir = fs::path(path).parent_path() / m_Solution.name;
		std::error_code ec;
		fs::create_directories(baseDir / "src", ec);

		auto mainPath = baseDir / "src" / "main.cpp";

		m_Solution.Save(path);

		if (m_SolutionExplorer)
			m_SolutionExplorer->SetSolution(&m_Solution);

		if (auto* tab = m_Editor.openFile(mainPath.string()))
			tab->invalidateHighlight();

		FX_CORE_INFO("Created new Solution at: {}", path);

		m_ProjectIndex.SetRoot(path);
		m_ProjectIndex.Scan();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: indexed {} files", m_ProjectIndex.FileCount());

		const std::string projectRoot = fs::path(path).parent_path().string();
		SettingsManager::Get().OpenProject(projectRoot);
	}

	void uiLayer::OnAttach()
	{
		auto& app = Application::Get();

		s_DpiScale = std::max(app.GetWindow().GetContentScaleX(), app.GetWindow().GetContentScaleY());
		FX_CORE_INFO("DPI Scale: {}", s_DpiScale);

		int width = app.GetWindow().GetWidth();
		int height = app.GetWindow().GetHeight();

		Renderer2D::Init();

		auto& settings = SettingsManager::Get().GetSettings();

		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;

		m_StatusBar = new uiStatusBar();
		m_StatusBar->OnAttach();
		m_StatusBar->SetStatusText(j.value("Ready", "Ready"));

		m_TitleBar = new uiTitleBar();
		m_TitleBar->OnAttach();

		m_CurrentIsDarkTheme = ThemeManager::IsDarkTheme();
		m_ShortcutBar = new uiShortcutBar();
		m_ShortcutBar->OnAttach();
		InitShortcutBar();

		m_Editor.SetDpiScale(s_DpiScale);
		DockSystem::Get().SetDpiScale(uiLayer::GetDpiScale());
		DockSystem::Get().Initialize(0.0f, 130.0f, (float)width, (float)height - 165.0f);

		m_Properties = new PropertiesWindow(j.value("Properties", "Properties"));
		m_SolutionExplorer = new SolutionExplorer(j.value("SolutionExplorer", "Solution Explorer"), &m_Solution, m_Properties);
		m_SolutionExplorer->SetFileOpenCallback([this](const std::string& path)
			{
				auto* tab = m_Editor.openFile(path);
				if (tab) tab->invalidateHighlight();
			});
		m_OutputPanel = new OutputPanel(j.value("Output", "Output"));

		m_Debugger = CreateDebugger();

		m_DebugPanel = new DebugPanel(j.value("Debug", "Debug"), m_Debugger.get());

		m_Debugger->OnStopped = [this](const MI::Frame& f)
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Stopped, f });
			};
		m_Debugger->OnRunning = [this]()
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Running,{} });
			};
		m_Debugger->OnExited = [this]()
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Exited,{} });
			};
		m_Debugger->OnError = [this](const std::string& msg)
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Error,{}, msg });
			};
		m_DebugPanel->OnFrameClicked = [this](const MI::Frame& f)
			{
				if (f.fullname.empty() || f.line <= 0) return;
				m_Editor.GotoLocation(f.fullname, f.line);
			};
		m_Debugger->OnOutput = [this](const std::string& s) { QueueOutput(s); };

		m_ProjectSettingsWindow = new ProjectSettingsWindow(j.value("Properties", "Properties"));
		m_ProjectSettingsWindow->SetVisible(false);

		m_Windows.push_back(m_ProjectSettingsWindow);
		m_Windows.push_back(m_OutputPanel);
		m_Windows.push_back(m_SolutionExplorer);
		m_Windows.push_back(m_Properties);
		m_Windows.push_back(m_DebugPanel);

		auto& dock = DockSystem::Get();
		dock.RegisterWindow("Solution Explorer", m_SolutionExplorer);
		dock.RegisterWindow("Properties", m_Properties);
		dock.RegisterWindow("Output", m_OutputPanel);
		dock.RegisterWindow("Debug", m_DebugPanel);

		const std::filesystem::path layoutPath = std::filesystem::current_path() / "Resources" / "layout.json";
		bool loaded = dock.LoadLayout(layoutPath);

		if (!loaded)
		{
			dock.DockWindow(m_SolutionExplorer, DockRegion::Left);
			dock.DockWindow(m_Properties, DockRegion::Right);
			dock.DockWindow(m_OutputPanel, DockRegion::Bottom);
			dock.DockWindow(m_DebugPanel, DockRegion::Bottom);
		}

		for (auto* win : m_Windows)
		{
			win->OnAttach();
		}

		auto& fm = FontManager::Get();
		const float codeSize = 16.0f * s_DpiScale;
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Regular.ttf", codeSize, FontStyle::Regular);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Bold.ttf", codeSize, FontStyle::Bold);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Italic.ttf", codeSize, FontStyle::Italic);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-BoldItalic.ttf", codeSize, FontStyle::BoldItalic);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Normal.otf", FontStyle::Regular);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Bold.otf", FontStyle::Bold);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Regular.otf", FontStyle::Italic);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Heavy.otf", FontStyle::BoldItalic);

		m_Editor.SetClipboardFunctions([]() -> std::string
			{
				auto* win = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				if (!win) return {};
				const char* s = glfwGetClipboardString(win);
				return s ? std::string(s) : std::string{};
			},
			[](const std::string& s)
			{
				auto* win = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				if (!win) return;
				glfwSetClipboardString(win, s.c_str());
			});
		m_Editor.SetSaveAsDialog([]() -> std::string
			{
				return SaveFileDialog("untitled.cpp", "C++ Files|*.cpp;*.h;*.hpp;*.c|All Files|*.*");
			});
		m_Editor.SetCtrlStateGetter([]() -> bool
			{
				auto* win = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
				if (!win) return false;
				return glfwGetKey(win, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
			});
		m_Editor.SetOnTabListChanged([this]() { SaveEditorState(); });

		m_WelcomePage.OnAttach();
		m_WelcomePage.SetCallbacks(
			[this]()
			{
				const std::string path = SaveFileDialog("Untitled.frostnux", "Frostnux Solution|*.frostnux");
				if (!path.empty()) CreateNewSolution(path);
			},
			[this]()
			{
				const std::string path = OpenFileDialog("Frostnux Solution|*.frostnux");
				if (!path.empty()) LoadSolution(path);
			},
			[this]()
			{
				const std::string path = SelectFolderDialog();
				if (!path.empty()) OpenFolder(path);
			});

		m_CurrentLangCode = LanguageManager::GetLanguageCode();

		auto& args = Application::Get().GetCommandLineArgs();
		if (args.size() > 1)
		{
			std::string projectPath = args[1];
			namespace fs = std::filesystem;
			if (fs::exists(projectPath))
			{
				if (projectPath.ends_with(".frostnux"))
				{
					LoadSolution(projectPath);
				}
				else if (fs::is_directory(projectPath))
				{
					bool foundSolution = false;
					std::error_code ec;
					for (const auto& entry : fs::directory_iterator(projectPath, ec))
					{
						if (ec) break;
						if (entry.is_regular_file() && entry.path().extension() == ".frostnux")
						{
							LoadSolution(entry.path().string());
							foundSolution = true;
							break;
						}
					}
					if (!foundSolution)
						FX_CORE_ERROR("No .frostnux file found in directory (or access denied): {}", projectPath);
				}
			}
			else
			{
				FX_CORE_ERROR("Path passed from command line does not exist!");
			}
		}
	}

	void uiLayer::RestoreEditorState()
	{
		auto& sm = SettingsManager::Get();
		if (!sm.HasProject())
			return;

		const auto& projSettings = sm.GetProjectSettings();
		const auto& openFiles = projSettings.openFiles;
		const auto& recentFiles = sm.GetSettings().recentFiles;

		std::string activePath;
		if (projSettings.activeFileIndex >= 0 && projSettings.activeFileIndex < (int)openFiles.size())
		{
			activePath = openFiles[projSettings.activeFileIndex];
		}
		else if (!recentFiles.empty())
		{
			activePath = recentFiles.front();
		}

		while (m_Editor.tabCount() > 0) m_Editor.closeTab(m_Editor.tabCount() - 1);

		int activeIdx = -1;
		int openIdx = 0;
		for (const auto& path : openFiles)
		{
			Tab* tab = m_Editor.openFile(path);
			if (!tab)
				continue;
			if (path == activePath)
				activeIdx = openIdx;
			++openIdx;
		}

		if (activeIdx >= 0 && activeIdx < m_Editor.tabCount())
			m_Editor.switchTabTo(activeIdx);
	}

	void uiLayer::SaveEditorState()
	{
		auto& sm = SettingsManager::Get();
		auto& settings = sm.GetSettings();

		const std::string activePath = m_Editor.GetActiveFilePath();

		if (!activePath.empty())
		{
			auto& recent = settings.recentFiles;
			recent.erase(std::remove(recent.begin(), recent.end(), activePath), recent.end());
			recent.insert(recent.begin(), activePath);
		}

		if (sm.HasProject())
		{
			auto& projSettings = sm.GetProjectSettings();
			projSettings.openFiles = m_Editor.GetOpenFiles();

			int activeIdx = -1;
			const auto& openFiles = projSettings.openFiles;
			for (size_t i = 0; i < openFiles.size(); ++i)
			{
				if (openFiles[i] == activePath) { activeIdx = (int)i; break; }
			}
			projSettings.activeFileIndex = activeIdx;

			sm.SaveProject();
		}

		sm.Save();
	}

	void uiLayer::OnDetach()
	{
		if (m_BuildThread.joinable())
			m_BuildThread.join();

		if (m_Debugger)
		{
			m_Debugger->Shutdown();
			m_Debugger.reset();
		}

		SettingsManager::Get().SaveProject();
		SettingsManager::Get().Save();

		DockSystem::Get().SaveLayout(std::filesystem::current_path() / "Resources" / "layout.json");

		for (auto* win : m_Windows)
			win->OnDetach();
		if (m_TitleBar) m_TitleBar->OnDetach();
		if (m_StatusBar) m_StatusBar->OnDetach();
		if (m_ShortcutBar) m_ShortcutBar->OnDetach();
		FontManager::Get().UnloadAll();
	}

	void uiLayer::OnUpdate(float deltaTime)
	{
		if (m_StatusBar)
		{
			if (m_IsBuilding)
			{
				float p = m_BuildProgress.load();
				m_StatusBar->SetProgress(p);
			}
			else if (m_BuildProgress.load() < 0.0f)
			{
				m_StatusBar->SetProgress(-1.0f);
			}
		}

		FlushOutputQueue();
		FlushDebugQueue();

		std::string langCode = LanguageManager::GetLanguageCode();
		bool isDark = ThemeManager::IsDarkTheme();
		bool needRebuildShortcuts = false;

		if (m_CurrentLangCode != langCode)
		{
			m_CurrentLangCode = langCode;
			RefreshUIText();
			needRebuildShortcuts = true;
		}
		if (m_CurrentIsDarkTheme != isDark)
		{
			m_CurrentIsDarkTheme = isDark;
			needRebuildShortcuts = true;
		}
		if (needRebuildShortcuts)
			InitShortcutBar();

		auto& app = Application::Get();
		int width = app.GetWindow().GetWidth();
		int height = app.GetWindow().GetHeight();
		if (width == 0 || height == 0) return;

		auto& dock = DockSystem::Get();

		const float expectW = (float)width;
		const float expectH = (float)(height - 165.0f);
		if (!dock.IsInitialized() || std::abs(dock.GetMainW() - expectW) > 1.0f || std::abs(dock.GetMainH() - expectH) > 1.0f)
		{
			dock.Initialize(0.0f, 130.0f, expectW, expectH);
		}

		dock.Update(deltaTime);

		Renderer2D::Begin((float)width, (float)height);

		double mx, my;
		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my);

		const float centerX = dock.GetCenterX();
		const float centerY = dock.GetCenterY();
		const float centerW = dock.GetCenterW();
		const float centerH = dock.GetCenterH();

		m_Editor.update(deltaTime, glfwGetTime());
		if (m_Editor.tabCount() > 0)
			m_Editor.render(centerX, centerY, centerW, centerH);
		else
			m_WelcomePage.Draw(centerX, centerY, centerW, centerH);

		MouseCircle::Get().OnUpdate(deltaTime);

		dock.DrawAreas();
		dock.DrawSplitters();

		if (m_StatusBar)  m_StatusBar->OnUpdate(deltaTime);
		if (m_TitleBar)   m_TitleBar->OnUpdate(deltaTime);
		if (m_ShortcutBar) { m_ShortcutBar->OnUpdate(deltaTime); m_ShortcutBar->Draw(); }

		PopupMenu::Get().Draw();
		TextInputDialog::Get().Draw();
		uiMessageBox::Get().Draw();

		dock.DrawOverlay((float)mx, (float)my);

		Renderer2D::End();
	}

	//bool uiLayer::OnEvent(Event& event)
	//{
	//	const auto etype = event.GetEventType();

	//	if (uiMessageBox::Get().IsOpen())
	//	{
	//		if (uiMessageBox::Get().OnEvent(event)) return true;
	//	}

	//	if (PopupMenu::Get().HandleEvent(&event)) return true;
	//	if (TextInputDialog::Get().OnEvent(event)) return true;

	//	if (etype == EventType::KeyPressed)
	//	{
	//		KeyPressedEvent& e = (KeyPressedEvent&)event;
	//		const int key = e.GetKeyCode();
	//		const int mods = e.GetMods();
	//		const bool ctrl = (mods & FX_KEY_CONTROL) != 0;
	//		const bool shift = (mods & FX_KEY_SHIFT) != 0;

	//		if (key == FX_KEY_F7) { BuildSolution(); return true; }
	//		if (key == FX_KEY_F9)
	//		{
	//			if (Tab* t = m_Editor.activeTab(); t && !t->path.empty())
	//			{
	//				int line = t->selection.active().line + 1;
	//				m_Editor.ToggleBreakpoint(t->path, line);
	//				SyncBreakpointsToGdb();
	//			}
	//			return true;
	//		}
	//		if (key == FX_KEY_F5 && !shift) { StartOrContinueDebug();  return true; }
	//		if (key == FX_KEY_F5 && shift) { if (m_Debugger) m_Debugger->Stop(); return true; }
	//		if (key == FX_KEY_F10) { if (m_Debugger) m_Debugger->StepOver(); return true; }
	//		if (key == FX_KEY_F11 && !shift) { if (m_Debugger) m_Debugger->StepInto(); return true; }
	//		if (key == FX_KEY_F11 && shift) { if (m_Debugger) m_Debugger->StepOut();  return true; }
	//		if (ctrl && key == FX_KEY_S)
	//		{
	//			if (shift) m_Editor.SaveActiveTab(true);
	//			else m_Editor.SaveActiveTab(false);
	//			return true;
	//		}
	//		if (ctrl && key == FX_KEY_F5) { RunLastBuild(); return true; }
	//	}

	//	const bool isMouse = (etype == EventType::MouseMoved || etype == EventType::MouseButtonPressed || etype == EventType::MouseButtonReleased || etype == EventType::MouseScrolled);

	//	if (isMouse)
	//	{
	//		float wmx = 0.0f, wmy = 0.0f;
	//		if (etype == EventType::MouseButtonPressed)
	//		{
	//			auto& pe = static_cast<MouseButtonPressedEvent&>(event);
	//			wmx = pe.GetMouseX(); wmy = pe.GetMouseY();
	//		}
	//		else if (etype == EventType::MouseButtonReleased)
	//		{
	//			auto& re = static_cast<MouseButtonReleasedEvent&>(event);
	//			wmx = re.GetMouseX(); wmy = re.GetMouseY();
	//		}
	//		else if (etype == EventType::MouseMoved)
	//		{
	//			auto& me = static_cast<MouseMovedEvent&>(event);
	//			wmx = me.GetX(); wmy = me.GetY();
	//		}
	//		else
	//		{
	//			double mx, my;
	//			glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my);
	//			wmx = (float)mx; wmy = (float)my;
	//		}

	//		if (m_CapturedWindow && (etype == EventType::MouseMoved || etype == EventType::MouseButtonReleased))
	//		{
	//			if (m_CapturedWindow->OnEvent(event))
	//			{
	//				if (etype == EventType::MouseButtonReleased) m_CapturedWindow = nullptr;
	//				return true;
	//			}
	//		}

	//		const auto& floats = DockSystem::Get().GetFloatingWindows();
	//		for (auto it = floats.rbegin(); it != floats.rend(); ++it)
	//		{
	//			uiWindow* win = *it;
	//			if (!win || !win->IsVisible()) continue;
	//			if (wmx >= win->m_RectX && wmx <= win->m_RectX + win->m_RectWidth && wmy >= win->m_RectY && wmy <= win->m_RectY + win->m_RectHeight)
	//			{
	//				if (win->OnEvent(event))
	//				{
	//					if (etype == EventType::MouseButtonPressed) m_CapturedWindow = win;
	//					return true;
	//				}
	//			}
	//		}

	//		for (auto it = m_Windows.rbegin(); it != m_Windows.rend(); ++it)
	//		{
	//			uiWindow* win = *it;
	//			if (!win || !win->IsVisible()) continue;
	//			if (wmx >= win->m_RectX && wmx <= win->m_RectX + win->m_RectWidth && wmy >= win->m_RectY && wmy <= win->m_RectY + win->m_RectHeight)
	//			{
	//				if (win->OnEvent(event))
	//				{
	//					if (etype == EventType::MouseButtonPressed) m_CapturedWindow = win;
	//					return true;
	//				}
	//			}
	//		}

	//		if (DockSystem::Get().OnEvent(event)) return true;
	//		if (DockSystem::Get().HandleSplitterEvent(event)) return true;
	//	}
	//	else
	//	{
	//		if (DockSystem::Get().OnEvent(event)) return true;
	//		if (DockSystem::Get().HandleSplitterEvent(event)) return true;
	//	}

	//	if (etype == EventType::KeyPressed || etype == EventType::Char)
	//	{
	//		auto* focused = DockSystem::Get().GetFocusedWindow();
	//		if (focused && focused->IsVisible())
	//		{
	//			if (focused->OnEvent(event)) return true;
	//		}
	//		else if (m_Editor.tabCount() > 0)
	//		{
	//			if (m_Editor.OnEvent(event)) return true;
	//		}
	//	}

	//	MouseCircle::Get().OnEvent(event);

	//	if (m_TitleBar && m_TitleBar->OnEvent(event)) return true;
	//	if (m_ShortcutBar && m_ShortcutBar->OnEvent(event)) return true;

	//	if (isMouse && !DockSystem::Get().IsDragging())
	//	{
	//		float mmx = 0.0f, mmy = 0.0f;
	//		if (etype == EventType::MouseButtonPressed) { auto& pe = static_cast<MouseButtonPressedEvent&>(event); mmx = pe.GetMouseX(); mmy = pe.GetMouseY(); }
	//		else if (etype == EventType::MouseButtonReleased) { auto& re = static_cast<MouseButtonReleasedEvent&>(event); mmx = re.GetMouseX(); mmy = re.GetMouseY(); }
	//		else if (etype == EventType::MouseMoved) { auto& me = static_cast<MouseMovedEvent&>(event); mmx = me.GetX(); mmy = me.GetY(); }
	//		else { double mx, my; glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my); mmx = (float)mx; mmy = (float)my; }

	//		auto& dock = DockSystem::Get();
	//		if (mmx >= dock.GetCenterX() && mmx <= dock.GetCenterX() + dock.GetCenterW() && mmy >= dock.GetCenterY() && mmy <= dock.GetCenterY() + dock.GetCenterH())
	//		{
	//			if ((m_Editor.tabCount() > 0) ? m_Editor.OnEvent(event) : m_WelcomePage.OnEvent(event)) return true;
	//		}
	//	}

	//	EventDispatcher dispatcher(event);
	//	dispatcher.Dispatch<WindowResizeEvent>([this](WindowResizeEvent& e)
	//		{
	//			DockSystem::Get().Initialize(0.0f, 130.0f, (float)e.GetWidth(), (float)e.GetHeight() - 160.0f);
	//			return false;
	//		});

	//	return false;
	//}

	bool uiLayer::OnEvent(Event& event)
	{
		const auto etype = event.GetEventType();

		{
			EventDispatcher dispatcher(event);
			dispatcher.Dispatch<WindowResizeEvent>([this](WindowResizeEvent& e)
				{
					DockSystem::Get().Initialize(0.0f, 130.0f, (float)e.GetWidth(), (float)e.GetHeight() - 160.0f);
					return false;
				});
		}

		if (uiMessageBox::Get().IsOpen())
		{
			uiMessageBox::Get().OnEvent(event);
			return true;
		}

		if (PopupMenu::Get().HandleEvent(&event)) return true;
		if (TextInputDialog::Get().OnEvent(event)) return true;

		if (etype == EventType::KeyPressed)
		{
			KeyPressedEvent& e = (KeyPressedEvent&)event;
			const int key = e.GetKeyCode();
			const int mods = e.GetMods();
			const bool ctrl = (mods & FX_KEY_CONTROL) != 0;
			const bool shift = (mods & FX_KEY_SHIFT) != 0;

			if (ctrl && key == FX_KEY_F5) { RunLastBuild(); return true; }
			if (key == FX_KEY_F7) { BuildSolution(); return true; }
			if (key == FX_KEY_F9)
			{
				if (Tab* t = m_Editor.activeTab(); t && !t->path.empty())
				{
					int line = t->selection.active().line + 1;
					m_Editor.ToggleBreakpoint(t->path, line);
					SyncBreakpointsToGdb();
				}
				return true;
			}
			if (key == FX_KEY_F5 && !shift) { StartOrContinueDebug(); return true; }
			if (key == FX_KEY_F5 && shift) { if (m_Debugger) m_Debugger->Stop(); return true; }
			if (key == FX_KEY_F10) { if (m_Debugger) m_Debugger->StepOver(); return true; }
			if (key == FX_KEY_F11 && !shift) { if (m_Debugger) m_Debugger->StepInto(); return true; }
			if (key == FX_KEY_F11 && shift) { if (m_Debugger) m_Debugger->StepOut(); return true; }
			if (ctrl && key == FX_KEY_S)
			{
				if (shift) m_Editor.SaveActiveTab(true);
				else m_Editor.SaveActiveTab(false);
				return true;
			}
		}

		const bool isMouse = (etype == EventType::MouseMoved || etype == EventType::MouseButtonPressed || etype == EventType::MouseButtonReleased || etype == EventType::MouseScrolled);

		auto isWindowAlive = [this](uiWindow* w) -> bool
			{
				if (!w) return false;
				for (auto* x : m_Windows) if (x == w) return true;
				for (auto* x : DockSystem::Get().GetFloatingWindows()) if (x == w) return true;
				return false;
			};

		if (isMouse)
		{
			float wmx = 0.0f, wmy = 0.0f;
			if (etype == EventType::MouseButtonPressed)
			{
				auto& pe = static_cast<MouseButtonPressedEvent&>(event);
				wmx = pe.GetMouseX(); wmy = pe.GetMouseY();
			}
			else if (etype == EventType::MouseButtonReleased)
			{
				auto& re = static_cast<MouseButtonReleasedEvent&>(event);
				wmx = re.GetMouseX(); wmy = re.GetMouseY();
			}
			else if (etype == EventType::MouseMoved)
			{
				auto& me = static_cast<MouseMovedEvent&>(event);
				wmx = me.GetX(); wmy = me.GetY();
			}
			else
			{
				double mx, my;
				glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my);
				wmx = (float)mx; wmy = (float)my;
			}

			if (m_CapturedWindow && (etype == EventType::MouseMoved || etype == EventType::MouseButtonReleased))
			{
				if (!isWindowAlive(m_CapturedWindow))
				{
					m_CapturedWindow = nullptr;
				}
				else
				{
					m_CapturedWindow->OnEvent(event);
					if (etype == EventType::MouseButtonReleased)
						m_CapturedWindow = nullptr;
					return true;
				}
			}

			const auto& floatsRef = DockSystem::Get().GetFloatingWindows();
			std::vector<uiWindow*> floats(floatsRef.begin(), floatsRef.end());

			std::unordered_set<uiWindow*> floatingSet;
			floatingSet.reserve(floats.size());
			for (auto* w : floats) floatingSet.insert(w);

			for (auto it = floats.rbegin(); it != floats.rend(); ++it)
			{
				uiWindow* win = *it;
				if (!win || !win->IsVisible()) continue;

				if (wmx >= win->m_RectX && wmx <= win->m_RectX + win->m_RectWidth && wmy >= win->m_RectY && wmy <= win->m_RectY + win->m_RectHeight)
				{
					win->OnEvent(event);
					if (etype == EventType::MouseButtonPressed)
						m_CapturedWindow = win;
					return true;
				}
			}

			std::vector<uiWindow*> windowsSnapshot(m_Windows.begin(), m_Windows.end());
			for (auto it = windowsSnapshot.rbegin(); it != windowsSnapshot.rend(); ++it)
			{
				uiWindow* win = *it;
				if (!win || !win->IsVisible()) continue;
				if (floatingSet.count(win)) continue;

				if (wmx >= win->m_RectX && wmx <= win->m_RectX + win->m_RectWidth && wmy >= win->m_RectY && wmy <= win->m_RectY + win->m_RectHeight)
				{
					win->OnEvent(event);
					if (etype == EventType::MouseButtonPressed)
						m_CapturedWindow = win;
					return true;
				}
			}

			if (DockSystem::Get().OnEvent(event)) return true;
			if (DockSystem::Get().HandleSplitterEvent(event)) return true;
		}
		else
		{
			if (DockSystem::Get().OnEvent(event)) return true;
			if (DockSystem::Get().HandleSplitterEvent(event)) return true;
		}

		if (etype == EventType::KeyPressed || etype == EventType::Char)
		{
			auto* focused = DockSystem::Get().GetFocusedWindow();
			if (focused && focused->IsVisible())
			{
				if (focused->OnEvent(event)) return true;
			}
			if (m_Editor.tabCount() > 0 && m_Editor.OnEvent(event)) return true;
		}

		MouseCircle::Get().OnEvent(event);

		if (m_TitleBar && m_TitleBar->OnEvent(event)) return true;
		if (m_ShortcutBar && m_ShortcutBar->OnEvent(event)) return true;

		if (isMouse && !DockSystem::Get().IsDragging())
		{
			float mmx = 0.0f, mmy = 0.0f;
			if (etype == EventType::MouseButtonPressed)
			{
				auto& pe = static_cast<MouseButtonPressedEvent&>(event);
				mmx = pe.GetMouseX(); mmy = pe.GetMouseY();
			}
			else if (etype == EventType::MouseButtonReleased)
			{
				auto& re = static_cast<MouseButtonReleasedEvent&>(event);
				mmx = re.GetMouseX(); mmy = re.GetMouseY();
			}
			else if (etype == EventType::MouseMoved)
			{
				auto& me = static_cast<MouseMovedEvent&>(event);
				mmx = me.GetX(); mmy = me.GetY();
			}
			else
			{
				double mx, my;
				glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my);
				mmx = (float)mx; mmy = (float)my;
			}

			auto& dock = DockSystem::Get();
			if (mmx >= dock.GetCenterX() && mmx <= dock.GetCenterX() + dock.GetCenterW() && mmy >= dock.GetCenterY() && mmy <= dock.GetCenterY() + dock.GetCenterH())
			{
				if ((m_Editor.tabCount() > 0) ? m_Editor.OnEvent(event) : m_WelcomePage.OnEvent(event))
					return true;
			}
		}

		return false;
	}

	void uiLayer::AddWindow(uiWindow* window)
	{
		if (window)
		{
			m_Windows.push_back(window);
			window->OnAttach();
		}
	}

	bool uiLayer::IsPointOverAnyWindow(float x, float y)
	{
		auto& instance = Get();
		for (auto* win : instance.m_Windows)
		{
			if (win->IsVisible())
			{
				float wx = win->GetX();
				float wy = win->GetY();
				float ww = win->GetWidth();
				float wh = win->GetHeight();

				if (x >= wx && x <= wx + ww && y >= wy && y <= wy + wh)
				{
					return true;
				}
			}
		}
		return false;
	}

	void uiLayer::RefreshUIText()
	{
		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		if (file)
			file >> j;

		if (m_TitleBar)
		{
			m_TitleBar->RefreshText();
		}

		for (auto* win : m_Windows)
		{
			if (!win) continue;

			if (win)
				win->RefreshText();
		}

		if (m_StatusBar)
		{
			m_StatusBar->SetStatusText(j.value("Ready", "Ready"));
		}
	}

	void uiLayer::QueueOutput(const std::string& line)
	{
		std::lock_guard<std::mutex> lock(m_OutputMutex);
		m_OutputQueue.push(line);
	}

	void uiLayer::FlushOutputQueue()
	{
		if (!m_OutputPanel) return;

		std::lock_guard<std::mutex> lock(m_OutputMutex);
		while (!m_OutputQueue.empty())
		{
			m_OutputPanel->AppendLine(m_OutputQueue.front());
			m_OutputQueue.pop();
		}
	}

	void uiLayer::BuildSolution()
	{
		if (m_IsBuilding) return;

		Project* startupProj = m_Solution.GetStartupProject();
		if (!startupProj)
		{
			if (m_OutputPanel) m_OutputPanel->AppendLine("[Build] Error: No startup project found.");
			return;
		}

		if (m_OutputPanel) m_OutputPanel->Clear();
		m_IsBuilding = true;

		if (m_BuildThread.joinable())
			m_BuildThread.join();

		m_BuildThread = std::thread(&uiLayer::BuildThreadFunc, this);
	}

	//void uiLayer::BuildThreadFunc()
	//{
	//	struct FlagGuard
	//	{
	//		std::atomic<bool>& f;
	//		~FlagGuard() { f.store(false); }
	//	} guard{ m_IsBuilding };

	//	Project* startupProj = m_Solution.GetStartupProject();
	//	if (!startupProj)
	//	{
	//		QueueOutput("[Build] Error: No startup project found.");
	//		return;
	//	}

	//	QueueOutput("[Build] Starting build for " + startupProj->name + "...");

	//	const auto buildOrder = m_Solution.GetBuildOrder(startupProj);
	//	if (buildOrder.empty())
	//	{
	//		QueueOutput("[Build] Error: empty build order.");
	//		return;
	//	}

	//	struct Artifact
	//	{
	//		std::filesystem::path libPath;
	//		std::filesystem::path includeDir;
	//	};
	//	std::unordered_map<std::string, Artifact> artifacts;
	//	artifacts.reserve(buildOrder.size() * 2);

	//	const BuildToolchain tc = LocateToolchain();
	//	QueueOutput("[Build] Compiler: " + tc.compiler.generic_string());
	//	if (!tc.archiver.empty())
	//		QueueOutput("[Build] Archiver: " + tc.archiver.generic_string());

	//	bool allOk = true;

	//	for (Project* proj : buildOrder)
	//	{
	//		proj->ScanSources();

	//		if (proj->sources.empty())
	//		{
	//			QueueOutput("[Build] Skipping " + proj->name + ": no source files.");
	//			continue;
	//		}

	//		const auto outDir = proj->Directory() / proj->outputDir / proj->activeConfig;
	//		std::error_code ec;
	//		std::filesystem::create_directories(outDir, ec);
	//		if (ec)
	//		{
	//			QueueOutput("[Build] Error: cannot create output dir: " + outDir.generic_string());
	//			allOk = false; break;
	//		}

	//		std::vector<std::filesystem::path> srcs;
	//		srcs.reserve(proj->sources.size());
	//		for (const auto& s : proj->sources)
	//			srcs.push_back(proj->Directory() / s);

	//		std::string depFlags;
	//		for (const auto& depName : proj->dependencies)
	//		{
	//			auto it = artifacts.find(depName);
	//			if (it == artifacts.end()) continue;
	//			depFlags += " -I" + QuotePath(it->second.includeDir);
	//			depFlags += " " + QuotePath(it->second.libPath);
	//		}

	//		std::string cfgFlags;
	//		std::string optFlags = "-O2 -DNDEBUG";
	//		const ProjectConfig* cfg = proj->ActiveConfig();
	//		if (cfg)
	//		{
	//			optFlags = OptimizationFlags(cfg->optimization);
	//			for (const auto& inc : cfg->includeDirs)
	//				cfgFlags += " -I" + QuotePath(proj->Directory() / inc);
	//			for (const auto& def : cfg->defines)
	//				cfgFlags += " -D" + def;
	//			for (const auto& libDir : cfg->libraryDirs)
	//				cfgFlags += " -L" + QuotePath(proj->Directory() / libDir);
	//			for (const auto& lib : cfg->libraries)
	//				cfgFlags += " -l" + lib;
	//		}

	//		const std::string baseFlags = " -std=" + proj->standard + " " + optFlags + " -Wall" + tc.compilerExtraFlags;

	//		QueueOutput("[Build] Building " + proj->name + " (" + KindToStr(proj->kind) + ", " + proj->activeConfig + ")");

	//		int exitCode = 0;

	//		if (proj->kind == ProjectKind::StaticLib)
	//		{
	//			std::vector<std::filesystem::path> objs;
	//			objs.reserve(srcs.size());

	//			for (const auto& src : srcs)
	//			{
	//				const auto obj = outDir / (src.stem().string() + ".o");
	//				objs.push_back(obj);

	//				const std::string cmd = QuotePath(tc.compiler) + baseFlags + " -c " + QuotePath(src) + " -o " + QuotePath(obj) + depFlags + cfgFlags;

	//				QueueOutput("[Build] " + cmd);
	//				exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
	//				if (exitCode != 0) break;
	//			}

	//			if (exitCode == 0 && !tc.archiver.empty())
	//			{
	//				const auto libPath = outDir / (std::string(kStaticLibPrefix) + proj->name + kStaticLibExt);

	//				std::string arCmd = QuotePath(tc.archiver) + " rcs " + QuotePath(libPath);
	//				for (const auto& o : objs) arCmd += " " + QuotePath(o);

	//				QueueOutput("[Build] " + arCmd);
	//				exitCode = ProcessRunner::RunSync(arCmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//				if (exitCode == 0)
	//					artifacts[proj->name] = { libPath, proj->Directory() };
	//			}
	//		}
	//		else if (proj->kind == ProjectKind::DynamicLib)
	//		{
	//			const auto out = outDir / (std::string(kSharedLibPrefix) + proj->name + kSharedLibExt);

	//			std::string cmd = QuotePath(tc.compiler) + baseFlags + " -shared";
	//			for (const auto& s : srcs) cmd += " " + QuotePath(s);
	//			cmd += " -o " + QuotePath(out) + depFlags + cfgFlags;

	//			QueueOutput("[Build] " + cmd);
	//			exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//			if (exitCode == 0)
	//				artifacts[proj->name] = { out, proj->Directory() };
	//		}
	//		else // ConsoleApp
	//		{
	//			const auto out = outDir / (proj->name + kExeExt);

	//			std::string cmd = QuotePath(tc.compiler) + baseFlags;
	//			for (const auto& s : srcs) cmd += " " + QuotePath(s);
	//			cmd += " -o " + QuotePath(out) + depFlags + cfgFlags;

	//			QueueOutput("[Build] " + cmd);
	//			exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//			if (exitCode == 0)
	//				m_LastBuiltExe = out.string();
	//		}

	//		if (exitCode != 0)
	//		{
	//			QueueOutput("[Build] Failed building " + proj->name + ". Aborting.");
	//			allOk = false;
	//			break;
	//		}
	//	}

	//	if (allOk)
	//		QueueOutput("[Build] All projects built successfully!");
	//}
	//void uiLayer::BuildThreadFunc()
	//{
	//	struct FlagGuard
	//	{
	//		std::atomic<bool>& f;
	//		std::atomic<float>& prog;
	//		std::atomic<BuildPhase>& phase;
	//		~FlagGuard()
	//		{
	//			f.store(false);
	//			prog.store(-1.0f);
	//			phase.store(BuildPhase::Idle);
	//		}
	//	} guard{ m_IsBuilding, m_BuildProgress, m_BuildPhase };

	//	Project* startupProj = m_Solution.GetStartupProject();
	//	if (!startupProj)
	//	{
	//		QueueOutput("[Build] Error: No startup project found.");
	//		return;
	//	}

	//	QueueOutput("[Build] Starting build for " + startupProj->name + "...");
	//	m_BuildPhase.store(BuildPhase::Idle);

	//	const auto buildOrder = m_Solution.GetBuildOrder(startupProj);
	//	if (buildOrder.empty())
	//	{
	//		QueueOutput("[Build] Error: empty build order.");
	//		return;
	//	}

	//	int totalSteps = 0;
	//	for (Project* proj : buildOrder)
	//	{
	//		proj->ScanSources();
	//		totalSteps += static_cast<int>(proj->sources.size());
	//	}
	//	int currentStep = 0;
	//	m_BuildProgress.store(0.0f);

	//	if (totalSteps == 0)
	//	{
	//		QueueOutput("[Build] Error: no source files found in solution.");
	//		m_BuildPhase.store(BuildPhase::Failed);
	//		return;
	//	}

	//	struct Artifact
	//	{
	//		std::filesystem::path libPath;
	//		std::filesystem::path includeDir;
	//	};
	//	std::unordered_map<std::string, Artifact> artifacts;
	//	artifacts.reserve(buildOrder.size() * 2);

	//	const BuildToolchain tc = LocateToolchain();
	//	QueueOutput("[Build] Compiler: " + tc.compiler.generic_string());
	//	if (!tc.archiver.empty())
	//		QueueOutput("[Build] Archiver: " + tc.archiver.generic_string());

	//	bool allOk = true;

	//	for (Project* proj : buildOrder)
	//	{
	//		std::string depFlags;
	//		for (const auto& depName : proj->dependencies)
	//		{
	//			auto it = artifacts.find(depName);
	//			if (it != artifacts.end())
	//			{
	//				depFlags += " -I" + QuotePath(it->second.includeDir);
	//				depFlags += " " + QuotePath(it->second.libPath);
	//			}
	//		}

	//		std::string cfgFlags;
	//		std::string optFlags = "-O2 -DNDEBUG";
	//		const ProjectConfig* cfg = proj->ActiveConfig();
	//		if (cfg)
	//		{
	//			optFlags = OptimizationFlags(cfg->optimization);
	//			for (const auto& inc : cfg->includeDirs)
	//				cfgFlags += " -I" + QuotePath(proj->Directory() / inc);
	//			for (const auto& def : cfg->defines)
	//				cfgFlags += " -D" + def;
	//			for (const auto& libDir : cfg->libraryDirs)
	//				cfgFlags += " -L" + QuotePath(proj->Directory() / libDir);
	//			for (const auto& lib : cfg->libraries)
	//				cfgFlags += " -l" + lib;
	//		}

	//		const std::string baseFlags = " -std=" + proj->standard + " " + optFlags + " -Wall" + tc.compilerExtraFlags;

	//		QueueOutput("[Build] Building " + proj->name + " (" + KindToStr(proj->kind) + ", " + proj->activeConfig + ")");

	//		const auto outDir = proj->Directory() / proj->outputDir / proj->activeConfig;
	//		std::error_code ec;
	//		std::filesystem::create_directories(outDir, ec);

	//		std::vector<std::filesystem::path> srcs;
	//		for (const auto& s : proj->sources)
	//			srcs.push_back(proj->Directory() / s);

	//		int exitCode = 0;

	//		if (proj->kind == ProjectKind::StaticLib)
	//		{
	//			std::vector<std::filesystem::path> objs;
	//			for (const auto& src : srcs)
	//			{
	//				const auto obj = outDir / (src.stem().string() + ".o");
	//				objs.push_back(obj);

	//				const std::string cmd = QuotePath(tc.compiler) + baseFlags + " -c " + QuotePath(src) + " -o " + QuotePath(obj) + depFlags + cfgFlags;
	//				QueueOutput("[Build] " + cmd);

	//				exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//				if (exitCode == 0)
	//				{
	//					currentStep++;
	//					m_BuildProgress.store(static_cast<float>(currentStep) / static_cast<float>(totalSteps));
	//				}
	//				else
	//				{
	//					break;
	//				}
	//			}

	//			if (exitCode == 0 && !tc.archiver.empty())
	//			{
	//				const auto libPath = outDir / (std::string(kStaticLibPrefix) + proj->name + kStaticLibExt);
	//				std::string arCmd = QuotePath(tc.archiver) + " rcs " + QuotePath(libPath);
	//				for (const auto& o : objs) arCmd += " " + QuotePath(o);

	//				QueueOutput("[Build] " + arCmd);
	//				exitCode = ProcessRunner::RunSync(arCmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//				if (exitCode == 0)
	//					artifacts[proj->name] = { libPath, proj->Directory() };
	//			}
	//		}
	//		else
	//		{
	//			bool isDll = (proj->kind == ProjectKind::DynamicLib);
	//			const auto out = outDir / (isDll ? (std::string(kSharedLibPrefix) + proj->name + kSharedLibExt) : (proj->name + kExeExt));

	//			std::string cmd = QuotePath(tc.compiler) + baseFlags + (isDll ? " -shared " : " ");
	//			for (const auto& s : srcs) cmd += " " + QuotePath(s);
	//			cmd += " -o " + QuotePath(out) + depFlags + cfgFlags;

	//			QueueOutput("[Build] " + cmd);
	//			exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });

	//			if (exitCode == 0)
	//			{
	//				currentStep += static_cast<int>(srcs.size());
	//				m_BuildProgress.store(static_cast<float>(currentStep) / static_cast<float>(totalSteps));

	//				if (isDll)
	//					artifacts[proj->name] = { out, proj->Directory() };
	//				else
	//					m_LastBuiltExe = out.string();
	//			}
	//		}

	//		if (exitCode != 0)
	//		{
	//			QueueOutput("[Build] Failed building " + proj->name + ". Aborting.");
	//			allOk = false;
	//			break;
	//		}
	//	}

	//	if (allOk)
	//	{
	//		m_BuildProgress.store(1.0f);
	//		m_BuildPhase.store(BuildPhase::Success);
	//		QueueOutput("[Build] All projects built successfully!");
	//	}
	//	else
	//	{
	//		m_BuildPhase.store(BuildPhase::Failed);
	//	}
	//}
	void uiLayer::BuildThreadFunc()
	{
		struct FlagGuard
		{
			std::atomic<bool>& f;
			std::atomic<float>& prog;
			std::atomic<BuildPhase>& phase;
			~FlagGuard() { f.store(false); prog.store(-1.0f); phase.store(BuildPhase::Idle); }
		} guard{ m_IsBuilding, m_BuildProgress, m_BuildPhase };

		Project* startupProj = m_Solution.GetStartupProject();
		if (!startupProj)
		{
			QueueOutput("[Build] Error: No startup project found.");
			return;
		}

		QueueOutput("[Build] Starting incremental build...");
		m_BuildPhase.store(BuildPhase::Idle);

		const auto buildOrder = m_Solution.GetBuildOrder(startupProj);
		if (buildOrder.empty())
		{
			QueueOutput("[Build] Error: empty build order.");
			return;
		}

		int totalSteps = 0;
		for (Project* proj : buildOrder)
		{
			proj->ScanSources();
			totalSteps += static_cast<int>(proj->sources.size());
		}
		int currentStep = 0;
		m_BuildProgress.store(0.0f);

		struct Artifact
		{
			std::filesystem::path libPath;
			std::filesystem::path includeDir;
		};
		std::unordered_map<std::string, Artifact> artifacts;
		artifacts.reserve(buildOrder.size() * 2);

		const BuildToolchain tc = LocateToolchain();
		bool allOk = true;

		for (Project* proj : buildOrder)
		{
			std::string depFlags;
			for (const auto& depName : proj->dependencies)
			{
				auto it = artifacts.find(depName);
				if (it != artifacts.end())
				{
					depFlags += " -I" + QuotePath(it->second.includeDir);
					depFlags += " " + QuotePath(it->second.libPath);
				}
			}

			std::string cfgFlags;
			std::string optFlags = "-O2 -DNDEBUG";
			const ProjectConfig* cfg = proj->ActiveConfig();
			if (cfg)
			{
				optFlags = OptimizationFlags(cfg->optimization);
				for (const auto& inc : cfg->includeDirs) cfgFlags += " -I" + QuotePath(proj->Directory() / inc);
				for (const auto& def : cfg->defines) cfgFlags += " -D" + def;
				for (const auto& libDir : cfg->libraryDirs) cfgFlags += " -L" + QuotePath(proj->Directory() / libDir);
				for (const auto& lib : cfg->libraries) cfgFlags += " -l" + lib;
			}

			const std::string baseFlags = " -std=" + proj->standard + " " + optFlags + " -Wall" + tc.compilerExtraFlags;

			const auto outDir = proj->Directory() / proj->outputDir / proj->activeConfig;
			const auto objDir = outDir / "obj";
			std::error_code ec;
			std::filesystem::create_directories(objDir, ec);

			uint64_t latestHeaderTime = GetLatestHeaderTimestamp(proj);
			bool needFullRebuild = false;

			std::vector<std::filesystem::path> objs;
			objs.reserve(proj->sources.size());

			QueueOutput("[Build] Checking " + proj->name + "...");

			int projectCompiledCount = 0;

			for (const auto& srcRel : proj->sources)
			{
				auto src = proj->Directory() / srcRel;
				auto obj = objDir / (src.stem().string() + ".o");
				objs.push_back(obj);

				uint64_t srcTime = GetFileTimestamp(src);
				uint64_t objTime = GetFileTimestamp(obj);

				bool needsCompile = (objTime == 0) || (srcTime > objTime) || (latestHeaderTime > objTime);

				if (needsCompile)
				{
					projectCompiledCount++;

					if (latestHeaderTime > objTime && srcTime <= objTime && !needFullRebuild)
					{
						QueueOutput("  [Header changed] Rebuilding all sources in " + proj->name);
						needFullRebuild = true;
					}

					QueueOutput("  Compiling " + src.filename().string() + "...");
					const std::string cmd = QuotePath(tc.compiler) + baseFlags + " -c " + QuotePath(src) + " -o " + QuotePath(obj) + depFlags + cfgFlags;

					int exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
					if (exitCode != 0)
					{
						QueueOutput("[Build] Failed compiling " + src.filename().string());
						allOk = false;
						break;
					}
				}

				currentStep++;
				m_BuildProgress.store(static_cast<float>(currentStep) / static_cast<float>(totalSteps));
			}

			if (!allOk) break;

			if (projectCompiledCount == 0)
			{
				QueueOutput("  " + proj->name + " is up-to-date.");
			}

			int exitCode = 0;

			if (proj->kind == ProjectKind::StaticLib)
			{
				const auto libPath = outDir / (std::string(kStaticLibPrefix) + proj->name + kStaticLibExt);
				if (projectCompiledCount > 0 || !std::filesystem::exists(libPath))
				{
					QueueOutput("[Build] Archiving " + proj->name + "...");
					std::string arCmd = QuotePath(tc.archiver) + " rcs " + QuotePath(libPath);
					for (const auto& o : objs) arCmd += " " + QuotePath(o);
					exitCode = ProcessRunner::RunSync(arCmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
					if (exitCode != 0) allOk = false;
				}
				artifacts[proj->name] = { libPath, proj->Directory() };
			}
			else
			{
				bool isDll = (proj->kind == ProjectKind::DynamicLib);
				const auto out = outDir / (isDll ? (std::string(kSharedLibPrefix) + proj->name + kSharedLibExt) : (proj->name + kExeExt));

				if (projectCompiledCount > 0 || !std::filesystem::exists(out))
				{
					QueueOutput("[Build] Linking " + proj->name + "...");
					std::string cmd = QuotePath(tc.compiler) + baseFlags + (isDll ? " -shared " : " ");
					for (const auto& o : objs) cmd += " " + QuotePath(o);
					cmd += " -o " + QuotePath(out) + depFlags + cfgFlags;

					exitCode = ProcessRunner::RunSync(cmd, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
					if (exitCode != 0) allOk = false;

					if (allOk)
					{
						if (isDll) artifacts[proj->name] = { out, proj->Directory() };
						else m_LastBuiltExe = out.string();
					}
				}
			}

			if (!allOk) break;
		}

		if (allOk)
		{
			m_BuildProgress.store(1.0f);
			m_BuildPhase.store(BuildPhase::Success);
			QueueOutput("[Build] Build completed successfully.");
		}
		else
		{
			m_BuildPhase.store(BuildPhase::Failed);
			QueueOutput("[Build] Build failed.");
		}
	}

	void uiLayer::RunLastBuild()
	{
		if (m_LastBuiltExe.empty() || !std::filesystem::exists(m_LastBuiltExe))
		{
			if (m_OutputPanel) m_OutputPanel->AppendLine("[Run] Error: No executable found. Build first (F7).");
			return;
		}

		if (m_OutputPanel) m_OutputPanel->AppendLine("[Run] Starting " + m_LastBuiltExe + "...\n");

		ProcessRunner::Run("\"" + m_LastBuiltExe + "\"", "", [this](const std::string& line)
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine(line);
			},
			[this](int exitCode)
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("\n[Run] Program exited with code: " + std::to_string(exitCode));
			}
		);
	}

	void uiLayer::InitShortcutBar()
	{
		if (!m_ShortcutBar)
			return;

		m_ShortcutBar->Clear();
		std::string langPath = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(langPath);
		nlohmann::json j;
		if (file)
			file >> j;

		const bool dark = ThemeManager::IsDarkTheme();
		const std::string suffix = dark ? "_White" : "_Black";

		auto themedPath = [&](const std::string& base) -> std::string
			{
				namespace fs = std::filesystem;
				fs::path p(base);
				fs::path candidatePath = p.parent_path()
					/ (p.stem().string() + suffix + p.extension().string());
				std::string candidate = candidatePath.generic_string();
				return fs::exists(candidatePath) ? candidate : base;
			};

		const std::string findBookmark = themedPath("Resources/Images/FindBookmark.png");
		const std::string addBookmark = themedPath("Resources/Images/AddBookmark.png");
		const std::string deleteBookmark = themedPath("Resources/Images/DeleteBookmark.png");
		const std::string nextBookmark = themedPath("Resources/Images/NextBookmark.png");
		const std::string clearBookmark = themedPath("Resources/Images/ClearBookmarks.png");

		std::vector<ShortcutItem> fileGroup =
		{
			{ "save", themedPath("Resources/Images/SaveFile.png"), j.value("Save", "Save"), []()
				{ FX_INFO("Save"); m_Editor.SaveActiveTab(false); } },
			{ "saveAll", themedPath("Resources/Images/SaveAllFile.png"), j.value("SaveAll", "Save All"), []()
				{ FX_INFO("Save All"); m_Editor.SaveAllTabs(); } }
		};
		std::vector<ShortcutItem> editGroup =
		{
			{ "undo", themedPath("Resources/Images/Undo.png"), j.value("Undo", "Undo"), []()
				{ FX_INFO("Undo"); if (Tab* tab = m_Editor.activeTab()) m_Editor.doUndo(*tab); } },
			{ "redo", themedPath("Resources/Images/Redo.png"), j.value("Redo", "Redo"), []()
				{ FX_INFO("Redo"); if (Tab* tab = m_Editor.activeTab()) m_Editor.doRedo(*tab); } }
		};
		std::vector<ShortcutItem> buildGroup =
		{
			{ "build", themedPath("Resources/Images/Build.png"), j.value("Build", "Build"), [this]()
				{ BuildSolution(); } },
			{ "clean", themedPath("Resources/Images/Clean.png"), j.value("Clean", "Clean"), []()
				{ FX_INFO("Clean"); } },
			{ "run", themedPath("Resources/Images/Run.png"), j.value("Run", "Run"), [this]()
				{ RunLastBuild(); } },
			{ "debug", themedPath("Resources/Images/Debug.png"), j.value("Debug", "Debug"), []()
				{ FX_INFO("Debug"); } }
		};
		std::vector<ShortcutItem> bookmarkGroup =
		{
			{ "findbookmark", findBookmark, j.value("FindBookmark", "Find Bookmark"), []()
				{ FX_INFO("Find Bookmark"); } },
			{ "addbookmark", addBookmark, j.value("AddBookmark", "Add Bookmark"), []()
				{ FX_INFO("Add Bookmark"); } },
			{ "deletebookmark", deleteBookmark, j.value("DeleteBookmark", "Delete Bookmark"), []()
				{ FX_INFO("Delete Bookmark"); } },
			{ "nextbookmark", nextBookmark, j.value("NextBookmark", "Next Bookmark"), []()
				{ FX_INFO("Next Bookmark"); } },
			{ "clearbookmarks", clearBookmark, j.value("ClearBookmarks", "Clear Bookmarks"), []()
				{ FX_INFO("Clear Bookmarks"); } }
		};

		m_ShortcutBar->AddGroup(fileGroup, true);
		m_ShortcutBar->AddGroup(editGroup, true);
		m_ShortcutBar->AddGroup(buildGroup, true);
		m_ShortcutBar->AddGroup(bookmarkGroup, false);
	}

	void uiLayer::OpenFolder(const std::string& folderPath)
	{
		namespace fs = std::filesystem;

		SettingsManager::Get().CloseProject();
		m_Solution = Solution();

		if (m_SolutionExplorer)
			m_SolutionExplorer->SetRootFolder(folderPath);

		FX_CORE_INFO("Opened Folder: {}", folderPath);

		m_ProjectIndex.SetRoot(folderPath);
		m_ProjectIndex.Scan();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: indexed {} files", m_ProjectIndex.FileCount());
	}

	void uiLayer::FlushDebugQueue()
	{
		std::lock_guard<std::mutex> g(m_DebugEventMutex);
		while (!m_DebugEventQueue.empty())
		{
			auto ev = m_DebugEventQueue.front();
			m_DebugEventQueue.pop();

			switch (ev.type)
			{
			case DebugEvent::Type::Stopped:
				if (!ev.frame.fullname.empty())
				{
					if (m_Editor.openFile(ev.frame.fullname))
					{
						m_Editor.SetExecutionLine(ev.frame.fullname, ev.frame.line);
						m_Editor.switchTabTo(m_Editor.tabCount() - 1);
					}
				}
				break;

			case DebugEvent::Type::Running:
				m_Editor.ClearExecutionLine();
				break;

			case DebugEvent::Type::Exited:
				m_Editor.ClearExecutionLine();
				break;

			case DebugEvent::Type::Error:
			{
				std::string msg = ev.message.empty() ? "(unknown)" : ev.message;
				uiMessageBox::Get().Open("GDB Error", msg, []() {});
				break;
			}
			}
		}
	}

	void uiLayer::SyncBreakpointsToGdb()
	{
		if (!m_Debugger) return;

		std::unordered_set<std::string> wanted;
		for (int i = 0; i < m_Editor.tabCount(); ++i)
		{
			Tab* t = m_Editor.GetTab(i);
			if (!t || t->path.empty()) continue;

			if (auto* s = m_Editor.GetBreakpoints(t->path))
			{
				for (int line : *s)
				{
					wanted.insert(t->path + ":" + std::to_string(line));
				}
			}
		}

		m_Debugger->SyncBreakpoints(wanted);
	}

	void uiLayer::StartOrContinueDebug()
	{
		if (!m_Debugger) return;

		if (m_Debugger->State() == DebugState::NotRunning)
		{
			if (m_LastBuiltExe.empty() || !std::filesystem::exists(m_LastBuiltExe))
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("[Debug] Please build first (F7).");
				return;
			}
			if (!m_Debugger->Launch(m_LastBuiltExe, ""))
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("[Debug] Failed to launch GDB.");
				return;
			}
			SyncBreakpointsToGdb();
		}
		m_Debugger->Continue();
	}

}
