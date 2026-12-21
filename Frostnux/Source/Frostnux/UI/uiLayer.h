#pragma once
#include "Frostnux/Core/Layer.h"
#include "Frostnux/ProjectService/ProjectIndex.h"
#include "CodeEditor/CodeEditor.h"
#include "CodeEditor/GLRenderer.h"
#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/ProjectSystem/Solution.h"
#include "uiTools/ui.h"
#include "Frostnux/DebugSystem/Debugger.h"
#include "uiTools/ProjectSettingsWindow.h"
#include "Frostnux/BuildSystem/Diagnostic.h"
#include "Frostnux/BuildSystem/LintService.h"
#include "Frostnux/Core/Application.h"

#include <vector>
#include <thread>
#include <mutex>
#include <future>
#include <queue>
#include <atomic>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <memory>

namespace Frostnux {

	class uiWindow;
	class uiTitleBar;
	class uiStatusBar;
	class uiButton;
	class MouseCircle;

	class uiLayer : public Layer
	{
	public:
		static uiLayer& Get();

		uiLayer();
		virtual ~uiLayer();

		virtual void OnAttach() override;
		virtual void OnDetach() override;
		virtual void OnUpdate(float deltaTime) override;
		virtual bool OnEvent(Event& event) override;
		virtual bool RequestClose() override;
		virtual bool WantsRedraw() const override;

		void AddWindow(uiWindow* window);

		static bool IsPointOverAnyWindow(float x, float y);

		static void SaveEditorState();
		static void RequestSaveEditorState();
		static void RestoreEditorState();

		static CodeEditor& GetCodeEditor();

		void LoadSolution(const std::string& path);
		void CreateNewSolution(const std::string& path);

		bool BuildSolution();
		void RunLastBuild();

		void OpenFolder(const std::string& folderPath);

		static float GetDpiScale() { return s_DpiScale; }

		bool IsBuilding() const { return m_IsBuilding.load(); }

		void ShowProjectSettings(Project* proj)
		{
			if (!m_ProjectSettingsWindow || !proj) return;

			m_ProjectSettingsWindow->SetTargetProject(proj);
			m_ProjectSettingsWindow->SetFloating(true);

			auto& app = Application::Get();
			float w = 700.0f;
			float h = 500.0f;
			float x = (app.GetWindow().GetWidth() - w) * 0.5f;
			float y = (app.GetWindow().GetHeight() - h) * 0.5f;

			m_ProjectSettingsWindow->SetSize(x, y, w, h);
			m_ProjectSettingsWindow->SetVisible(true);
		}
	private:
		static GLRenderer m_EditorRenderer;
		static GLRenderer m_EditorCodeRenderer;
		static CodeEditor m_Editor;
		static float s_DpiScale;
		static float s_EditorZoom;

		std::vector<uiWindow*> m_Windows;

		uiTitleBar* m_TitleBar = nullptr;
		uiStatusBar* m_StatusBar = nullptr;
		uiShortcutBar* m_ShortcutBar = nullptr;
		SolutionExplorer* m_SolutionExplorer = nullptr;
		PropertiesWindow* m_Properties = nullptr;
		OutputPanel* m_OutputPanel = nullptr;
		ErrorListPanel* m_ErrorListPanel = nullptr;
		ProjectSettingsWindow* m_ProjectSettingsWindow = nullptr;
		uiWindow* m_CapturedWindow = nullptr;

		std::vector<uiWindow*> m_FloatScratch;
		std::unordered_set<uiWindow*> m_FloatingScratch;

		enum class MouseCapture : uint8_t { None, Window, Editor, Dock, Overlay };
		MouseCapture m_MouseCapture = MouseCapture::None;

		ProjectIndex m_ProjectIndex;
		WelcomePage m_WelcomePage;
		Solution m_Solution;

		std::string m_CurrentLangCode;

		std::thread m_BuildThread;
		std::mutex m_OutputMutex;
		std::queue<std::string> m_OutputQueue;

		std::mutex m_DiagnosticMutex;
		std::vector<Diagnostic> m_DiagnosticQueue;
		std::vector<Diagnostic> m_AllDiagnostics;
		std::vector<Diagnostic> m_BuildDiagnostics;
		std::unordered_map<std::string, std::vector<Diagnostic>> m_EditorDiagnostics;
		std::unique_ptr<LintService> m_Lint;

		std::atomic<bool> m_OutputPending{ false };
		std::atomic<bool> m_DiagnosticPending{ false };

		float m_MouseCacheX = 0.0f;
		float m_MouseCacheY = 0.0f;
		bool  m_MouseCacheValid = false;

		bool m_CurrentIsDarkTheme = false;
		std::atomic<bool> m_IsBuilding{ false };

		enum class BuildPhase : uint8_t { Idle, Success, Failed };
		std::atomic<BuildPhase> m_BuildPhase{ BuildPhase::Idle };
		std::atomic<float> m_BuildProgress{ -1.0f };
		std::atomic<bool> m_BuildOk{ false };
		enum class PendingAction : uint8_t { None, Run, Debug };
		PendingAction m_Pending = PendingAction::None;
		std::string m_DiagStatusText;

		std::future<bool>	m_StaleFuture;
		PendingAction		m_CheckTarget = PendingAction::None;
		bool				m_CheckExeMissing = false;

		std::unique_ptr<IDebugger> m_Debugger;
		DebugPanel* m_DebugPanel = nullptr;

		struct DebugEvent
		{
			enum class Type { Stopped, Running, Exited, Error } type;
			MI::Frame frame;
			std::string message;
		};
		std::queue<DebugEvent>	m_DebugEventQueue;
		std::mutex				m_DebugEventMutex;

		void FlushDebugQueue();
		void StartOrContinueDebug();
		void SyncBreakpointsToGdb();

		void InitShortcutBar();
		void BuildThreadFunc();
		void QueueOutput(const std::string& line);
		void ReloadEditorFonts();
		void AdjustEditorZoom(float factor);
		void ResetEditorZoom();
		void RefreshStatusRight();
		void RequestStaleCheck(PendingAction target);
		void FinishStaleCheck(bool stale, bool exeMissing, PendingAction target);
		void StartPendingBuild(PendingAction target, bool exeMissing);
		void LaunchBuiltExe();
		void LaunchDebugSession();
		void QueueOutputBlock(const std::vector<std::string>& lines);
		void FlushOutputQueue();
		void FlushDiagnosticQueue();
		void ScheduleLint(const std::string& path);
		void PollLint();
		void RefreshDiagnostics();
		void EnqueueDiagnostics(const std::vector<Diagnostic>& diags);
		void RefreshUIText();
		void PollBuildStatus();
		static std::string TranslateText(const std::string& key, const std::string& fallback);
	};

}
