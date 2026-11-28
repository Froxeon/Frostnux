//#pragma once
//#include <fxpch.h>
//#include "TextRenderer.h"
//#include "Frostnux/Core/Layer.h"
//#include "uiButton.h"
//#include "DockSystem.h"
//
//namespace Frostnux {
//
//	enum class ResizeEdge : uint8_t
//	{
//		None, Left, Right, Top, Bottom,
//		TopLeft, TopRight, BottomLeft, BottomRight
//	};
//
//	class uiWindow : public Layer
//	{
//	public:
//		uiWindow(std::string name);
//		virtual ~uiWindow();
//
//		virtual void OnAttach() override;
//		virtual void OnDetach() override;
//		virtual void OnUpdate(float deltaTime) override;
//		virtual bool OnEvent(Event& event) override;
//
//		bool IsVisible() const { return m_IsVisible; }
//
//		void SetSize(float x, float y, float width, float height);
//		void AddButton(uiButton* button);
//		virtual void DrawContent();
//		std::string GetTitle() const { return m_name; }
//		void SetTitle(const std::string& title) { m_name = title; }
//
//		int GetX() const { return (int)m_RectX; }
//		int GetY() const { return (int)m_RectY; }
//		int GetWidth() const { return (int)m_RectWidth; }
//		int GetHeight() const { return (int)m_RectHeight; }
//
//		void SetDocked(bool docked) { m_IsDocked = docked; }
//		bool IsDocked() const { return m_IsDocked; }
//		void SetDockRegion(DockRegion region) { m_DockRegion = region; }
//		DockRegion GetDockRegion() const { return m_DockRegion; }
//		void SetAutoHide(bool autoHide) { m_AutoHide = autoHide; }
//		bool IsAutoHide() const { return m_AutoHide; }
//		void SetFloating(bool floating) { m_IsFloating = floating; }
//		bool IsFloating() const { return m_IsFloating; }
//
//		void StartDrag(float mouseX, float mouseY);
//		void OnDragMove(float mouseX, float mouseY);
//		void EndDrag(float mouseX, float mouseY);
//
//		virtual void RefreshText() {}
//	public:
//		std::string m_name = "uiWindow";
//		std::vector<uiButton*> m_Buttons;
//
//		float m_RectX = 100.0f;
//		float m_RectY = 150.0f;
//		float m_RectWidth = 500.0f;
//		float m_RectHeight = 700.0f;
//		float m_Color[4] = {};
//
//		float m_ResizeStartX = 0, m_ResizeStartY = 0;
//		float m_ResizeStartRectX = 0, m_ResizeStartRectY = 0;
//		float m_ResizeStartWidth = 0, m_ResizeStartHeight = 0;
//		float m_MinWidth = 10.0f, m_MinHeight = 10.0f;
//		float m_CloseButtonSize = 20.0f;
//		float m_DragStartX = 0, m_DragStartY = 0;
//		float m_WindowStartX = 0, m_WindowStartY = 0;
//		int   m_EdgeSize = 5;
//
//		bool m_IsResizing = false;
//		ResizeEdge m_ResizeEdge = ResizeEdge::None;
//		bool m_IsDragging = false;
//		bool m_IsDocked = false;
//		bool m_IsVisible = true;
//		bool m_CloseButtonHovered = false;
//		DockRegion m_DockRegion = DockRegion::None;
//		bool m_AutoHide = false;
//		bool m_IsFloating = false;
//		bool m_IsDraggingForDock = false;
//		bool m_IsPinned = false;
//	private:
//		void DrawTitle() const;
//		bool IsInResizeZone(float mx, float my) const;
//		void SetResizeCursor(bool isResizeZone);
//		ResizeEdge GetResizeEdge(float mx, float my) const;
//		void UpdateResizeCursor(ResizeEdge edge) const;
//		void DrawResizeGrip() const;
//	};
//
//}

#pragma once
#include <fxpch.h>
#include "TextRenderer.h"
#include "Frostnux/Core/Layer.h"
#include "uiButton.h"
#include "DockSystem.h"

namespace Frostnux {

	enum class ResizeEdge : uint8_t
	{
		None, Left, Right, Top, Bottom,
		TopLeft, TopRight, BottomLeft, BottomRight
	};

	class uiWindow : public Layer
	{
	public:
		uiWindow(std::string name);
		virtual ~uiWindow();

		virtual void OnAttach() override;
		virtual void OnDetach() override;
		virtual void OnUpdate(float deltaTime) override;
		virtual bool OnEvent(Event& event) override;

		bool IsVisible() const { return m_IsVisible; }

		void SetSize(float x, float y, float width, float height);
		void AddButton(uiButton* button);
		virtual void DrawContent();
		std::string GetTitle() const { return m_name; }
		void SetTitle(const std::string& title) { m_name = title; }

		int GetX() const { return (int)m_RectX; }
		int GetY() const { return (int)m_RectY; }
		int GetWidth() const { return (int)m_RectWidth; }
		int GetHeight() const { return (int)m_RectHeight; }

		void SetDocked(bool docked) { m_IsDocked = docked; }
		bool IsDocked() const { return m_IsDocked; }
		void SetDockRegion(DockRegion region) { m_DockRegion = region; }
		DockRegion GetDockRegion() const { return m_DockRegion; }
		void SetAutoHide(bool autoHide) { m_AutoHide = autoHide; }
		bool IsAutoHide() const { return m_AutoHide; }
		void SetFloating(bool floating) { m_IsFloating = floating; }
		bool IsFloating() const { return m_IsFloating; }

		void StartDrag(float mouseX, float mouseY);
		void OnDragMove(float mouseX, float mouseY);
		void EndDrag(float mouseX, float mouseY);

		void SetShowTitleBar(bool show) { m_ShowTitleBar = show; }
		bool GetShowTitleBar() const { return m_ShowTitleBar; }

		virtual void RefreshText() {}
	public:
		std::string m_name = "uiWindow";
		std::vector<uiButton*> m_Buttons;

		float m_RectX = 100.0f;
		float m_RectY = 150.0f;
		float m_RectWidth = 500.0f;
		float m_RectHeight = 700.0f;
		float m_Color[4] = {};

		float m_ResizeStartX = 0, m_ResizeStartY = 0;
		float m_ResizeStartRectX = 0, m_ResizeStartRectY = 0;
		float m_ResizeStartWidth = 0, m_ResizeStartHeight = 0;
		float m_MinWidth = 10.0f, m_MinHeight = 10.0f;
		float m_CloseButtonSize = 20.0f;
		float m_DragStartX = 0, m_DragStartY = 0;
		float m_WindowStartX = 0, m_WindowStartY = 0;
		int   m_EdgeSize = 5;

		bool m_IsResizing = false;
		ResizeEdge m_ResizeEdge = ResizeEdge::None;
		bool m_IsDragging = false;
		bool m_IsDocked = false;
		bool m_IsVisible = true;
		bool m_CloseButtonHovered = false;
		DockRegion m_DockRegion = DockRegion::None;
		bool m_AutoHide = false;
		bool m_IsFloating = false;
		bool m_IsDraggingForDock = false;
		bool m_IsPinned = false;
		bool m_ShowTitleBar = true;
	private:
		void DrawTitle() const;
		bool IsInResizeZone(float mx, float my) const;
		void SetResizeCursor(bool isResizeZone);
		ResizeEdge GetResizeEdge(float mx, float my) const;
		void UpdateResizeCursor(ResizeEdge edge) const;
		void DrawResizeGrip() const;
	};

}
