#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "DockSystem.h"
#include "uiWindow.h"
#include "TextRenderer.h"
#include "MouseCircle.h"
#include "PopupMenu.h"
#include "DockSystemInternal.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "../CodeEditor/CodeEditor.h"
#include <GLFW/glfw3.h>
#include <cmath>

namespace Frostnux {

	using namespace dockdetail;

	DockSystem::IndicatorBtn DockSystem::HitTestIndicator(float leafCx, float leafCy, float mx, float my) const
	{
		const float s = kIndicatorBtnSize * m_DpiScale;
		const float g = kIndicatorBtnGap * m_DpiScale;
		const float half = s * 0.5f;

		auto hit = [&](float cx, float cy) -> bool
			{
				return mx >= cx - half && mx <= cx + half && my >= cy - half && my <= cy + half;
			};

		if (hit(leafCx, leafCy)) return IndicatorBtn::Center;
		if (hit(leafCx, leafCy - s - g)) return IndicatorBtn::Up;
		if (hit(leafCx, leafCy + s + g)) return IndicatorBtn::Down;
		if (hit(leafCx - s - g, leafCy)) return IndicatorBtn::Left;
		if (hit(leafCx + s + g, leafCy)) return IndicatorBtn::Right;
		return IndicatorBtn::None;
	}

