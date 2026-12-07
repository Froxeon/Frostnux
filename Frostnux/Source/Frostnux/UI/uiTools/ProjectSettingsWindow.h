#pragma once
#include "uiWindow.h"
#include "Frostnux/ProjectSystem/Solution.h"

namespace Frostnux {

	class ProjectSettingsWindow : public uiWindow
	{
	public:
		ProjectSettingsWindow(const std::string& name);
		virtual ~ProjectSettingsWindow() = default;

		virtual void OnUpdate(float deltaTime) override;
		virtual bool OnEvent(Event& event) override;
		virtual void DrawContent() override;

		void SetTargetProject(Project* project);
	private:
		Project* m_Project = nullptr;
		int m_CurrentTab = 0; // 0: General, 1: Compiler, 2: Linker

		ProjectConfig* GetActiveConfig() const;

		void DrawGeneralTab(float x, float y, float w);
		void DrawCompilerTab(float x, float y, float w);
		void DrawLinkerTab(float x, float y, float w);

		void DrawStringList(const std::vector<std::string>& list, float x, float y, float w, std::function<void(int)> onDelete, std::function<void()> onAdd);
		bool DrawButton(const std::string& text, float x, float y, float w, float h);
	};

}
