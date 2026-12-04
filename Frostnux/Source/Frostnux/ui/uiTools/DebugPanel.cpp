#include "fxpch.h"
#include "DebugPanel.h"
#include "TextRenderer.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Core/Application.h"
#include "../CodeEditor/CodeEditor.h"
#include "TextInputDialog.h"
#include <GLFW/glfw3.h>

namespace Frostnux {

	static constexpr float kBtnH = 26.0f;
	static constexpr float kBtnPad = 6.0f;
	static constexpr float kRowH = 20.0f;

	DebugPanel::DebugPanel(const std::string& name, IDebugger* dbg)
		: uiWindow(name), m_Debugger(dbg)
	{
		SetTitle("Debug");
	}

	DebugPanel::~DebugPanel() = default;

	void DebugPanel::OnUpdate(float dt)
	{
		uiWindow::OnUpdate(dt);
	}

	void DebugPanel::DrawToolbar(float x, float y, float w)
	{
		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;

		bool isDark = ThemeManager::IsDarkTheme();
		Color bg = isDark ? Color{ 0.13f,0.13f,0.15f,1 } : Color{ 0.92f,0.92f,0.94f,1 };
		Renderer2D::DrawRoundedQuad(x, y, w, kBtnH + 8, 3.0f, bg.r, bg.g, bg.b, bg.a);

		std::string Continue = j.value("Continue", "Continue");
		std::string StepOver = j.value("Step Over", "Step Over");
		std::string StepInto = j.value("Step Into", "Step Into");
		std::string StepOut = j.value("Step Out", "Step Out");
		std::string Stop = j.value("Stop", "Stop");
		m_Buttons.clear();
		std::string labels[] = { Continue, StepOver, StepInto, StepOut, Stop };
		float bx = x + 8;
		for (int i = 0; i < 5; ++i)
		{
			std::string lb = labels[i];
			float bw = TextRenderer::Get().GetTextWidth(lb) + 20.0f;
			m_Buttons.push_back({ bx, y + 4, bw, kBtnH, lb, i });
			bx += bw + kBtnPad;
		}

		float btnW = 80.0f;
		float btnX = x + w - btnW - 10.0f;
		m_Buttons.push_back({ btnX, y + 4, btnW, kBtnH, "+ Watch", 5 });

		double mx, my;
		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mx, &my);
		m_Hovered = -1;