	DockNode* DockSystem::HitTestLeaf(float mx, float my, float& outRelX, float& outRelY) const
	{
		DockNode* found = nullptr;
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n || found) return;
				if (n->IsLeaf())
				{
					if (n->targetW <= 0 || n->targetH <= 0) return;
					if (n->autoHidden) return;
					if (mx >= n->targetX && mx <= n->targetX + n->targetW &&
						my >= n->targetY && my <= n->targetY + n->targetH)
					{
						found = n;
						outRelX = (n->targetW > 0) ? (mx - n->targetX) / n->targetW : 0.5f;
						outRelY = (n->targetH > 0) ? (my - n->targetY) / n->targetH : 0.5f;
					}
					return;
				}
				rec(n->a.get());
				rec(n->b.get());
			};
		if (m_Root) rec(m_Root.get());
		return found;
	}

	DockSystem::TabHitInfo DockSystem::HitTestTab(float mx, float my) const
	{
		TabHitInfo info;
		if (!m_Root) return info;
		const float s = m_DpiScale;
		const float tabBarH = kTabBarH * s;
		const float dropW = kDropArrowW * s;

		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n || info.leaf) return;
				if (n->IsLeaf())
				{
					if (n->tabs.size() < 2 || n->collapsed || n->autoHidden) return;
					if (n->w <= 0 || n->h <= 0) return;
					if (my < n->y || my > n->y + tabBarH) return;
					if (mx < n->x || mx > n->x + n->w) return;

					float totalW = CalcTabBarTotalWidth(*n, 1.0f);
					float shrink = 1.0f;
					if (totalW > n->w) { totalW = CalcTabBarTotalWidth(*n, 0.9f); shrink = 0.9f; }
					if (totalW > n->w) { totalW = CalcTabBarTotalWidth(*n, 0.7f); shrink = 0.7f; }

					const float availableW = n->w - dropW - 4.0f * s;
					const bool needScroll = (totalW > availableW);
					const float arrowW = 20.0f * s;
					const float contentLeft = n->x + (needScroll ? arrowW : 0.0f);
					const float contentRight = n->x + n->w - dropW;

					if (mx < contentLeft || mx > contentRight) return;

					const float localX = mx - contentLeft + n->tabScrollOffset;
					int idx = FindTabIndexAtX(*n, localX, shrink);
					if (idx >= 0)
					{
						info.leaf = n;
						info.tabIndex = idx;
						const float tabW = CalcTabWidth(*n, idx, shrink);
						float tabLeftLocal = 0;
						for (int i = 0; i < idx; ++i) tabLeftLocal += CalcTabWidth(*n, i, shrink);
						info.tabX = contentLeft - n->tabScrollOffset + tabLeftLocal;
						info.tabW = tabW;

						if (!n->tabs[idx]->m_IsPinned)
						{
							const float tabCloseSize = kTabCloseSize * s;
							const float closeX = info.tabX + tabW - tabCloseSize - 6.0f * s;
							const float closeY = n->y + (tabBarH - tabCloseSize) * 0.5f;
							info.onCloseBtn = (mx >= closeX && mx <= closeX + tabCloseSize && my >= closeY && my <= closeY + tabCloseSize);
						}
					}
					return;
				}
				rec(n->a.get()); rec(n->b.get());
			};
		rec(m_Root.get());
		return info;
	}

	DockNode* DockSystem::HitTestTabBarArea(float mx, float my) const
	{
		if (!m_Root) return nullptr;
		const float tabBarH = kTabBarH * m_DpiScale;
		DockNode* found = nullptr;
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n || found) return;
				if (n->IsLeaf())
				{
					if (n->tabs.size() < 2 || n->collapsed || n->autoHidden) return;
					if (n->w <= 0 || n->h <= 0) return;
					if (my >= n->y && my <= n->y + tabBarH && mx >= n->x && mx <= n->x + n->w)
						found = n;
					return;
				}
				rec(n->a.get()); rec(n->b.get());
			};
		rec(m_Root.get());
		return found;
	}

	int DockSystem::HitTestSplitterRecursive(float mx, float my, DockNode* node, DockNode*& outSplit, bool& outHorizontal) const
	{
		if (!node || node->IsLeaf()) return 0;

		const float spacing = s_DockSpacing;
		const float hitW = kSplitterHitW * m_DpiScale;

		if (node->horizontal)
		{
			const float sx = node->a->x + node->a->w + spacing * 0.5f;
			if (mx >= sx - hitW && mx <= sx + hitW && my >= node->y && my <= node->y + node->h)
			{
				outSplit = node; outHorizontal = true; return 1;
			}
		}
		else
		{
			const float sy = node->a->y + node->a->h + spacing * 0.5f;
			if (my >= sy - hitW && my <= sy + hitW && mx >= node->x && mx <= node->x + node->w)
			{
				outSplit = node; outHorizontal = false; return 1;
			}
		}

		if (HitTestSplitterRecursive(mx, my, node->a.get(), outSplit, outHorizontal)) return 1;
		return HitTestSplitterRecursive(mx, my, node->b.get(), outSplit, outHorizontal);
	}

	void DockSystem::ApplySplitterDrag(DockNode* split, bool horizontal, float mx, float my)
	{
		if (!split) return;
		const float spacing = s_DockSpacing;

		if (horizontal)
		{
			const float usable = std::max(1.0f, split->w - spacing);
			const float minRatio = (kSplitterMinPx * m_DpiScale) / usable;
			const float maxRatio = 1.0f - minRatio;
			float r = std::clamp((mx - split->x) / usable, minRatio, maxRatio);

			constexpr float snapThreshold = 0.02f;
			for (float target : { 0.25f, 0.5f, 0.75f })
			{
				if (std::abs(r - target) < snapThreshold) { r = target; break; }
			}
			split->ratio = r;
		}
		else
		{
			const float usable = std::max(1.0f, split->h - spacing);
			const float minRatio = (kSplitterMinPx * m_DpiScale) / usable;
			const float maxRatio = 1.0f - minRatio;
			float r = std::clamp((my - split->y) / usable, minRatio, maxRatio);

			constexpr float snapThreshold = 0.02f;
			for (float target : { 0.25f, 0.5f, 0.75f })
			{
				if (std::abs(r - target) < snapThreshold) { r = target; break; }
			}
			split->ratio = r;
		}
		RebuildLayout(true);
	}

	void DockSystem::ComputeDragPreview(float mx, float my)
	{
		m_DragPreview = {};

		const bool insideMain = (mx >= m_MainX && mx <= m_MainX + m_MainW && my >= m_MainY && my <= m_MainY + m_MainH);
		if (!insideMain) return;

		float rx = 0, ry = 0;
		DockNode* leaf = HitTestLeaf(mx, my, rx, ry);
		if (!leaf) return;

		if (m_DraggingWindow)
		{
			for (auto* w : leaf->tabs)
			{
				if (w == m_DraggingWindow) return;
			}
		}

		DockPreview::Kind kind = DockPreview::Kind::None;
		DockSplitSide side = DockSplitSide::Left;

		const float cx = leaf->targetX + leaf->targetW * 0.5f;
		const float cy = leaf->targetY + leaf->targetH * 0.5f;
		const float indicatorHalf = (kIndicatorTotalSize * m_DpiScale) * 0.6f;
		const bool inIndicatorZone = std::abs(mx - cx) < indicatorHalf && std::abs(my - cy) < indicatorHalf;

		if (inIndicatorZone && leaf->targetW > 100 && leaf->targetH > 100)
		{
			IndicatorBtn btn = HitTestIndicator(cx, cy, mx, my);
			switch (btn)
			{
			case IndicatorBtn::Center:	kind = DockPreview::Kind::Merge; break;
			case IndicatorBtn::Up:		kind = DockPreview::Kind::Split; side = DockSplitSide::Top; break;
			case IndicatorBtn::Down:	kind = DockPreview::Kind::Split; side = DockSplitSide::Bottom; break;
			case IndicatorBtn::Left:	kind = DockPreview::Kind::Split; side = DockSplitSide::Left; break;
			case IndicatorBtn::Right:	kind = DockPreview::Kind::Split; side = DockSplitSide::Right; break;
			default:					kind = DockPreview::Kind::None; break;
			}
		}

		m_DragPreview.targetLeaf = leaf;
		m_DragPreview.side = side;
		m_DragPreview.kind = kind;

		if (kind == DockPreview::Kind::None) return;

		if (kind == DockPreview::Kind::Merge)
		{
			m_DragPreview.x = leaf->targetX;
			m_DragPreview.y = leaf->targetY;
			m_DragPreview.w = leaf->targetW;
			m_DragPreview.h = leaf->targetH;
		}
		else
		{
			constexpr float kSplitRatio = 0.5f;
			const float halfW = leaf->targetW * kSplitRatio;
			const float halfH = leaf->targetH * kSplitRatio;

			switch (side)
			{
			case DockSplitSide::Left:
				m_DragPreview.x = leaf->targetX;
				m_DragPreview.y = leaf->targetY;
				m_DragPreview.w = halfW;
				m_DragPreview.h = leaf->targetH;
				break;

			case DockSplitSide::Right:
				m_DragPreview.x = leaf->targetX + halfW;
				m_DragPreview.y = leaf->targetY;
				m_DragPreview.w = halfW;
				m_DragPreview.h = leaf->targetH;
				break;

			case DockSplitSide::Top:
				m_DragPreview.x = leaf->targetX;
				m_DragPreview.y = leaf->targetY;
				m_DragPreview.w = leaf->targetW;
				m_DragPreview.h = halfH;
				break;

			case DockSplitSide::Bottom:
				m_DragPreview.x = leaf->targetX;
				m_DragPreview.y = leaf->targetY + halfH;
				m_DragPreview.w = leaf->targetW;
				m_DragPreview.h = halfH;
				break;

			default:
				break;
			}
		}
	}

	void DockSystem::BeginDrag(uiWindow* window, float mx, float my)
	{
		if (!window) return;
		m_DraggingWindow = window;
		if (window->IsDocked()) FloatWindow(window);
		else
		{
			auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
			if (it != m_FloatingWindows.end())
			{
				m_FloatingWindows.erase(it);
				m_FloatingWindows.push_back(window);
			}
		}
		ComputeDragPreview(mx, my);
	}

	void DockSystem::EndDrag(uiWindow* window, float mx, float my)
	{
		if (!window || m_DraggingWindow != window) return;

		ComputeDragPreview(mx, my);
		const DockPreview preview = m_DragPreview;
		m_DragPreview = {};
		m_DraggingWindow = nullptr;
		m_IsDraggingTab = false;
		m_TabDragCandidate = nullptr;

		if (preview.kind == DockPreview::Kind::Merge && preview.targetLeaf)
		{
			uiWindow* target = FindWindow(preview.targetLeaf);
			if (target) AddAsTab(target, window);
			else RebuildLayout();
		}
		else if (preview.kind == DockPreview::Kind::Split && preview.targetLeaf)
		{
			if (preview.targetLeaf->reserved)
				SplitWindowAtLeaf(preview.targetLeaf, window, preview.side, 0.25f);
			else
			{
				uiWindow* target = FindWindow(preview.targetLeaf);
				if (target) SplitWindow(target, window, preview.side, 0.25f);
				else RebuildLayout();
			}
		}
		else RebuildLayout();
	}

	void DockSystem::CancelDrag()
	{
		if (!m_DraggingWindow)
		{
			if (m_IsDraggingTab)
			{
				m_TabDragCandidate = nullptr;
				m_TabDragSourceLeaf = nullptr;
				m_TabDragSourceIndex = -1;
				m_IsDraggingTab = false;
			}
			return;
		}

		uiWindow* w = m_DraggingWindow;
		w->m_IsDraggingForDock = false;
		m_DraggingWindow = nullptr;
		m_DragPreview = {};
		m_IsDraggingTab = false;
		m_TabDragCandidate = nullptr;
		RebuildLayout();
	}

	void DockSystem::UpdateDrag(float mx, float my)
	{
		if (!m_DraggingWindow) return;
		ComputeDragPreview(mx, my);
	}

	void DockSystem::SetFocusedWindow(uiWindow* w)
	{
		if (m_FocusedWindow == w) return;
		m_FocusedWindow = w;
		if (w && w->IsFloating())
		{
			auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), w);
			if (it != m_FloatingWindows.end())
			{
				m_FloatingWindows.erase(it);
				m_FloatingWindows.push_back(w);
			}
		}
	}

	void DockSystem::CycleFocusedPanel(int dir)
	{
		if (!m_Root) return;

		std::vector<DockNode*> leaves;
		CollectLeaves(m_Root.get(), leaves);

		std::vector<uiWindow*> valid;
		for (auto* l : leaves)
		{
			if (l->reserved || l->autoHidden || l->collapsed) continue;
			if (l->tabs.empty()) continue;
			uiWindow* w = FindWindow(l);
			if (w && w->IsVisible()) valid.push_back(w);
		}

		if (valid.empty()) return;

		int currentIdx = -1;
		for (int i = 0; i < (int)valid.size(); ++i)
			if (valid[i] == m_FocusedWindow) { currentIdx = i; break; }

		int nextIdx;
		if (currentIdx < 0) nextIdx = 0;
		else nextIdx = ((currentIdx + dir) % (int)valid.size() + (int)valid.size()) % (int)valid.size();

		SetFocusedWindow(valid[nextIdx]);
	}

	bool DockSystem::HandleGlobalShortcut(KeyPressedEvent& e)
	{
		const int key = e.GetKeyCode();
		const int mods = e.GetMods();
		const bool ctrl = (mods & FX_KEY_CONTROL) != 0;
		const bool shift = (mods & FX_KEY_SHIFT) != 0;

		if (!ctrl) return false;

		if (key == FX_KEY_F6)
		{
			CycleFocusedPanel(shift ? -1 : 1);
			return true;
		}

		if (key == FX_KEY_W && !shift)
		{
			if (m_FocusedWindow)
			{
				DockNode* leaf = FindLeaf(m_FocusedWindow);
				if (leaf && leaf->tabs.size() > 1)
				{
					CloseTab(leaf, leaf->activeTab);
					return true;
				}
			}
			return false;
		}

		if (key == FX_KEY_TAB)
		{
			if (m_FocusedWindow)
			{
				DockNode* leaf = FindLeaf(m_FocusedWindow);
				if (leaf && leaf->tabs.size() > 1)
				{
					int n = (int)leaf->tabs.size();
					leaf->activeTab = (leaf->activeTab + (shift ? -1 : 1) + n) % n;
					RebuildLayout();
					return true;
				}
			}
			return false;
		}

		if (key == FX_KEY_B)
		{
			uiWindow* se = FindWindowByName("Solution Explorer");
			if (se)
			{
				DockNode* leaf = FindLeaf(se);
				if (leaf) { ToggleCollapse(leaf); return true; }
			}
			return false;
		}

		return false;
	}

}
