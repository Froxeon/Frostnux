//#pragma once
//#include <cstdint>
//#include <memory>
//#include <vector>
//#include <functional>
//#include <unordered_map>
//#include <filesystem>
//#include <nlohmann/json.hpp>
//#include "Frostnux/Events/Event.h"
//#include "Frostnux/Events/MouseEvent.h"
//#include "Frostnux/Events/KeyEvent.h"
//#include "DockIndicator.h"
//
//namespace Frostnux {
//
//	class uiWindow;
//
//	enum class DockRegion : uint8_t { Left, Right, Top, Bottom, Center, None };
//	enum class DockSplitSide : uint8_t { Left, Right, Top, Bottom };
//
//	struct DockNode
//	{
//		enum class Type : uint8_t { Leaf, Split };
//		Type type = Type::Leaf;
//
//		bool  horizontal = true;
//		float ratio = 0.5f;
//		std::unique_ptr<DockNode> a;
//		std::unique_ptr<DockNode> b;
//
//		std::vector<uiWindow*> tabs;
//		int activeTab = 0;
//
//		bool reserved = false;
//		bool collapsed = false;
//
//		float tabScrollOffset = 0.0f;
//
//		float x = 0, y = 0, w = 0, h = 0;
//		float targetX = 0, targetY = 0, targetW = 0, targetH = 0;
//
//		bool IsLeaf() const { return type == Type::Leaf; }
//	};
//
//	struct DockPreview
//	{
//		enum class Kind : uint8_t { None, Merge, Split, Float };
//		Kind kind = Kind::None;
//		DockNode* targetLeaf = nullptr;
//		DockSplitSide side = DockSplitSide::Left;
//		float x = 0, y = 0, w = 0, h = 0;
//	};
//
//	class DockSystem
//	{
//	public:
//		static DockSystem& Get();
//
//		void Initialize(float x, float y, float w, float h);
//		bool IsInitialized() const { return m_Initialized; }
//
//		void SetDpiScale(float scale);
//		float GetDpiScale() const { return m_DpiScale; }
//
//		void Update(float dt);
//
//		void SetRootWindow(uiWindow* window);
//		void AddAsTab(uiWindow* target, uiWindow* newWindow);
//		void SplitWindow(uiWindow* target, uiWindow* newWindow, DockSplitSide side, float newWindowShare = 0.25f);
//		void FloatWindow(uiWindow* window);
//		void ActivateTab(uiWindow* window);
//
//		void DockWindow(uiWindow* window, DockRegion region);
//		void UndockWindow(uiWindow* window);
//
//		uiWindow* GetFocusedWindow() const { return m_FocusedWindow; }
//		void SetFocusedWindow(uiWindow* w);
//
//		void BeginDrag(uiWindow* window, float mx, float my);
//		void UpdateDrag(float mx, float my);
//		void EndDrag(uiWindow* window, float mx, float my);
//		bool IsDragging() const { return m_DraggingWindow != nullptr; }
//		uiWindow* GetDraggingWindow() const { return m_DraggingWindow; }
//
//		bool OnEvent(Event& event);
//		bool HandleSplitterEvent(Event& event);
//		bool HandleGlobalShortcut(KeyPressedEvent& e);
//
//		void DrawAreas();
//		void DrawSplitters();
//		void DrawOverlay(float mx, float my);
//		void DrawTabBarForLeaf(DockNode& leaf);
//
//		void CloseTab(DockNode* leaf, int tabIndex);
//		void PinTab(DockNode* leaf, int tabIndex, bool pin);
//		void ReorderTab(DockNode* leaf, int from, int to);
//		void ToggleMaximize(DockNode* leaf);
//		void ToggleCollapse(DockNode* leaf);
//
//		void RegisterWindow(const std::string& name, uiWindow* window);
//		void UnregisterWindow(uiWindow* window);
//		void SaveLayout(const std::filesystem::path& path) const;
//		bool LoadLayout(const std::filesystem::path& path);
//
//		void DrawIndicator(float leafCx, float leafCy, float mx, float my);
//
//		DockRegion GetPreviewRegion() const { return DockRegion::None; }
//		uiWindow* GetDockedWindow(DockRegion) const { return nullptr; }
//		const std::vector<uiWindow*>& GetFloatingWindows() const { return m_FloatingWindows; }
//
//		float GetMainX() const { return m_MainX; }
//		float GetMainY() const { return m_MainY; }
//		float GetMainW() const { return m_MainW; }
//		float GetMainH() const { return m_MainH; }
//		float GetCenterX() const { return m_CenterX; }
//		float GetCenterY() const { return m_CenterY; }
//		float GetCenterW() const { return m_CenterW; }
//		float GetCenterH() const { return m_CenterH; }
//		float GetDynamicLeftWidth() const { return 0.0f; }
//		float GetDynamicRightWidth() const { return 0.0f; }
//		float GetDynamicBottomHeight() const { return 0.0f; }
//
//		void SetLeftWidth(float) {}
//		void SetRightWidth(float) {}
//		void SetBottomHeight(float) {}
//		static void  SetDockSpacing(float s) { s_DockSpacing = s; }
//		static float GetDockSpacing() { return s_DockSpacing; }
//
//		DockNode* GetRoot() const { return m_Root.get(); }
//	private:
//		DockSystem() = default;
//
//		void RebuildLayout(bool instant = false);
//		void LayoutNode(DockNode& node, float x, float y, float w, float h);
//		DockNode* FindLeaf(uiWindow* window);
//		DockNode* FindParent(DockNode* target, DockNode* start = nullptr);
//		void CollectLeaves(DockNode* node, std::vector<DockNode*>& out);
//		uiWindow* FindWindow(DockNode* leaf) const;
//		void SyncWindowsToLeaves();
//		void DrawNode(DockNode& node);
//
//		void ComputeDragPreview(float mx, float my);
//		DockNode* HitTestLeaf(float mx, float my, float& outRelX, float& outRelY) const;
//		int HitTestSplitterRecursive(float mx, float my, DockNode* node, DockNode*& outSplit, bool& outHorizontal) const;
//		void ApplySplitterDrag(DockNode* split, bool horizontal, float mx, float my);
//
//		void SplitWindowAtLeaf(DockNode* leaf, uiWindow* newWindow, DockSplitSide side, float newWindowShare = 0.25f);
//
//		struct TabHitInfo
//		{
//			DockNode* leaf = nullptr;
//			int tabIndex = -1;
//			float tabX = 0.0f;
//			float tabW = 0.0f;
//			bool onCloseBtn = false;
//		};
//		TabHitInfo HitTestTab(float mx, float my) const;
//		DockNode* HitTestTabBarArea(float mx, float my) const;
//
//		void SortTabsByPinned(DockNode& leaf);
//		float CalcTabWidth(DockNode& leaf, int tabIndex, float shrinkScale) const;
//		float CalcTabBarTotalWidth(DockNode& leaf, float shrinkScale) const;
//		int   FindTabIndexAtX(DockNode& leaf, float localX, float shrinkScale) const;
//
//		enum class IndicatorBtn : uint8_t { None, Center, Up, Down, Left, Right };
//		IndicatorBtn HitTestIndicator(float leafCx, float leafCy, float mx, float my) const;
//		void DrawIndicator(float leafCx, float leafCy);
//
//		void DrawTabGhost(float mx, float my);
//
//		void ShowTabContextMenu(DockNode* leaf, int tabIndex, float mx, float my);
//		void ShowWindowContextMenu(uiWindow* window, float mx, float my);
//
//		uiWindow* FindWindowByName(const std::string& name) const;
//		std::string WindowName(uiWindow* window) const;
//		nlohmann::json SerializeNode(const DockNode* node) const;
//		std::unique_ptr<DockNode> DeserializeNode(const nlohmann::json& j);
//
//		static float s_DockSpacing;
//
//		float m_DpiScale = 1.0f;
//
//		std::unique_ptr<DockNode> m_Root;
//		DockIndicator m_Indicator;
//
//		std::vector<uiWindow*> m_FloatingWindows;
//		uiWindow* m_DraggingWindow = nullptr;
//		uiWindow* m_FocusedWindow = nullptr;
//		DockPreview m_DragPreview;
//
//		DockNode* m_DragSplitter = nullptr;
//		bool m_DragSplitterHorizontal = true;
//		DockNode* m_HoveredSplitterNode = nullptr;
//		bool m_HoveredSplitterHorizontal = true;
//
//		double m_LastSplitterClickTime = 0.0;
//		DockNode* m_LastSplitterClickNode = nullptr;
//
//		double m_LastClickTime = 0.0;
//		float  m_LastClickX = 0.0f;
//		float  m_LastClickY = 0.0f;
//		const void* m_LastClickTarget = nullptr;
//
//		uiWindow* m_TabDragCandidate = nullptr;
//		int   m_TabDragSourceLeafPtrTab = -1;
//		DockNode* m_TabDragSourceLeaf = nullptr;
//		int   m_TabDragSourceIndex = -1;
//		float m_TabDragStartX = 0.0f;
//		float m_TabDragStartY = 0.0f;
//		float m_TabDragCurrentX = 0.0f;
//		bool  m_IsDraggingTab = false;
//
//		DockNode* m_MaximizedLeaf = nullptr;
//
//		bool m_InstantLayout = true;
//
//		std::unordered_map<std::string, uiWindow*> m_WindowRegistry;
//		std::unordered_map<uiWindow*, std::string> m_WindowNames;
//
//		float m_MainX = 0, m_MainY = 0, m_MainW = 0, m_MainH = 0;
//		bool  m_Initialized = false;
//
//		float m_CenterX = 0, m_CenterY = 0, m_CenterW = 0, m_CenterH = 0;
//	};
//
//}
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include <functional>
#include <unordered_map>
#include <filesystem>
#include <nlohmann/json.hpp>
#include "Frostnux/Events/Event.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "DockIndicator.h"