		for (auto& b : m_Buttons)
		{
			bool hover = mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h;
			if (hover) m_Hovered = b.id;

			Color c = (b.id == 4) ? (hover ? Color{ 0.85f, 0.2f, 0.2f, 1 } : Color{ 0.55f, 0.2f, 0.2f, 1 }) : (hover ? Color{ 0.22f, 0.36f, 0.55f, 1 } : Color{ 0.20f, 0.20f, 0.24f, 1 });
			Renderer2D::DrawRoundedQuad(b.x, b.y, b.w, b.h, 3.0f, c.r, c.g, c.b, c.a);
			TextRenderer::Get().DrawTextUTF8(b.label, b.x + 10, b.y + 5, 1, 1, 1, 1);
		}
	}

	void DebugPanel::DrawStack(float x, float y, float w, float h)
	{
		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;

		TextRenderer::Get().DrawTextUTF8(j.value("Call Stack", "Call Stack"), x, y, 0.8f, 0.85f, 1.0f, 1.0f);
		float cy = y + 24.0f;

		m_FrameRects.clear();
		if (!m_Debugger) return;

		auto stack = m_Debugger->Stack();
		for (const auto& f : stack)
		{
			if (cy + kRowH > y + h) break;

			m_FrameRects.push_back({ x, cy, w, kRowH, f });

			std::string text = "#" + std::to_string(f.level) + " " + f.func;
			TextRenderer::Get().DrawTextUTF8(text, x, cy, 0.9f, 0.9f, 0.9f, 1);

			std::string loc = f.file + ":" + std::to_string(f.line);
			if (loc.length() > 25) loc = "..." + loc.substr(loc.length() - 22);
			TextRenderer::Get().DrawTextUTF8(loc, x + 160, cy, 0.55f, 0.55f, 0.55f, 1);

			cy += kRowH;
		}
	}

	void DebugPanel::DrawVars(float x, float y, float w, float h)
	{
		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;

		TextRenderer::Get().DrawTextUTF8(j.value("Variables", "Variables"), x, y, 0.8f, 0.85f, 1.0f, 1.0f);
		float cy = y + 24.0f;

		if (!m_Debugger) return;

		auto vars = m_Debugger->Variables();
		for (const auto& v : vars)
		{
			if (cy + kRowH > y + h) break;

			std::string text = v.name + " = " + v.value;
			TextRenderer::Get().DrawTextUTF8(text, x, cy, 0.85f, 0.9f, 0.85f, 1);
			cy += kRowH;
		}
	}

	void DebugPanel::DrawContent()
	{
		uiWindow::DrawContent();

		std::string path = "Resources/Languages/" + LanguageManager::GetLanguageCode() + ".json";
		std::ifstream file(path);
		nlohmann::json j;
		file >> j;

		float x = static_cast<float>(GetX());
		float y = static_cast<float>(GetY());
		float w = static_cast<float>(GetWidth());
		float h = static_cast<float>(GetHeight());

		float topOffset = 30.0f;

		DrawToolbar(x, y + topOffset, w);

		float stateY = y + topOffset + kBtnH + 8.0f;
		float stateH = 24.0f;
		if (m_Debugger)
		{
			bool isDark = ThemeManager::IsDarkTheme();
			Color bg = isDark ? Color{ 0.10f, 0.10f, 0.12f, 1.0f } : Color{ 0.85f, 0.85f, 0.87f, 1.0f };
			Renderer2D::DrawRoundedQuad(x, stateY, w, stateH, 12.0f, bg.r, bg.g, bg.b, bg.a);

			DebugState s = m_Debugger->State();
			std::string text = "";

			std::string str_NotRunning = "● " + j.value("Not Running", "Not Running");
			std::string str_Launching = "● " + j.value("Launching...", "Launching...");
			std::string str_Running = "● " + j.value("Running", "Running");
			std::string str_Paused = "● " + j.value("Paused", "Paused");
			
			Color c;
			switch (s)
			{
			case DebugState::NotRunning:	text = str_NotRunning;		c = { 0.55f, 0.55f, 0.55f, 1.0f }; break;
			case DebugState::Launching:		text = str_Launching;		c = { 0.95f, 0.75f, 0.20f, 1.0f }; break;
			case DebugState::Running:		text = str_Running;			c = { 0.30f, 0.90f, 0.40f, 1.0f }; break;
			case DebugState::Stopped:		text = str_Paused;			c = { 0.95f, 0.40f, 0.40f, 1.0f }; break;
			}

			float textY = stateY + (stateH - TextRenderer::Get().GetTextHeight()) * 0.5f;
			TextRenderer::Get().DrawTextUTF8(text, x + 12, textY, c.r, c.g, c.b, 1.0f);
		}

		float contentY = stateY + stateH + 8.0f;
		float contentH = h - (contentY - y) - 8.0f;
		if (contentH < 20.0f) contentH = 20.0f;

		float stackW = (w - 24) * 0.45f;
		float varW = (w - 24) - stackW;

		DrawStack(x + 8, contentY, stackW, contentH);
		DrawVars(x + 8 + stackW + 8, contentY, varW, contentH);
	}

	bool DebugPanel::OnEvent(Event& e)
	{
		if (uiWindow::OnEvent(e)) return true;

		if (e.GetEventType() == EventType::MouseButtonPressed && m_Debugger)
		{
			auto& me = static_cast<MouseButtonPressedEvent&>(e);
			if (me.GetMouseButton() != 0) return false;
			float mx = me.GetMouseX();
			float my = me.GetMouseY();

			for (const auto& r : m_FrameRects)
			{
				if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h)
				{
					if (OnFrameClicked) OnFrameClicked(r.frame);
					return true;
				}
			}

			for (auto& b : m_Buttons)
			{
				if (mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h)
				{
					switch (b.id)
					{
					case 0: m_Debugger->Continue();	break;
					case 1: m_Debugger->StepOver();	break;
					case 2: m_Debugger->StepInto();	break;
					case 3: m_Debugger->StepOut();	break;
					case 4: m_Debugger->Stop();		break;
					case 5:
						TextInputDialog::Get().Open("Add Watch", "Expression", [this](const std::string& text)
							{
							if (!text.empty() && m_Debugger)
							{
								m_Debugger->AddWatch(text);
							}
							});
						break;
					}
					return true;
				}
			}
		}
		return false;
	}

}
