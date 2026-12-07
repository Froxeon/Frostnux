#pragma once
#include "uiWindow.h"
#include "Frostnux/DebugSystem/Debugger.h"
#include <map>
#include <set>

namespace Frostnux {

	class DebugPanel : public uiWindow
	{
	public:
		DebugPanel(const std::string& name, IDebugger* dbg);
		~DebugPanel() override;

		virtual void OnUpdate(float deltaTime) override;
		virtual void DrawContent() override;
		virtual bool OnEvent(Event& event) override;
		virtual void RefreshText() override {}

		std::function<void(const MI::Frame&)> OnFrameClicked;
	private:
		IDebugger* m_Debugger = nullptr;

		struct Btn { float x, y, w, h; std::string label; int id; };
		std::vector<Btn> m_Buttons;
		struct FrameHitRect { float x, y, w, h; MI::Frame frame; };
		std::vector<FrameHitRect> m_FrameRects;
		int m_Hovered = -1;
		int m_SelectedLevel = 0;
		std::vector<std::string> m_WatchInputs;

		struct VarRow
		{
			std::string	path;
			int			depth = 0;
			bool		expandable = false;
			bool		expanded = false;
			float		x = 0, y = 0, w = 0, h = 0;
		};

		std::map<std::string, std::vector<MI::Variable>>	m_VarChildren;
		std::set<std::string>								m_Expanded;
		std::vector<VarRow>									m_VarRows;

		void PollExpand();

		void DrawWatches(float x, float y, float w, float h);
		void DrawToolbar(float x, float y, float w);
		void DrawStack(float x, float y, float w, float h);
		void DrawVars(float x, float y, float w, float h);
	};

}
