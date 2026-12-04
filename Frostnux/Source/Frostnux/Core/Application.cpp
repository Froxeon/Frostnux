#include <fxpch.h>

#define GLFW_EXPOSE_NATIVE_WIN32
#include "Application.h"
#include "Frostnux/Events/ApplicationEvent.h"
#include "Log.h"
#include "Window.h"
#include "Frostnux/ui/uiTools/uiWindow.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#ifdef FX_PLATFORM_WINDOWS
#include "Platform/Windows/WindowsWindow.h"
#elif define(FX_PLATFORM_LINUX)
#include "Platform/Linux/LinuxWindow.h"
#endif

#include "Input.h"
#include "Frostnux/Managers/SettingsManager.h"

#ifdef FX_PLATFORM_WINDOWS
#include <windows.h>
#include <shellscalingapi.h>
#pragma comment(lib, "shcore.lib")

static void EnableHighDpiAwareness()
{
	HMODULE user32 = LoadLibraryW(L"user32.dll");
	if (user32)
	{
		using Fn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
		auto fn = reinterpret_cast<Fn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
		if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
			return;
	}
	SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);
}
#endif

namespace Frostnux {

#define BIND_EVENT_FN(x) std::bind(&Application::x, this, std::placeholders::_1)

	Application* Application::s_Instance = nullptr;

	Application::Application(const std::vector<std::string>& args)
		: m_CommandLineArgs(args)
	{
		FX_CORE_ASSERT(!s_Instance, "Application already exists!");
		s_Instance = this;

#ifdef FX_PLATFORM_WINDOWS
		EnableHighDpiAwareness();
#endif

		auto& settings = SettingsManager::Get().GetSettings();

		Log::Init();
		FX_CORE_INFO("Initilized log!");

		SettingsManager::Get().Load();

		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;
		
		FX_CORE_INFO("Frostnux is running on theme: {}, language: {}, version: {}",
			ThemeManager::GetThemeName(),
			LanguageManager::GetLanguageName(),
			s_DetailedVersion);

		std::string Name = j.value("Name", "Frostnux");
		std::string WindowName = Name + " - " + s_MainVersion;
		float width = settings.WindowWidth, height = settings.WindowHeight;
		if (width <= 0 || height <= 0)
		{
			width = 1280;
			height = 720;
		}
		WindowProps props(WindowName, width, height);
		m_MainWindow = std::unique_ptr<Window>(Window::Create(props));
		m_MainWindow->SetEventCallback(BIND_EVENT_FN(OnEvent));
		m_MainWindow->SetVSync(true);
		if (SettingsManager::Get().GetSettings().IsMaximize)
		{
			m_MainWindow->Maximize();
		}

		Input::Init();

		if (!s_FontLoaded)
		{
			FX_CORE_INFO("Loading font...");
			TextRenderer::Get().LoadFont("Resources/Fonts/SourceHanSansSC-Normal.otf", s_FontSize);
			s_FontLoaded = true;
			FX_CORE_INFO("Font loaded successfully.");
		}

		SettingsManager::Get().Save();
	}

	Application::~Application()
	{
		TextRenderer::Get().Unload();
		m_MainWindow.reset();

		FX_CORE_WARN("Shutting down Frostnux...");
	}

	void Application::PushLayer(Layer* layer)
	{
		m_LayerStack.PushLayer(layer);
		layer->OnAttach();
	}

	void Application::PushOverlay(Layer* overlay)
	{
		m_LayerStack.PushOverlay(overlay);
		overlay->OnAttach();
	}

	void Application::OnEvent(Event& e)
	{
		EventDispatcher dispatcher(e);
		dispatcher.Dispatch<WindowCloseEvent>(BIND_EVENT_FN(OnWindowClose));
		for (auto it = m_LayerStack.end(); it != m_LayerStack.begin(); )
		{
			(*--it)->OnEvent(e);
			if (e.m_Handled)
				break;
		}
	}

	void Application::Run()
	{
		FX_TRACE("Frostnux Studio initialized and running.");

		if (!m_MainWindow)
		{
			FX_CORE_ERROR("Main window is null!");
			m_Running = false;
			return;
		}

		float lastTime = static_cast<float>(glfwGetTime());
		while (m_Running && !m_MainWindow->ShouldClose())
		{
			const float currentTime = static_cast<float>(glfwGetTime());
			const float deltaTime = currentTime - lastTime;
			lastTime = currentTime;

			auto [r, g, b] = ThemeManager::GetBGColor();
			glClearColor(r, g, b, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT);

			for (Layer* layer : m_LayerStack)
			{
				if (layer) layer->OnUpdate(deltaTime);
			}

			m_MainWindow->SetUnsemi_transparency(unsemi_transparency);
			m_MainWindow->OnUpdate();

			for (auto it = m_Windows.begin(); it != m_Windows.end(); )
			{
				auto& win = *it;
				if (win->ShouldClose())
				{
					it = m_Windows.erase(it);
					continue;
				}
				win->OnUpdate();
				++it;
			}
		}

		for (auto& win : m_Windows)
			win->Close();

		m_Windows.clear();
		m_MainWindow = nullptr;
	}

	bool Application::OnWindowClose(WindowCloseEvent& e) 
	{
		FX_WARN("Window close event received. Shutting down Application...");
		m_Running = false;
		return true;
	}

	Window* Application::CreateGLFWWindow(const WindowProps& props)
	{
		auto newWindow = std::unique_ptr<Window>(Window::Create(props));

		newWindow->SetEventCallback(BIND_EVENT_FN(OnEvent));
		Window* windowPtr = newWindow.get();
		m_Windows.push_back(std::move(newWindow));
		return windowPtr;
	}

}