namespace Frostnux {

	class uiWindow;

	enum class DockRegion : uint8_t { Left, Right, Top, Bottom, Center, None };
	enum class DockSplitSide : uint8_t { Left, Right, Top, Bottom };

	struct DockNode
	{
		enum class Type : uint8_t { Leaf, Split };
		Type type = Type::Leaf;

		bool  horizontal = true;
		float ratio = 0.5f;
		std::unique_ptr<DockNode> a;
		std::unique_ptr<DockNode> b;

		std::vector<uiWindow*> tabs;
		int activeTab = 0;

		bool reserved = false;
		bool collapsed = false;
		bool autoHidden = false;
		bool autoHideExpanded = false;

		float tabScrollOffset = 0.0f;

		float x = 0, y = 0, w = 0, h = 0;
		float targetX = 0, targetY = 0, targetW = 0, targetH = 0;

		bool IsLeaf() const { return type == Type::Leaf; }
	};

	struct DockPreview
	{
		enum class Kind : uint8_t { None, Merge, Split, Float };
		Kind kind = Kind::None;
		DockNode* targetLeaf = nullptr;
		DockSplitSide side = DockSplitSide::Left;
		float x = 0, y = 0, w = 0, h = 0;
	};

	class DockSystem
	{
	public:
		static DockSystem& Get();

