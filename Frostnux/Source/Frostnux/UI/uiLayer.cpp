#include <fxpch.h>
#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/Managers/Language.h"
#include "Frostnux/Managers/Theme.h"
#include "uiLayer.h"
#include "uiTools/ui.h"
#include "Frostnux/Core/Log.h"
#include "Frostnux/Core/Application.h"
#include "uiTools/DockSystem.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <chrono>
#include <future>
#include "Frostnux/Managers/SettingsManager.h"
#include "Frostnux/Core/FileDialog.h"
#include "uiTools/TextInputDialog.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/BuildSystem/ProcessRunner.h"
#include "uiTools/uiMessageBox.h"

namespace Frostnux
{
	float uiLayer::s_DpiScale = 1.0f;
	float uiLayer::s_EditorZoom = 1.0f;
	static bool s_RestoringEditorState = false;
	static bool s_StateSavePending = false;
	static double s_StateSaveAt = 0.0;
	static bool s_EditorZoomDirty = false;

	namespace {

		constexpr float kDockAreaTop = 130.0f;
		constexpr float kDockAreaBottomGap = 165.0f;
		constexpr float kDockAreaBottomGapResize = 160.0f;

		std::vector<std::string> CollectIncludeDirs(const Solution& sol)
		{
			std::vector<std::string> dirs;

			for (const auto& p : sol.projects)
			{
				if (!p) continue;

				dirs.push_back(p->Directory().generic_string());

				const ProjectConfig* cfg = p->ActiveConfig();
				if (!cfg) continue;

				for (const auto& inc : cfg->includeDirs)
					dirs.push_back((p->Directory() / inc).generic_string());
			}

			return dirs;
		}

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
			if (ms == "/O2" || ms == "-O2")  return "-O2 -flto=auto -pipe -ffunction-sections -fdata-sections -DNDEBUG";
			if (ms == "/O1" || ms == "-O1")  return "-O1";
			if (ms == "/Ox" || ms == "-O3")  return "-O3 -flto=auto -pipe -ffunction-sections -fdata-sections -DNDEBUG";
			if (ms == "/Os" || ms == "-Os")  return "-Os -flto=auto -pipe -ffunction-sections -fdata-sections -DNDEBUG";
			if (ms == "/Od" || ms == "-O0")  return "-O0 -g";
			return ms.empty() ? std::string("-O2") : ms;
		}

		bool IsFlagSpace(char c)
		{
			return c == ' ' || c == '\t' || c == '\n' || c == '\r';
		}

		void AppendFlags(std::vector<std::string>& out, const std::string& flags)
		{
			size_t i = 0;
			while (i < flags.size())
			{
				while (i < flags.size() && IsFlagSpace(flags[i])) ++i;
				if (i >= flags.size()) break;

				std::string token;
				if (flags[i] == '"')
				{
					++i;
					while (i < flags.size() && flags[i] != '"') token.push_back(flags[i++]);
					if (i < flags.size()) ++i;
				}
				else
				{
					while (i < flags.size() && !IsFlagSpace(flags[i])) token.push_back(flags[i++]);
				}

				if (!token.empty()) out.push_back(std::move(token));
			}
		}

