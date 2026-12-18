#pragma once
#include "uiWindow.h"
#include "Frostnux/BuildSystem/Diagnostic.h"
#include <functional>
#include <mutex>

namespace Frostnux {

	class ErrorListPanel : public uiWindow
	{
	public:
		ErrorListPanel(const std::string& name);

		virtual void OnUpdate(float deltaTime) override;
		virtual void DrawContent() override;
		virtual bool OnEvent(Event& event) override;
		virtual void RefreshText() override {}

		void AppendDiagnostics(const std::vector<Diagnostic>& diags);
		void SetDiagnostics(const std::vector<Diagnostic>& diags);
		void Clear();

		[[nodiscard]] int GetErrorCount() const;
		[[nodiscard]] int GetWarningCount() const;

		std::function<void(const Diagnostic&)> OnDiagnosticClicked;

	private:
		enum class Filter : int { All = 0, Errors = 1, Warnings = 2 };
		enum class SortKey : int { Severity = 0, File = 1, Line = 2 };

		struct Row
		{
			float	x = 0, y = 0, w = 0, h = 0;
			int		index = -1;
		};

		struct HitRect
		{
			float	x = 0, y = 0, w = 0, h = 0;
			int		id = 0;
		};

		void RebuildView();
		void MoveSelection(int delta);
		void ActivateSelection();
		void DrawFilterBar(float x, float y, float w);
		void DrawHeader(float x, float y, float w);
		void DrawRows(float x, float y, float w, float h);
		void DrawTooltip();
		void EnsureDisplayCache(float descW);
		std::string FitText(const std::string& text, float maxWidth) const;

		std::vector<Diagnostic>	m_Diagnostics;
		std::vector<Diagnostic>	m_View;
		std::vector<Row>		m_Rows;
		std::vector<HitRect>	m_FilterHits;
		std::vector<HitRect>	m_HeaderHits;

		std::vector<std::string>	m_MsgCache;
		std::vector<std::string>	m_FileCache;
		std::vector<std::string>	m_LineCache;
		float						m_CacheDescW = -1.0f;
		bool						m_CacheDirty = true;

		mutable std::mutex		m_Mutex;

		Filter	m_Filter = Filter::All;
		SortKey	m_SortKey = SortKey::Severity;
		bool	m_SortAsc = true;
		bool	m_GroupByProject = false;
		bool	m_Dirty = true;

		int		m_ErrorCount = 0;
		int		m_WarnCount = 0;

		int		m_Selected = -1;
		float	m_ScrollY = 0.0f;
		float	m_MaxScroll = 0.0f;
		float	m_ListY = 0.0f;
		float	m_ListH = 0.0f;

		int		m_HoverRow = -1;
		double	m_HoverSince = -1.0;
		float	m_MouseX = 0.0f;
		float	m_MouseY = 0.0f;

		double	m_LastClickTime = -1.0;
		int		m_LastClickRow = -1;
	};
}
