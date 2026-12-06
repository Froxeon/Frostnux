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
		void Clear();

		std::function<void(const Diagnostic&)> OnDiagnosticClicked;

	private:
		struct RowHit
		{
			float		x, y, w, h;
			Diagnostic	diag;
		};

		std::vector<Diagnostic>	m_Diagnostics;
		std::vector<RowHit>		m_Rows;
		mutable std::mutex		m_Mutex;
		float					m_ScrollY = 0.0f;
	};

}