		std::string JoinArgs(const std::vector<std::string>& args, const char* sep)
		{
			std::string out;
			for (size_t i = 0; i < args.size(); ++i)
			{
				if (i > 0) out += sep;
				out += args[i];
			}
			return out;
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

		uint64_t NewestTimestamp(const std::vector<std::filesystem::path>& paths)
		{
			uint64_t newest = 0;
			for (const auto& p : paths)
			{
				const uint64_t t = GetFileTimestamp(p);
				if (t > newest) newest = t;
			}
			return newest;
		}

		uint64_t HashString(const std::string& s)
		{
			uint64_t h = 14695981039346656037ull;
			for (unsigned char c : s)
			{
				h ^= c;
				h *= 1099511628211ull;
			}
			return h;
		}

		std::filesystem::path ObjectPathFor(const std::filesystem::path& objDir, const std::filesystem::path& srcRel)
		{
			std::string key = srcRel.generic_string();
			for (auto& c : key)
			{
				if (c == '/' || c == '\\' || c == ':' || c == ' ')
					c = '_';
			}
			return objDir / (key + ".o");
		}

		std::vector<std::filesystem::path> ReadDepfile(const std::filesystem::path& depPath)
		{
			std::vector<std::filesystem::path> deps;

			std::ifstream file(depPath, std::ios::binary);
			if (!file) return deps;

			std::string line;
			std::string joined;
			while (std::getline(file, line))
			{
				if (!line.empty() && line.back() == '\r') line.pop_back();

				if (!line.empty() && line.back() == '\\')
				{
					line.pop_back();
					joined += line;
					joined += ' ';
					continue;
				}

				joined += line;
				break;
			}

			const auto sep = joined.find(": ");
			if (sep == std::string::npos) return deps;

			const std::string rest = joined.substr(sep + 2);

			std::string token;
			for (size_t i = 0; i < rest.size(); ++i)
			{
				const char c = rest[i];

				if (c == '\\' && i + 1 < rest.size() && rest[i + 1] == ' ')
				{
					token += ' ';
					++i;
					continue;
				}

				if (c == ' ' || c == '\t')
				{
					if (!token.empty())
					{
						deps.emplace_back(token);
						token.clear();
					}
					continue;
				}

				token += c;
			}

			if (!token.empty()) deps.emplace_back(token);

			return deps;
		}

		bool NeedsCompile(const std::filesystem::path& obj, const std::filesystem::path& dep, const std::filesystem::path& baseDir)
		{
			const uint64_t objTime = GetFileTimestamp(obj);
			if (objTime == 0) return true;

			const auto deps = ReadDepfile(dep);
			if (deps.empty()) return true;

			for (auto d : deps)
			{
				if (d.is_relative()) d = baseDir / d;

				const uint64_t t = GetFileTimestamp(d);
				if (t == 0 || t > objTime) return true;
			}
			return false;
		}

		struct BuildArtifact
		{
			std::filesystem::path libPath;
			std::filesystem::path includeDir;
		};

		std::filesystem::path ArtifactOutputDir(const Project* proj)
		{
			return proj->Directory() / proj->outputDir / proj->activeConfig;
		}

		std::filesystem::path StaticLibOutput(const Project* proj, const std::filesystem::path& outDir)
		{
			return outDir / (std::string(kStaticLibPrefix) + proj->name + kStaticLibExt);
		}

		std::filesystem::path SharedLibOutput(const Project* proj, const std::filesystem::path& outDir)
		{
			return outDir / (std::string(kSharedLibPrefix) + proj->name + kSharedLibExt);
		}

		std::filesystem::path ExecutableOutput(const Project* proj, const std::filesystem::path& outDir)
		{
			return outDir / (proj->name + kExeExt);
		}

		std::filesystem::path ResolveStartupExe(Solution& sol)
		{
			Project* startupProj = sol.GetStartupProject();
			if (!startupProj || startupProj->kind != ProjectKind::ConsoleApp) return {};

			return ExecutableOutput(startupProj, ArtifactOutputDir(startupProj));
		}

		std::vector<std::string> ComposeDepArgs(const Project* proj, const std::unordered_map<std::string, BuildArtifact>& artifacts)
		{
			std::vector<std::string> depArgs;
			for (const auto& depName : proj->dependencies)
			{
				auto it = artifacts.find(depName);
				if (it != artifacts.end())
				{
					depArgs.push_back("-I" + it->second.includeDir.generic_string());
					depArgs.push_back(it->second.libPath.generic_string());
				}
			}
			return depArgs;
		}

		std::vector<std::string> ComposeCfgArgs(const Project* proj)
		{
			std::vector<std::string> cfgArgs;
			const ProjectConfig* cfg = proj->ActiveConfig();
			if (!cfg) return cfgArgs;

			for (const auto& inc : cfg->includeDirs) cfgArgs.push_back("-I" + (proj->Directory() / inc).generic_string());
			for (const auto& def : cfg->defines) cfgArgs.push_back("-D" + def);
			for (const auto& libDir : cfg->libraryDirs) cfgArgs.push_back("-L" + (proj->Directory() / libDir).generic_string());
			for (const auto& lib : cfg->libraries) cfgArgs.push_back("-l" + lib);

			return cfgArgs;
		}

		std::vector<std::string> ComposeBaseArgs(const Project* proj, const BuildToolchain& tc)
		{
			std::string optFlags = "-O2 -DNDEBUG";
			const ProjectConfig* cfg = proj->ActiveConfig();
			if (cfg) optFlags = OptimizationFlags(cfg->optimization);

			std::vector<std::string> baseArgs;
			baseArgs.push_back(tc.compiler.generic_string());
			baseArgs.push_back("-std=" + proj->standard);
			AppendFlags(baseArgs, optFlags);
			baseArgs.push_back("-Wall");
			baseArgs.push_back("-fdiagnostics-column-unit=byte");
			AppendFlags(baseArgs, tc.compilerExtraFlags);
			return baseArgs;
		}

		uint64_t ComposeArgSignature(const std::vector<std::string>& baseArgs, const std::vector<std::string>& cfgArgs, const std::vector<std::string>& depArgs)
		{
			return HashString(JoinArgs(baseArgs, "|") + "|" + JoinArgs(cfgArgs, "|") + "|" + JoinArgs(depArgs, "|"));
		}

		BuildToolchain CachedToolchain()
		{
			static BuildToolchain cached;
			static bool resolved = false;

			std::error_code ec;
			if (resolved && !cached.compiler.empty() && !std::filesystem::exists(cached.compiler, ec))
				resolved = false;

			if (!resolved)
			{
				cached = LocateToolchain();
				resolved = true;
			}

			return cached;
		}

		struct StaleProbeEntry
		{
			std::filesystem::path obj;
			std::filesystem::path dep;
			std::filesystem::path baseDir;
		};

		struct StaleProbe
		{
			bool							exeMissing = false;
			bool							signatureMismatch = false;
			uint64_t						exeTime = 0;
			std::vector<StaleProbeEntry>	entries;
			std::vector<std::filesystem::path>	linkInputs;
		};

		bool BuildStaleProbe(Solution& sol, const std::filesystem::path& exePath, bool hasUnsavedEdits, StaleProbe& probe)
		{
			probe = StaleProbe{};

			if (exePath.empty() || !std::filesystem::exists(exePath))
			{
				probe.exeMissing = true;
				return true;
			}

			probe.exeTime = GetFileTimestamp(exePath);
			if (probe.exeTime == 0)
			{
				probe.exeMissing = true;
				return true;
			}

			if (hasUnsavedEdits) return true;

			Project* startupProj = sol.GetStartupProject();
			if (!startupProj) return false;

			const BuildToolchain tc = CachedToolchain();
			std::unordered_map<std::string, BuildArtifact> artifacts;

			for (Project* proj : sol.GetBuildOrder(startupProj))
			{
				if (!proj) continue;

				proj->ScanSources();

				const auto outDir = ArtifactOutputDir(proj);
				const auto objDir = outDir / "obj";

				uint64_t stored = 0;
				{
					std::ifstream sigIn(objDir / "build.signature", std::ios::binary);
					if (!(sigIn >> stored)) stored = 0;
				}

				const auto depArgs = ComposeDepArgs(proj, artifacts);
				const auto cfgArgs = ComposeCfgArgs(proj);
				const auto baseArgs = ComposeBaseArgs(proj, tc);

				if (stored != ComposeArgSignature(baseArgs, cfgArgs, depArgs))
					probe.signatureMismatch = true;

				for (const auto& srcRel : proj->sources)
				{
					auto obj = ObjectPathFor(objDir, srcRel);
					auto dep = obj;
					dep.replace_extension(".d");

					probe.entries.push_back({ std::move(obj), std::move(dep), proj->Directory() });
				}

				if (proj->kind == ProjectKind::StaticLib)
					artifacts[proj->name] = { StaticLibOutput(proj, outDir), proj->Directory() };
				else if (proj->kind == ProjectKind::DynamicLib)
					artifacts[proj->name] = { SharedLibOutput(proj, outDir), proj->Directory() };

				auto artifact = artifacts.find(proj->name);
				if (artifact != artifacts.end())
					probe.linkInputs.push_back(artifact->second.libPath);
			}

			return false;
		}

		bool EvaluateStaleProbe(const StaleProbe& probe)
		{
			if (probe.exeMissing || probe.exeTime == 0) return true;
			if (probe.signatureMismatch) return true;

			for (const auto& input : probe.linkInputs)
			{
				const uint64_t inputTime = GetFileTimestamp(input);
				if (inputTime == 0 || inputTime > probe.exeTime) return true;
			}

			for (const auto& entry : probe.entries)
			{
				if (NeedsCompile(entry.obj, entry.dep, entry.baseDir)) return true;

				const uint64_t objTime = GetFileTimestamp(entry.obj);
				if (objTime == 0 || objTime > probe.exeTime) return true;
			}

			return false;
		}

	}