		void Initialize(float x, float y, float w, float h);
		bool IsInitialized() const { return m_Initialized; }

		void SetDpiScale(float scale);
		float GetDpiScale() const { return m_DpiScale; }

		void Update(float dt);

		void SetRootWindow(uiWindow* window);
		void AddAsTab(uiWindow* target, uiWindow* newWindow);
		void SplitWindow(uiWindow* target, uiWindow* newWindow, DockSplitSide side, float newWindowShare = 0.25f);
		void FloatWindow(uiWindow* window);
		void ActivateTab(uiWindow* window);

		void DockWindow(uiWindow* window, DockRegion region);
		void UndockWindow(uiWindow* window);

		uiWindow* GetFocusedWindow() const { return m_FocusedWindow; }
		void SetFocusedWindow(uiWindow* w);

		void BeginDrag(uiWindow* window, float mx, float my);
		void UpdateDrag(float mx, float my);
		void EndDrag(uiWindow* window, float mx, float my);
		void CancelDrag();
		bool IsDragging() const { return m_DraggingWindow != nullptr; }
		uiWindow* GetDraggingWindow() const { return m_DraggingWindow; }

		bool OnEvent(Event& event);
		bool HandleSplitterEvent(Event& event);
		bool HandleGlobalShortcut(KeyPressedEvent& e);

		void DrawAreas();
		void DrawSplitters();
		void DrawOverlay(float mx, float my);
		void DrawTabBarForLeaf(DockNode& leaf);

		void CloseTab(DockNode* leaf, int tabIndex);
		void PinTab(DockNode* leaf, int tabIndex, bool pin);
		void ReorderTab(DockNode* leaf, int from, int to);
		void ToggleMaximize(DockNode* leaf);
		void ToggleCollapse(DockNode* leaf);
		void ToggleAutoHide(DockNode* leaf);

		void RegisterWindow(const std::string& name, uiWindow* window);
		void UnregisterWindow(uiWindow* window);
		void SaveLayout(const std::filesystem::path& path) const;
		bool LoadLayout(const std::filesystem::path& path);

		void DrawIndicator(float leafCx, float leafCy, float mx, float my);

		DockRegion GetPreviewRegion() const { return DockRegion::None; }
		uiWindow* GetDockedWindow(DockRegion) const { return nullptr; }
		const std::vector<uiWindow*>& GetFloatingWindows() const { return m_FloatingWindows; }

		float GetMainX() const { return m_MainX; }
		float GetMainY() const { return m_MainY; }
		float GetMainW() const { return m_MainW; }
		float GetMainH() const { return m_MainH; }
		float GetCenterX() const { return m_CenterX; }
		float GetCenterY() const { return m_CenterY; }
		float GetCenterW() const { return m_CenterW; }
		float GetCenterH() const { return m_CenterH; }
		float GetDynamicLeftWidth() const { return 0.0f; }
		float GetDynamicRightWidth() const { return 0.0f; }
		float GetDynamicBottomHeight() const { return 0.0f; }

