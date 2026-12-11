#pragma once
#include "uiWindow.h"
#include <vector>
#include <mutex>

namespace Frostnux {

	struct OutPos
	{
		int line = 0;
		int col = 0;
		bool operator==(const OutPos& o) const { return line == o.line && col == o.col; }
		bool operator<(const OutPos& o) const { return line != o.line ? line < o.line : col < o.col; }
	};

	class OutputPanel : public uiWindow
	{
	public:
		OutputPanel(const std::string& name);
		virtual ~OutputPanel();

		virtual void OnUpdate(float deltaTime) override;
		virtual bool OnEvent(Event& event) override;
		virtual void DrawContent() override;

		void AppendLine(const std::string& text);
		void Clear();

		void SetScrollToBottom() { m_ScrollY = -1.0f; }
	private:
		std::vector<std::string> m_Lines;
		mutable std::mutex m_Mutex;
		float m_LineHeight = 18.0f;

		float m_ScrollY = -1.0f;
		float m_ScrollX = 0.0f;
		float m_TotalHeight = 0.0f;
		float m_MaxLineWidth = 0.0f;
		bool  m_WidthDirty = false;

		OutPos m_SelAnchor;
		OutPos m_SelActive;
		bool m_IsSelecting = false;

		float m_VThumbY = 0.0f;
		float m_VThumbH = 0.0f;
		bool  m_IsDraggingV = false;
		float m_V_DragStartY = 0.0f;
		float m_V_DragStartScrollY = 0.0f;

		float m_HThumbX = 0.0f;
		float m_HThumbW = 0.0f;
		bool  m_IsDraggingH = false;
		float m_H_DragStartX = 0.0f;
		float m_H_DragStartScrollX = 0.0f;

		[[nodiscard]] OutPos GetPosAt(float x, float y) const;
		[[nodiscard]] std::string GetSelectedText() const;
	};
}