	GLRenderer uiLayer::m_EditorRenderer;
	GLRenderer uiLayer::m_EditorCodeRenderer{ "code_zoom" };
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
		m_ProjectIndex.SetRoot(m_Solution.Directory().string());
		m_ProjectIndex.SetIncludeDirs(CollectIncludeDirs(m_Solution));
		m_ProjectIndex.ScanAsync();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: background scan started for {}", path);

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

		m_ProjectIndex.SetRoot(m_Solution.Directory().string());
		m_ProjectIndex.SetIncludeDirs(CollectIncludeDirs(m_Solution));
		m_ProjectIndex.ScanAsync();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: background scan started for {}", path);

		const std::string projectRoot = fs::path(path).parent_path().string();
		SettingsManager::Get().OpenProject(projectRoot);
	}

	void uiLayer::OnAttach()
	{
		auto& app = Application::Get();

		s_DpiScale = 1.0f;
		FX_CORE_INFO("DPI Scale: {}", s_DpiScale);

		int width = app.GetWindow().GetWidth();
		int height = app.GetWindow().GetHeight();

		Renderer2D::Init();

		auto& settings = SettingsManager::Get().GetSettings();

		const nlohmann::json& j = LanguageManager::GetText();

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
		DockSystem::Get().Initialize(0.0f, kDockAreaTop, (float)width, (float)height - kDockAreaBottomGap);

		m_Properties = new PropertiesWindow(j.value("Properties", "Properties"));
		m_SolutionExplorer = new SolutionExplorer(j.value("SolutionExplorer", "Solution Explorer"), &m_Solution, m_Properties);
		m_SolutionExplorer->SetFileOpenCallback([this](const std::string& path)
			{
				auto* tab = m_Editor.openFile(path);
				if (tab) tab->invalidateHighlight();
			});
		m_OutputPanel = new OutputPanel(j.value("Output", "Output"));

		m_ErrorListPanel = new ErrorListPanel(j.value("Error List", "Error List"));
		m_ErrorListPanel->OnDiagnosticClicked = [this](const Diagnostic& d)
			{
				if (d.file.empty() || d.line <= 0) return;
				m_Editor.GotoLocation(d.file.string(), d.line, d.column);
			};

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
				m_DebugEventQueue.push({ DebugEvent::Type::Running, {} });
			};
		m_Debugger->OnExited = [this]()
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Exited, {} });
			};
		m_Debugger->OnError = [this](const std::string& msg)
			{
				std::lock_guard<std::mutex> g(m_DebugEventMutex);
				m_DebugEventQueue.push({ DebugEvent::Type::Error, {}, msg });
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
		m_Windows.push_back(m_ErrorListPanel);
		m_Windows.push_back(m_SolutionExplorer);
		m_Windows.push_back(m_Properties);
		m_Windows.push_back(m_DebugPanel);

		auto& dock = DockSystem::Get();
		dock.RegisterWindow("Solution Explorer", m_SolutionExplorer);
		dock.RegisterWindow("Properties", m_Properties);
		dock.RegisterWindow("Output", m_OutputPanel);
		dock.RegisterWindow("Error List", m_ErrorListPanel);
		dock.RegisterWindow("Debug", m_DebugPanel);

		const std::filesystem::path layoutPath = std::filesystem::current_path() / "Resources" / "layout.json";
		bool loaded = dock.LoadLayout(layoutPath);

		if (!loaded)
		{
			dock.DockWindow(m_SolutionExplorer, DockRegion::Left);
			dock.DockWindow(m_Properties, DockRegion::Right);
			dock.DockWindow(m_OutputPanel, DockRegion::Bottom);
			dock.AddAsTab(m_OutputPanel, m_ErrorListPanel);
			dock.AddAsTab(m_OutputPanel, m_DebugPanel);
		}
		else
		{
			for (auto* win : m_Windows)
			{
				if (dock.IsWindowDocked(win) || win->IsFloating()) continue;

				if (win == m_ErrorListPanel || win == m_DebugPanel || win == m_OutputPanel)
					dock.AddAsTab(m_OutputPanel, win);
				else if (win == m_Properties)
					dock.DockWindow(win, DockRegion::Right);
				else
					dock.DockWindow(win, DockRegion::Left);
			}
		}


		for (auto* win : m_Windows)
		{
			win->OnAttach();
		}

		s_EditorZoom = std::clamp(SettingsManager::Get().GetSettings().editorZoom, 0.5f, 3.0f);
		ReloadEditorFonts();
		RefreshStatusRight();

		m_Editor.SetZoomRequest([this](float delta)
			{
				if (delta == 0.0f) return;
				AdjustEditorZoom(delta > 0.0f ? 1.1f : 1.0f / 1.1f);
			});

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
		m_Editor.SetOnTabListChanged([this]() { RequestSaveEditorState(); });

		m_Lint = std::make_unique<LintService>();
		m_Editor.SetOnFileSaved([this](const std::string& path) { ScheduleLint(path); });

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
		const std::vector<std::string> openFiles = projSettings.openFiles;
		const std::vector<EditorFileState> fileStates = projSettings.fileStates;
		const auto& recentFiles = sm.GetSettings().recentFiles;

		s_RestoringEditorState = true;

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

		m_Editor.ApplyFileStates(fileStates);

		if (activeIdx >= 0 && activeIdx < m_Editor.tabCount())
			m_Editor.switchTabTo(activeIdx);

		s_RestoringEditorState = false;
	}

	void uiLayer::RequestSaveEditorState()
	{
		if (s_RestoringEditorState)
			return;

		s_StateSavePending = true;
		s_StateSaveAt = glfwGetTime();
	}

	void uiLayer::SaveEditorState()
	{
		if (s_RestoringEditorState)
			return;

		s_StateSavePending = false;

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
			projSettings.fileStates = m_Editor.CaptureFileStates();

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
		if (s_StateSavePending)
			SaveEditorState();

		ProcessRunner::TerminateAll();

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

	bool uiLayer::RequestClose()
	{
		if (!m_Editor.HasUnsavedChanges())
			return false;

		uiMessageBox::Get().OpenWithDiscard("Unsaved changes", "You have unsaved changes.\nSave all files before closing?",
			[this]()
			{
				m_Editor.SaveAllTabs();
				Application::Get().GetWindow().Close();
			},
			[]()
			{
				Application::Get().GetWindow().Close();
			});

		return true;
	}

	bool uiLayer::WantsRedraw() const
	{
		if (m_IsBuilding.load(std::memory_order_relaxed)) return true;
		if (m_Pending != PendingAction::None) return true;
		if (m_CheckTarget != PendingAction::None) return true;
		if (s_EditorZoomDirty) return true;
		if (m_BuildPhase.load(std::memory_order_relaxed) != BuildPhase::Idle) return true;
		if (m_OutputPending.load(std::memory_order_relaxed)) return true;
		if (m_DiagnosticPending.load(std::memory_order_relaxed)) return true;
		if (m_Debugger && m_Debugger->State() != DebugState::NotRunning) return true;
		if (m_MouseCapture != MouseCapture::None) return true;

		return false;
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
		FlushDiagnosticQueue();
		PollLint();
		FlushDebugQueue();

		if (s_EditorZoomDirty)
		{
			s_EditorZoomDirty = false;
			ReloadEditorFonts();

			auto& settings = SettingsManager::Get().GetSettings();
			if (std::abs(settings.editorZoom - s_EditorZoom) >= 0.0001f)
			{
				settings.editorZoom = s_EditorZoom;
				SettingsManager::Get().Save();
			}
		}

		if (m_CheckTarget != PendingAction::None && m_StaleFuture.valid() &&
			m_StaleFuture.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
		{
			const bool stale = m_StaleFuture.get();
			const PendingAction target = m_CheckTarget;
			const bool exeMissing = m_CheckExeMissing;

			m_CheckTarget = PendingAction::None;

			FinishStaleCheck(stale, exeMissing, target);
		}

		if (m_Pending != PendingAction::None && !m_IsBuilding)
		{
			const PendingAction pending = m_Pending;
			m_Pending = PendingAction::None;

			const std::filesystem::path exePath = ResolveStartupExe(m_Solution);
			const bool haveExe = !exePath.empty() && std::filesystem::exists(exePath);
			const bool buildOk = m_BuildOk.load();

			if (buildOk && haveExe)
			{
				if (pending == PendingAction::Run) LaunchBuiltExe();
				else LaunchDebugSession();
			}
			else if (buildOk)
			{
				QueueOutput(pending == PendingAction::Run
					? "[Run] Build succeeded but no executable was found."
					: "[Debug] Build succeeded but no executable was found.");
			}
			else
			{
				QueueOutput(pending == PendingAction::Run
					? "[Run] Build failed, executable not started."
					: "[Debug] Build failed, debugger not started.");
			}
		}

		if (s_StateSavePending && (glfwGetTime() - s_StateSaveAt) >= 0.4)
			SaveEditorState();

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
			dock.Initialize(0.0f, kDockAreaTop, expectW, expectH);
		}

		dock.Update(deltaTime);

		Renderer2D::Begin((float)width, (float)height);

		if (!m_MouseCacheValid)
		{
			double rawX = 0.0, rawY = 0.0;
			glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &rawX, &rawY);
			m_MouseCacheX = static_cast<float>(rawX);
			m_MouseCacheY = static_cast<float>(rawY);
			m_MouseCacheValid = true;
		}

		const double mx = m_MouseCacheX;
		const double my = m_MouseCacheY;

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

	bool uiLayer::OnEvent(Event& event)
	{
		const auto etype = event.GetEventType();
		const bool isMouse = (etype == EventType::MouseMoved || etype == EventType::MouseButtonPressed || etype == EventType::MouseButtonReleased || etype == EventType::MouseScrolled);
		const bool isLeftPress = (etype == EventType::MouseButtonPressed && static_cast<MouseButtonPressedEvent&>(event).GetMouseButton() == 0);
		const bool isLeftRelease = (etype == EventType::MouseButtonReleased && static_cast<MouseButtonReleasedEvent&>(event).GetMouseButton() == 0);

		if (isMouse)
			MouseCircle::Get().OnEvent(event);

		auto clearCapture = [this]()
			{
				m_MouseCapture = MouseCapture::None;
				m_CapturedWindow = nullptr;
			};

		auto isWindowAlive = [this](uiWindow* w) -> bool
			{
				if (!w) return false;
				for (auto* x : m_Windows) if (x == w) return true;
				for (auto* x : DockSystem::Get().GetFloatingWindows()) if (x == w) return true;
				return false;
			};

		{
			EventDispatcher dispatcher(event);
			dispatcher.Dispatch<WindowResizeEvent>([this](WindowResizeEvent& e)
				{
					m_MouseCacheValid = false;
					DockSystem::Get().Initialize(0.0f, kDockAreaTop, (float)e.GetWidth(), (float)e.GetHeight() - kDockAreaBottomGapResize);
					return false;
				});
		}

		if (uiMessageBox::Get().IsOpen())
		{
			uiMessageBox::Get().OnEvent(event);
			if (isLeftRelease) clearCapture();
			return true;
		}

		if (PopupMenu::Get().HandleEvent(&event))
		{
			if (isLeftRelease) clearCapture();
			return true;
		}

		if (TextInputDialog::Get().OnEvent(event))
		{
			if (isLeftRelease) clearCapture();
			return true;
		}

		if (etype == EventType::MouseMoved || isLeftRelease)
		{
			switch (m_MouseCapture)
			{
			case MouseCapture::Window:
				if (m_CapturedWindow && isWindowAlive(m_CapturedWindow))
				{
					m_CapturedWindow->OnEvent(event);
					if (isLeftRelease) clearCapture();
					return true;
				}
				clearCapture();
				break;

			case MouseCapture::Editor:
				m_Editor.OnEvent(event);
				if (m_Editor.tabCount() == 0)
					m_WelcomePage.OnEvent(event);
				if (isLeftRelease) clearCapture();
				return true;

			case MouseCapture::Dock:
				DockSystem::Get().OnEvent(event);
				DockSystem::Get().HandleSplitterEvent(event);
				if (isLeftRelease) clearCapture();
				return true;

			case MouseCapture::Overlay:
				if (m_TitleBar) m_TitleBar->OnEvent(event);
				if (m_ShortcutBar) m_ShortcutBar->OnEvent(event);
				if (isLeftRelease) clearCapture();
				return true;

			default:
				break;
			}
		}

		if (etype == EventType::MouseMoved || isLeftRelease)
		{
			if (DockSystem::Get().HasActiveMouseDrag())
			{
				m_MouseCapture = MouseCapture::Dock;
				DockSystem::Get().OnEvent(event);
				DockSystem::Get().HandleSplitterEvent(event);
				if (isLeftRelease) clearCapture();
				return true;
			}

			if (m_Editor.IsMouseCaptured())
			{
				m_MouseCapture = MouseCapture::Editor;
				m_Editor.OnEvent(event);
				if (isLeftRelease) clearCapture();
				return true;
			}
		}

		if (isLeftPress)
			clearCapture();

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
			if (ctrl && (key == FX_KEY_EQUAL || key == FX_KEY_KP_ADD)) { AdjustEditorZoom(1.1f); return true; }
			if (ctrl && (key == FX_KEY_MINUS || key == FX_KEY_KP_SUBTRACT)) { AdjustEditorZoom(1.0f / 1.1f); return true; }
			if (ctrl && (key == FX_KEY_0 || key == FX_KEY_KP_0)) { ResetEditorZoom(); return true; }
		}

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

			m_MouseCacheX = wmx;
			m_MouseCacheY = wmy;
			m_MouseCacheValid = true;

			const auto& floatsRef = DockSystem::Get().GetFloatingWindows();

			auto& floats = m_FloatScratch;
			floats.assign(floatsRef.begin(), floatsRef.end());

			auto& floatingSet = m_FloatingScratch;
			floatingSet.clear();
			floatingSet.reserve(floats.size());
			for (auto* w : floats) floatingSet.insert(w);

			for (auto it = floats.rbegin(); it != floats.rend(); ++it)
			{
				uiWindow* win = *it;
				if (!win || !win->IsVisible()) continue;

				if (wmx >= win->m_RectX && wmx <= win->m_RectX + win->m_RectWidth && wmy >= win->m_RectY && wmy <= win->m_RectY + win->m_RectHeight)
				{
					win->OnEvent(event);
					if (isLeftPress)
					{
						m_CapturedWindow = win;
						m_MouseCapture = MouseCapture::Window;
					}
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
					if (isLeftPress)
					{
						m_CapturedWindow = win;
						m_MouseCapture = MouseCapture::Window;
					}
					return true;
				}
			}

			if (DockSystem::Get().OnEvent(event))
			{
				if (isLeftPress) m_MouseCapture = MouseCapture::Dock;
				return true;
			}
			if (DockSystem::Get().HandleSplitterEvent(event))
			{
				if (isLeftPress) m_MouseCapture = MouseCapture::Dock;
				return true;
			}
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

		if (m_TitleBar && m_TitleBar->OnEvent(event))
		{
			if (isLeftPress) m_MouseCapture = MouseCapture::Overlay;
			return true;
		}
		if (m_ShortcutBar && m_ShortcutBar->OnEvent(event))
		{
			if (isLeftPress) m_MouseCapture = MouseCapture::Overlay;
			return true;
		}

		if (isMouse && !DockSystem::Get().HasActiveMouseDrag())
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
				const bool handled = (m_Editor.tabCount() > 0) ? m_Editor.OnEvent(event) : m_WelcomePage.OnEvent(event);
				if (handled)
				{
					if (isLeftPress) m_MouseCapture = MouseCapture::Editor;
					return true;
				}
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
				float wx = (float)win->GetX();
				float wy = (float)win->GetY();
				float ww = (float)win->GetWidth();
				float wh = (float)win->GetHeight();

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
		const nlohmann::json& j = LanguageManager::GetText();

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
		m_OutputPending.store(true, std::memory_order_relaxed);
	}

	void uiLayer::QueueOutputBlock(const std::vector<std::string>& lines)
	{
		std::lock_guard<std::mutex> lock(m_OutputMutex);
		for (const auto& line : lines)
			m_OutputQueue.push(line);
		if (!lines.empty())
			m_OutputPending.store(true, std::memory_order_relaxed);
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
		m_OutputPending.store(false, std::memory_order_relaxed);
	}

	void uiLayer::EnqueueDiagnostics(const std::vector<Diagnostic>& diags)
	{
		if (diags.empty()) return;

		std::lock_guard<std::mutex> lock(m_DiagnosticMutex);
		m_DiagnosticQueue.insert(m_DiagnosticQueue.end(), diags.begin(), diags.end());
		m_DiagnosticPending.store(true, std::memory_order_relaxed);
	}

	void uiLayer::FlushDiagnosticQueue()
	{
		if (!m_ErrorListPanel) return;

		std::vector<Diagnostic> drained;
		{
			std::lock_guard<std::mutex> lock(m_DiagnosticMutex);
			if (m_DiagnosticQueue.empty()) return;
			drained.swap(m_DiagnosticQueue);
		}
		m_DiagnosticPending.store(false, std::memory_order_relaxed);

		m_BuildDiagnostics.insert(m_BuildDiagnostics.end(), drained.begin(), drained.end());
		RefreshDiagnostics();
	}

	void uiLayer::RefreshDiagnostics()
	{
		m_AllDiagnostics.clear();
		m_AllDiagnostics.reserve(m_BuildDiagnostics.size() + 16);
		m_AllDiagnostics.insert(m_AllDiagnostics.end(), m_BuildDiagnostics.begin(), m_BuildDiagnostics.end());

		for (const auto& entry : m_EditorDiagnostics)
			m_AllDiagnostics.insert(m_AllDiagnostics.end(), entry.second.begin(), entry.second.end());

		if (m_ErrorListPanel)
			m_ErrorListPanel->SetDiagnostics(m_AllDiagnostics);

		m_Editor.SetDiagnostics(m_AllDiagnostics);

		if (m_StatusBar && m_ErrorListPanel)
		{
			const int ec = m_ErrorListPanel->GetErrorCount();
			const int wc = m_ErrorListPanel->GetWarningCount();
			m_DiagStatusText = (ec == 0 && wc == 0) ? std::string{} : std::to_string(ec) + " error(s), " + std::to_string(wc) + " warning(s)";
			RefreshStatusRight();
		}
	}

	void uiLayer::ScheduleLint(const std::string& path)
	{
		if (!m_Lint || path.empty())
			return;

		std::string ext = std::filesystem::path(path).extension().string();

		for (char& c : ext)
		{
			if (c >= 'A' && c <= 'Z')
				c = static_cast<char>(c - 'A' + 'a');
		}

		if (ext != ".cpp" && ext != ".cc" && ext != ".cxx" && ext != ".h" &&
			ext != ".hpp" && ext != ".hxx" && ext != ".inl" && ext != ".ixx")
			return;

		const std::filesystem::path filePath(path);
		Project* owner = nullptr;

		for (const auto& p : m_Solution.projects)
		{
			if (!p)
				continue;

			const auto dir = p->Directory();

			if (dir.empty())
				continue;

			std::error_code ec;
			const auto rel = std::filesystem::relative(filePath, dir, ec);

			if (ec || rel.empty())
				continue;

			const std::string relStr = rel.generic_string();

			if (relStr == ".." || relStr.rfind("../", 0) == 0)
				continue;

			owner = p.get();
			break;
		}

		if (!owner)
			return;

		const BuildToolchain tc = LocateToolchain();

		if (tc.compiler.empty())
			return;

		LintConfig config;
		config.compiler = tc.compiler.generic_string();
		config.workingDir = owner->Directory().generic_string();
		config.flags.push_back("-std=" + owner->standard);
		config.flags.push_back("-Wall");
		config.flags.push_back("-fdiagnostics-column-unit=byte");
		AppendFlags(config.flags, tc.compilerExtraFlags);

		if (const ProjectConfig* cfg = owner->ActiveConfig())
		{
			for (const auto& inc : cfg->includeDirs)
				config.flags.push_back("-I" + (owner->Directory() / inc).generic_string());

			for (const auto& def : cfg->defines)
				config.flags.push_back("-D" + def);
		}

		m_Lint->SetConfig(config);
		m_Lint->Schedule(path);
	}

	void uiLayer::PollLint()
	{
		if (!m_Lint)
			return;

		std::unordered_map<std::string, std::vector<Diagnostic>> updates;

		if (!m_Lint->TakeUpdates(updates))
			return;

		for (auto& entry : updates)
		{
			if (entry.second.empty())
				m_EditorDiagnostics.erase(entry.first);
			else
				m_EditorDiagnostics[entry.first] = std::move(entry.second);
		}

		RefreshDiagnostics();
	}
	void uiLayer::ReloadEditorFonts()
	{
		auto& fm = FontManager::Get();
		const float baseSize = 16.0f * s_DpiScale;
		const float codeSize = baseSize * s_EditorZoom;

		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Regular.ttf", baseSize, FontStyle::Regular);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Bold.ttf", baseSize, FontStyle::Bold);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-Italic.ttf", baseSize, FontStyle::Italic);
		fm.LoadFont("code", "Resources/Fonts/CascadiaCode-BoldItalic.ttf", baseSize, FontStyle::BoldItalic);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Normal.otf", FontStyle::Regular);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Bold.otf", FontStyle::Bold);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Regular.otf", FontStyle::Italic);
		fm.AddFallback("code", "Resources/Fonts/SourceHanSansSC-Heavy.otf", FontStyle::BoldItalic);

		const bool zoomed = std::abs(s_EditorZoom - 1.0f) >= 0.0001f;

		if (zoomed)
		{
			fm.LoadFont("code_zoom", "Resources/Fonts/CascadiaCode-Regular.ttf", codeSize, FontStyle::Regular);
			fm.LoadFont("code_zoom", "Resources/Fonts/CascadiaCode-Bold.ttf", codeSize, FontStyle::Bold);
			fm.LoadFont("code_zoom", "Resources/Fonts/CascadiaCode-Italic.ttf", codeSize, FontStyle::Italic);
			fm.LoadFont("code_zoom", "Resources/Fonts/CascadiaCode-BoldItalic.ttf", codeSize, FontStyle::BoldItalic);
			fm.AddFallback("code_zoom", "Resources/Fonts/SourceHanSansSC-Normal.otf", FontStyle::Regular);
			fm.AddFallback("code_zoom", "Resources/Fonts/SourceHanSansSC-Bold.otf", FontStyle::Bold);
			fm.AddFallback("code_zoom", "Resources/Fonts/SourceHanSansSC-Regular.otf", FontStyle::Italic);
			fm.AddFallback("code_zoom", "Resources/Fonts/SourceHanSansSC-Heavy.otf", FontStyle::BoldItalic);
		}

		m_Editor.SetCodeRenderer(zoomed ? &m_EditorCodeRenderer : nullptr);
		m_Editor.SetZoom(s_EditorZoom);
	}

	void uiLayer::AdjustEditorZoom(float factor)
	{
		const float next = std::clamp(s_EditorZoom * factor, 0.5f, 3.0f);
		if (std::abs(next - s_EditorZoom) < 0.0001f) return;

		s_EditorZoom = next;
		s_EditorZoomDirty = true;
		RefreshStatusRight();
	}

	void uiLayer::ResetEditorZoom()
	{
		if (std::abs(s_EditorZoom - 1.0f) < 0.0001f) return;

		s_EditorZoom = 1.0f;
		s_EditorZoomDirty = true;
		RefreshStatusRight();
	}

	void uiLayer::RefreshStatusRight()
	{
		if (!m_StatusBar) return;

		std::string text = m_DiagStatusText;
		if (std::abs(s_EditorZoom - 1.0f) >= 0.0001f)
		{
			const std::string zoom = std::to_string(static_cast<int>(std::lround(s_EditorZoom * 100.0f))) + "%";
			text = text.empty() ? zoom : (zoom + "    " + text);
		}

		m_StatusBar->SetRightText(text);
	}

	bool uiLayer::BuildSolution()
	{
		if (m_IsBuilding) return false;

		m_Editor.SaveAllTabsSilently();

		Project* startupProj = m_Solution.GetStartupProject();
		if (!startupProj)
		{
			if (m_OutputPanel) m_OutputPanel->AppendLine("[Build] Error: No startup project found.");
			return false;
		}

		if (m_OutputPanel) m_OutputPanel->Clear();
		m_BuildDiagnostics.clear();
		RefreshDiagnostics();
		{
			std::lock_guard<std::mutex> lock(m_DiagnosticMutex);
			m_DiagnosticQueue.clear();
		}
		m_IsBuilding = true;

		if (m_BuildThread.joinable())
			m_BuildThread.join();

		m_BuildThread = std::thread(&uiLayer::BuildThreadFunc, this);
		return true;
	}

	void uiLayer::BuildThreadFunc()
	{
		struct FlagGuard
		{
			std::atomic<bool>& f;
			std::atomic<float>& prog;
			std::atomic<BuildPhase>& phase;
			~FlagGuard() { f.store(false); prog.store(-1.0f); phase.store(BuildPhase::Idle); }
		} guard{ m_IsBuilding, m_BuildProgress, m_BuildPhase };

		m_BuildOk.store(false);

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
		std::atomic<int> currentStep{ 0 };
		m_BuildProgress.store(0.0f);

		std::unordered_map<std::string, BuildArtifact> artifacts;
		artifacts.reserve(buildOrder.size() * 2);

		const BuildToolchain tc = LocateToolchain();
		bool allOk = true;

		for (Project* proj : buildOrder)
		{
			std::vector<std::string> depArgs = ComposeDepArgs(proj, artifacts);

			std::vector<std::string> cfgArgs = ComposeCfgArgs(proj);

			std::vector<std::string> baseArgs = ComposeBaseArgs(proj, tc);

			const auto outDir = ArtifactOutputDir(proj);
			const auto objDir = outDir / "obj";
			std::error_code ec;
			std::filesystem::create_directories(objDir, ec);

			const auto sigPath = objDir / "build.signature";
			const uint64_t sigHash = ComposeArgSignature(baseArgs, cfgArgs, depArgs);

			bool flagsChanged = true;
			{
				std::ifstream sigIn(sigPath, std::ios::binary);
				uint64_t stored = 0;
				if (sigIn >> stored)
					flagsChanged = (stored != sigHash);
			}

			std::vector<std::filesystem::path> objs;
			objs.reserve(proj->sources.size());

			QueueOutput("[Build] Checking " + proj->name + "...");

			if (flagsChanged)
				QueueOutput("  [Flags changed] Rebuilding all sources in " + proj->name);

			struct CompileJob
			{
				std::filesystem::path		src;
				std::vector<std::string>	args;
			};

			std::vector<CompileJob> jobs;
			jobs.reserve(proj->sources.size());

			for (const auto& srcRel : proj->sources)
			{
				auto src = proj->Directory() / srcRel;
				auto obj = ObjectPathFor(objDir, srcRel);
				auto dep = obj;
				dep.replace_extension(".d");

				objs.push_back(obj);

				if (!flagsChanged && !NeedsCompile(obj, dep, proj->Directory()))
				{
					const int step = currentStep.fetch_add(1, std::memory_order_relaxed) + 1;
					m_BuildProgress.store(static_cast<float>(step) / static_cast<float>(totalSteps));
					continue;
				}

				std::vector<std::string> args = baseArgs;
				args.push_back("-MMD");
				args.push_back("-MP");
				args.push_back("-c");
				args.push_back(src.generic_string());
				args.push_back("-o");
				args.push_back(obj.generic_string());
				args.insert(args.end(), cfgArgs.begin(), cfgArgs.end());
				args.insert(args.end(), depArgs.begin(), depArgs.end());
				jobs.push_back({ src, std::move(args) });
			}

			std::atomic<size_t>	nextJob{ 0 };
			std::atomic<int>	compiledCount{ 0 };
			std::atomic<bool>	stop{ false };
			std::mutex			failMutex;
			std::string			failedSource;

			const int jobThreadCount = std::max(1, std::min(16, static_cast<int>(std::thread::hardware_concurrency())));

			auto compileWorker = [&]()
			{
				while (!stop.load(std::memory_order_relaxed))
				{
					const size_t index = nextJob.fetch_add(1, std::memory_order_relaxed);
					if (index >= jobs.size()) return;

					const CompileJob& job = jobs[index];

					std::vector<std::string> lines;
					const int exitCode = ProcessRunner::RunSync(job.args, proj->Directory().string(),
						[&lines](const std::string& line) { lines.push_back(line); });

					lines.insert(lines.begin(), "  Compiling " + job.src.filename().string() + "...");
					if (exitCode != 0)
						lines.push_back("  [Error] Failed compiling " + job.src.filename().string());
					QueueOutputBlock(lines);

					std::vector<Diagnostic> diags;
					for (const auto& l : lines)
					{
						Diagnostic d;
						if (ParseDiagnosticLine(l, d))
						{
							d.project = proj->name;
							diags.push_back(d);
						}
					}
					EnqueueDiagnostics(diags);

					if (exitCode != 0)
					{
						std::lock_guard<std::mutex> lock(failMutex);
						if (failedSource.empty()) failedSource = job.src.filename().string();
						stop.store(true);
					}
					else
					{
						compiledCount.fetch_add(1);
					}

					const int step = currentStep.fetch_add(1, std::memory_order_relaxed) + 1;
					m_BuildProgress.store(static_cast<float>(step) / static_cast<float>(totalSteps));
				}
			};

			if (!jobs.empty())
			{
				const int threadCount = std::min<int>(jobThreadCount, static_cast<int>(jobs.size()));

				std::vector<std::thread> pool;
				pool.reserve(static_cast<size_t>(threadCount > 0 ? threadCount - 1 : 0));
				for (int i = 1; i < threadCount; ++i)
					pool.emplace_back(compileWorker);

				compileWorker();

				for (auto& worker : pool)
					worker.join();
			}

			if (!failedSource.empty())
			{
				QueueOutput("[Build] Failed compiling " + failedSource);
				allOk = false;
			}

			if (!allOk) break;

			std::filesystem::path outPath;
			bool isDll = false;

			if (proj->kind == ProjectKind::StaticLib)
				outPath = StaticLibOutput(proj, outDir);
			else
			{
				isDll = (proj->kind == ProjectKind::DynamicLib);
				outPath = isDll ? SharedLibOutput(proj, outDir) : ExecutableOutput(proj, outDir);
			}

			const uint64_t newestObj = NewestTimestamp(objs);

			uint64_t newestInput = newestObj;
			for (const auto& depName : proj->dependencies)
			{
				auto it = artifacts.find(depName);
				if (it == artifacts.end()) continue;

				const uint64_t depTime = GetFileTimestamp(it->second.libPath);
				if (depTime > newestInput) newestInput = depTime;
			}

			const uint64_t outTime = GetFileTimestamp(outPath);
			const bool needsLink = compiledCount.load() > 0 || outTime == 0 || outTime < newestInput;

			if (!needsLink)
			{
				QueueOutput("  " + proj->name + " is up-to-date.");
			}

			{
				std::ofstream sigOut(sigPath, std::ios::binary | std::ios::trunc);
				sigOut << sigHash;
			}

			int exitCode = 0;

			if (proj->kind == ProjectKind::StaticLib)
			{
				if (needsLink)
				{
					QueueOutput("[Build] Archiving " + proj->name + "...");

					std::error_code rmEc;
					if (std::filesystem::exists(outPath, rmEc))
					{
						QueueOutput("[Link] Replacing stale " + outPath.filename().string());
					}
					std::filesystem::remove(outPath, rmEc);

					std::vector<std::string> arArgs;
					arArgs.push_back(tc.archiver.generic_string());
					arArgs.push_back("rcs");
					arArgs.push_back(outPath.generic_string());
					for (const auto& o : objs) arArgs.push_back(o.generic_string());
					exitCode = ProcessRunner::RunSync(arArgs, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
					if (exitCode != 0) allOk = false;
				}
				artifacts[proj->name] = { outPath, proj->Directory() };
			}
			else
			{
				if (needsLink)
				{
					QueueOutput("[Build] Linking " + proj->name + "...");
					std::vector<std::string> linkArgs = baseArgs;
					linkArgs.push_back("-Wl,--gc-sections");
					if (isDll) linkArgs.push_back("-shared");
					for (const auto& o : objs) linkArgs.push_back(o.generic_string());
					linkArgs.push_back("-o");
					linkArgs.push_back(outPath.generic_string());
					linkArgs.insert(linkArgs.end(), cfgArgs.begin(), cfgArgs.end());
					linkArgs.insert(linkArgs.end(), depArgs.begin(), depArgs.end());

					exitCode = ProcessRunner::RunSync(linkArgs, proj->Directory().string(), [this](const std::string& line) { QueueOutput(line); });
					if (exitCode != 0) allOk = false;
				}

				if (isDll && std::filesystem::exists(outPath))
					artifacts[proj->name] = { outPath, proj->Directory() };
			}

			if (!allOk) break;
		}

		if (allOk)
		{
			m_BuildProgress.store(1.0f);
			m_BuildOk.store(true);
			m_BuildPhase.store(BuildPhase::Success);
			QueueOutput("[Build] Build completed successfully.");
		}
		else
		{
			m_BuildPhase.store(BuildPhase::Failed);
			QueueOutput("[Build] Build failed.");
		}
	}

	void uiLayer::RequestStaleCheck(PendingAction target)
	{
		if (m_CheckTarget != PendingAction::None)
		{
			m_CheckTarget = target;
			return;
		}

		StaleProbe probe;
		const auto exePath = ResolveStartupExe(m_Solution);
		if (exePath.empty())
		{
			if (m_OutputPanel)
			{
				m_OutputPanel->AppendLine(target == PendingAction::Run
					? "[Run] Startup project is not an executable."
					: "[Debug] Startup project is not an executable.");
			}
			return;
		}

		if (BuildStaleProbe(m_Solution, exePath, m_Editor.HasUnsavedChanges(), probe))
		{
			StartPendingBuild(target, probe.exeMissing);
			return;
		}

		m_CheckTarget = target;
		m_CheckExeMissing = probe.exeMissing;
		m_StaleFuture = std::async(std::launch::async, [probe = std::move(probe)]()
			{
				return EvaluateStaleProbe(probe);
			});
	}

	void uiLayer::FinishStaleCheck(bool stale, bool exeMissing, PendingAction target)
	{
		if (stale)
		{
			StartPendingBuild(target, exeMissing);
			return;
		}

		if (target == PendingAction::Run) LaunchBuiltExe();
		else LaunchDebugSession();
	}

	void uiLayer::StartPendingBuild(PendingAction target, bool exeMissing)
	{
		const bool run = (target == PendingAction::Run);

		if (m_OutputPanel)
		{
			m_OutputPanel->AppendLine(exeMissing
				? (run ? "[Run] No executable found, building first..." : "[Debug] No executable found, building first...")
				: (run ? "[Run] Sources changed, rebuilding first..." : "[Debug] Sources changed, rebuilding first..."));
		}

		m_Pending = target;
		if (!BuildSolution()) m_Pending = PendingAction::None;
	}

	void uiLayer::LaunchBuiltExe()
	{
		const std::filesystem::path exePath = ResolveStartupExe(m_Solution);
		if (exePath.empty() || !std::filesystem::exists(exePath)) return;

		if (m_OutputPanel) m_OutputPanel->AppendLine("[Run] Starting " + exePath.string() + "...\n");

		const std::string runDir = exePath.parent_path().string();

		ProcessRunner::Run({ exePath.string() }, runDir, [this](const std::string& line)
			{
				QueueOutput(line);
			},
			[this](int exitCode)
			{
				QueueOutput("\n[Run] Program exited with code: " + std::to_string(exitCode));
			}
		);
	}

	void uiLayer::RunLastBuild()
	{
		if (m_IsBuilding)
		{
			if (m_OutputPanel) m_OutputPanel->AppendLine("[Run] Build in progress, please wait.");
			return;
		}

		RequestStaleCheck(PendingAction::Run);
	}

	void uiLayer::InitShortcutBar()
	{
		if (!m_ShortcutBar)
			return;

		m_ShortcutBar->Clear();
		const nlohmann::json& j = LanguageManager::GetText();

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
		m_ProjectIndex.ScanAsync();
		m_Editor.SetProjectIndex(&m_ProjectIndex);
		FX_CORE_INFO("ProjectIndex: background scan started for {}", folderPath);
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

	void uiLayer::LaunchDebugSession()
	{
		if (!m_Debugger) return;

		if (m_Debugger->State() == DebugState::NotRunning)
		{
			const std::filesystem::path exePath = ResolveStartupExe(m_Solution);
			if (exePath.empty() || !std::filesystem::exists(exePath))
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("[Debug] No executable found.");
				return;
			}
			if (!m_Debugger->Launch(exePath.string(), ""))
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("[Debug] Failed to launch GDB.");
				return;
			}
			SyncBreakpointsToGdb();
		}
		m_Debugger->Continue();
	}

	void uiLayer::StartOrContinueDebug()
	{
		if (!m_Debugger) return;

		if (m_Debugger->State() == DebugState::NotRunning)
		{
			if (m_IsBuilding)
			{
				if (m_OutputPanel) m_OutputPanel->AppendLine("[Debug] Build in progress, please wait.");
				return;
			}

			RequestStaleCheck(PendingAction::Debug);
			return;
		}

		LaunchDebugSession();
	}

}