		void SetLeftWidth(float) {}
		void SetRightWidth(float) {}
		void SetBottomHeight(float) {}
		static void  SetDockSpacing(float s) { s_DockSpacing = s; }
		static float GetDockSpacing() { return s_DockSpacing; }

		DockNode* GetRoot() const { return m_Root.get(); }
	private:
		DockSystem() = default;

		void RebuildLayout(bool instant = false);
		void LayoutNode(DockNode& node, float x, float y, float w, float h);
		DockNode* FindLeaf(uiWindow* window);
		DockNode* FindParent(DockNode* target, DockNode* start = nullptr);
		void CollectLeaves(DockNode* node, std::vector<DockNode*>& out);
		uiWindow* FindWindow(DockNode* leaf) const;
		void SyncWindowsToLeaves();
		void DrawNode(DockNode& node);

		void ComputeDragPreview(float mx, float my);
		DockNode* HitTestLeaf(float mx, float my, float& outRelX, float& outRelY) const;
		int HitTestSplitterRecursive(float mx, float my, DockNode* node, DockNode*& outSplit, bool& outHorizontal) const;
		void ApplySplitterDrag(DockNode* split, bool horizontal, float mx, float my);

		void SplitWindowAtLeaf(DockNode* leaf, uiWindow* newWindow, DockSplitSide side, float newWindowShare = 0.25f);

		struct TabHitInfo
		{
			DockNode* leaf = nullptr;
			int tabIndex = -1;
			float tabX = 0.0f;
			float tabW = 0.0f;
			bool onCloseBtn = false;
		};
		TabHitInfo HitTestTab(float mx, float my) const;
		DockNode* HitTestTabBarArea(float mx, float my) const;

		void SortTabsByPinned(DockNode& leaf);
		float CalcTabWidth(DockNode& leaf, int tabIndex, float shrinkScale) const;
		float CalcTabBarTotalWidth(DockNode& leaf, float shrinkScale) const;
		int   FindTabIndexAtX(DockNode& leaf, float localX, float shrinkScale) const;

		enum class IndicatorBtn : uint8_t { None, Center, Up, Down, Left, Right };
		IndicatorBtn HitTestIndicator(float leafCx, float leafCy, float mx, float my) const;
		void DrawIndicator(float leafCx, float leafCy);

		void DrawTabGhost(float mx, float my);

		void ShowTabContextMenu(DockNode* leaf, int tabIndex, float mx, float my);
		void ShowWindowContextMenu(uiWindow* window, float mx, float my);

		uiWindow* FindWindowByName(const std::string& name) const;
		std::string WindowName(uiWindow* window) const;
		nlohmann::json SerializeNode(const DockNode* node) const;
		std::unique_ptr<DockNode> DeserializeNode(const nlohmann::json& j);

		void CycleFocusedPanel(int dir);

		static float s_DockSpacing;

		float m_DpiScale = 1.0f;

		std::unique_ptr<DockNode> m_Root;
		DockIndicator m_Indicator;

		std::vector<uiWindow*> m_FloatingWindows;
		uiWindow* m_DraggingWindow = nullptr;
		uiWindow* m_FocusedWindow = nullptr;
		DockPreview m_DragPreview;

		DockNode* m_DragSplitter = nullptr;
		bool m_DragSplitterHorizontal = true;
		DockNode* m_HoveredSplitterNode = nullptr;
		bool m_HoveredSplitterHorizontal = true;

		double m_LastSplitterClickTime = 0.0;
		DockNode* m_LastSplitterClickNode = nullptr;

		double m_LastClickTime = 0.0;
		float  m_LastClickX = 0.0f;
		float  m_LastClickY = 0.0f;
		const void* m_LastClickTarget = nullptr;

		uiWindow* m_TabDragCandidate = nullptr;
		DockNode* m_TabDragSourceLeaf = nullptr;
		int   m_TabDragSourceIndex = -1;
		float m_TabDragStartX = 0.0f;
		float m_TabDragStartY = 0.0f;
		float m_TabDragCurrentX = 0.0f;
		float m_TabDragCurrentY = 0.0f;
		bool  m_IsDraggingTab = false;

		DockNode* m_MaximizedLeaf = nullptr;

		bool m_InstantLayout = true;

		std::unordered_map<std::string, uiWindow*> m_WindowRegistry;
		std::unordered_map<uiWindow*, std::string> m_WindowNames;

		float m_MainX = 0, m_MainY = 0, m_MainW = 0, m_MainH = 0;
		bool  m_Initialized = false;

		float m_CenterX = 0, m_CenterY = 0, m_CenterW = 0, m_CenterH = 0;

		float m_LastMouseX = 0.0f;
		float m_LastMouseY = 0.0f;

		bool m_HoveredDropArrow = false;
		DockNode* m_HoveredDropArrowLeaf = nullptr;
	};

}
