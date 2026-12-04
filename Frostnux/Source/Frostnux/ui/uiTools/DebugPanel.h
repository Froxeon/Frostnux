#pragma once
#include "uiWindow.h"
#include "Frostnux/DebugSystem/Debugger.h"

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
		std::vector<std::string> m_WatchInputs;

		void DrawWatches(float x, float y, float w, float h);
		void DrawToolbar(float x, float y, float w);
		void DrawStack(float x, float y, float w, float h);
		void DrawVars(float x, float y, float w, float h);
	};

}
