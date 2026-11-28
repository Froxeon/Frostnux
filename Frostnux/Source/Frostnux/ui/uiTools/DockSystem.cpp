//#include <fxpch.h>
//#include "DockSystem.h"
//#include "uiWindow.h"
//#include "TextRenderer.h"
//#include "MouseCircle.h"
//#include "PopupMenu.h"
//#include "Frostnux/Core/Application.h"
//#include "Frostnux/Renderer/Renderer2D.h"
//#include "Frostnux/Events/MouseEvent.h"
//#include "Frostnux/Events/KeyEvent.h"
//#include "../CodeEditor/CodeEditor.h"
//#include <GLFW/glfw3.h>
//
//namespace Frostnux {
//
//	float DockSystem::s_DockSpacing = 7.0f;
//
//	namespace {
//		constexpr float kTabBarH = 30.0f;
//		constexpr float kTabPadX = 12.0f;
//		constexpr float kTabMinPadX = 4.0f;
//		constexpr float kTabCloseSize = 14.0f;
//		constexpr float kEdgeThreshold = 0.22f;
//		constexpr float kSplitterHitW = 6.0f;
//		constexpr double kDoubleClickTime = 0.35;
//		constexpr float kDoubleClickDistSq = 100.0f;
//		constexpr float kTabDragThresholdSq = 25.0f;
//		constexpr float kTabReorderMaxDist = 60.0f;
//		constexpr float kSplitterMinPx = 120.0f;
//		constexpr float kCollapsedSize = 30.0f;
//		constexpr float kIndicatorBtnSize = 40.0f;
//		constexpr float kIndicatorBtnGap = 4.0f;
//		constexpr float kIndicatorTotalSize = kIndicatorBtnSize * 3 + kIndicatorBtnGap * 2;
//	}
//
//	DockSystem& DockSystem::Get()
//	{
//		static DockSystem instance;
//		return instance;
//	}
//
//	void DockSystem::SetDpiScale(float scale)
//	{
//		if (scale <= 0.0f) scale = 1.0f;
//		if (m_DpiScale == scale) return;
//		m_DpiScale = scale;
//		if (m_Initialized) RebuildLayout(true);
//	}
//
//	void DockSystem::Initialize(float x, float y, float w, float h)
//	{
//		m_MainX = x; m_MainY = y; m_MainW = w; m_MainH = h;
//		m_Initialized = true;
//		RebuildLayout(true);
//	}
//
//	void DockSystem::Update(float dt)
//	{
//		if (!m_Root) return;
//
//		const float k = std::min(1.0f, dt * 15.0f);
//		if (k < 0.99f)
//		{
//			std::function<void(DockNode*)> rec = [&](DockNode* n)
//				{
//					if (!n) return;
//					n->x += (n->targetX - n->x) * k;
//					n->y += (n->targetY - n->y) * k;
//					n->w += (n->targetW - n->w) * k;
//					n->h += (n->targetH - n->h) * k;
//					if (n->IsLeaf()) return;
//					rec(n->a.get()); rec(n->b.get());
//				};
//			rec(m_Root.get());
//		}
//		else
//		{
//			std::function<void(DockNode*)> snap = [&](DockNode* n)
//				{
//					if (!n) return;
//					n->x = n->targetX; n->y = n->targetY;
//					n->w = n->targetW; n->h = n->targetH;
//					if (n->IsLeaf()) return;
//					snap(n->a.get()); snap(n->b.get());
//				};
//			snap(m_Root.get());
//		}
//		SyncWindowsToLeaves();
//	}
//
//	void DockSystem::SetRootWindow(uiWindow* window)
//	{
//		m_Root = std::make_unique<DockNode>();
//		m_Root->type = DockNode::Type::Leaf;
//		m_Root->reserved = false;
//		if (window) m_Root->tabs.push_back(window);
//		RebuildLayout(true);
//	}
//
//	void DockSystem::AddAsTab(uiWindow* target, uiWindow* newWindow)
//	{
//		if (!newWindow) return;
//		DockNode* leaf = FindLeaf(target);
//		if (!leaf) return;
//
//		DockNode* oldLeaf = FindLeaf(newWindow);
//		if (oldLeaf && oldLeaf != leaf)
//		{
//			auto it = std::find(oldLeaf->tabs.begin(), oldLeaf->tabs.end(), newWindow);
//			if (it != oldLeaf->tabs.end()) oldLeaf->tabs.erase(it);
//			if (oldLeaf->activeTab >= (int)oldLeaf->tabs.size())
//				oldLeaf->activeTab = std::max(0, (int)oldLeaf->tabs.size() - 1);
//			if (oldLeaf->tabs.empty()) FloatWindow(nullptr);
//		}
//
//		if (std::find(leaf->tabs.begin(), leaf->tabs.end(), newWindow) == leaf->tabs.end())
//		{
//			leaf->tabs.push_back(newWindow);
//			leaf->activeTab = (int)leaf->tabs.size() - 1;
//			SortTabsByPinned(*leaf);
//		}
//
//		newWindow->SetDocked(true);
//		newWindow->SetFloating(false);
//		auto fit = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), newWindow);
//		if (fit != m_FloatingWindows.end()) m_FloatingWindows.erase(fit);
//
//		RebuildLayout();
//	}
//
//	void DockSystem::SplitWindow(uiWindow* target, uiWindow* newWindow, DockSplitSide side, float newWindowShare)
//	{
//		DockNode* leaf = FindLeaf(target);
//		if (!leaf) { SetRootWindow(newWindow); return; }
//		SplitWindowAtLeaf(leaf, newWindow, side, newWindowShare);
//	}
//
//	void DockSystem::SplitWindowAtLeaf(DockNode* leaf, uiWindow* newWindow, DockSplitSide side, float newWindowShare)
//	{
//		if (!leaf || !newWindow) return;
//
//		DockNode* oldLeaf = FindLeaf(newWindow);
//		if (oldLeaf && oldLeaf != leaf)
//		{
//			auto it = std::find(oldLeaf->tabs.begin(), oldLeaf->tabs.end(), newWindow);
//			if (it != oldLeaf->tabs.end()) oldLeaf->tabs.erase(it);
//			if (oldLeaf->activeTab >= (int)oldLeaf->tabs.size())
//				oldLeaf->activeTab = std::max(0, (int)oldLeaf->tabs.size() - 1);
//		}
//
//		auto newSplit = std::make_unique<DockNode>();
//		newSplit->type = DockNode::Type::Split;
//		newSplit->horizontal = (side == DockSplitSide::Left || side == DockSplitSide::Right);
//
//		const bool newFirst = (side == DockSplitSide::Left || side == DockSplitSide::Top);
//		newWindowShare = std::clamp(newWindowShare, 0.05f, 0.95f);
//		newSplit->ratio = newFirst ? newWindowShare : (1.0f - newWindowShare);
//
//		auto newLeaf = std::make_unique<DockNode>();
//		newLeaf->type = DockNode::Type::Leaf;
//		newLeaf->tabs.push_back(newWindow);
//
//		auto keepLeaf = std::make_unique<DockNode>();
//		keepLeaf->type = DockNode::Type::Leaf;
//		keepLeaf->tabs = leaf->tabs;
//		keepLeaf->activeTab = leaf->activeTab;
//		keepLeaf->reserved = leaf->reserved;
//
//		if (newFirst)
//		{
//			newSplit->a = std::move(newLeaf);
//			newSplit->b = std::move(keepLeaf);
//		}
//		else
//		{
//			newSplit->a = std::move(keepLeaf);
//			newSplit->b = std::move(newLeaf);
//		}
//
//		DockNode* parent = FindParent(leaf);
//		if (parent == nullptr)
//			m_Root = std::move(newSplit);
//		else
//		{
//			if (parent->a.get() == leaf)	parent->a = std::move(newSplit);
//			else							parent->b = std::move(newSplit);
//		}
//
//		newWindow->SetDocked(true);
//		newWindow->SetFloating(false);
//
//		RebuildLayout();
//	}
//
//	void DockSystem::FloatWindow(uiWindow* window)
//	{
//		if (window)
//		{
//			DockNode* leaf = FindLeaf(window);
//			if (leaf)
//			{
//				auto it = std::find(leaf->tabs.begin(), leaf->tabs.end(), window);
//				if (it != leaf->tabs.end()) leaf->tabs.erase(it);
//				if (leaf->activeTab >= (int)leaf->tabs.size())
//					leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
//
//				if (std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window) == m_FloatingWindows.end())
//					m_FloatingWindows.push_back(window);
//
//				window->SetDocked(false);
//				window->SetFloating(true);
//			}
//		}
//
//		std::function<void(DockNode*)> pruneEmpty = [&](DockNode* n)
//			{
//				if (!n || n->IsLeaf()) return;
//				pruneEmpty(n->a.get());
//				pruneEmpty(n->b.get());
//
//				auto isDeadLeaf = [](DockNode* leaf)
//					{
//						return leaf && leaf->IsLeaf() && leaf->tabs.empty() && !leaf->reserved;
//					};
//
//				if (isDeadLeaf(n->a.get()) && n->b)
//				{
//					auto keep = std::move(n->b);
//					n->type = keep->type;
//					n->horizontal = keep->horizontal;
//					n->ratio = keep->ratio;
//					n->tabs = std::move(keep->tabs);
//					n->activeTab = keep->activeTab;
//					n->reserved = keep->reserved;
//					n->collapsed = keep->collapsed;
//					n->a = std::move(keep->a);
//					n->b = std::move(keep->b);
//				}
//				else if (isDeadLeaf(n->b.get()) && n->a)
//				{
//					auto keep = std::move(n->a);
//					n->type = keep->type;
//					n->horizontal = keep->horizontal;
//					n->ratio = keep->ratio;
//					n->tabs = std::move(keep->tabs);
//					n->activeTab = keep->activeTab;
//					n->reserved = keep->reserved;
//					n->collapsed = keep->collapsed;
//					n->a = std::move(keep->a);
//					n->b = std::move(keep->b);
//				}
//			};
//		if (m_Root && !m_Root->IsLeaf()) pruneEmpty(m_Root.get());
//
//		RebuildLayout();
//	}
//
//	void DockSystem::ActivateTab(uiWindow* window)
//	{
//		DockNode* leaf = FindLeaf(window);
//		if (!leaf) return;
//		for (int i = 0; i < (int)leaf->tabs.size(); ++i)
//			if (leaf->tabs[i] == window) { leaf->activeTab = i; break; }
//		RebuildLayout();
//	}
//
//	void DockSystem::DockWindow(uiWindow* window, DockRegion region)
//	{
//		if (!window) return;
//
//		if (!m_Root)
//		{
//			auto centerLeaf = std::make_unique<DockNode>();
//			centerLeaf->type = DockNode::Type::Leaf;
//			centerLeaf->reserved = true;
//			m_Root = std::move(centerLeaf);
//		}
//
//		DockNode* reference = nullptr;
//		{
//			std::vector<DockNode*> leaves;
//			CollectLeaves(m_Root.get(), leaves);
//			for (auto* l : leaves)
//				if (l->reserved) { reference = l; break; }
//			if (!reference)
//				for (auto* l : leaves)
//					if (!l->tabs.empty()) { reference = l; break; }
//			if (!reference && !leaves.empty()) reference = leaves[0];
//		}
//		if (!reference) return;
//
//		switch (region)
//		{
//		case DockRegion::Center:
//			if (reference->reserved)
//			{
//				reference->reserved = false;
//				reference->tabs.push_back(window);
//				reference->activeTab = 0;
//			}
//			else
//			{
//				reference->tabs.push_back(window);
//				reference->activeTab = (int)reference->tabs.size() - 1;
//			}
//			window->SetDocked(true);
//			window->SetFloating(false);
//			break;
//
//		case DockRegion::Left:
//			SplitWindowAtLeaf(reference, window, DockSplitSide::Left, 0.20f);
//			break;
//		case DockRegion::Right:
//			SplitWindowAtLeaf(reference, window, DockSplitSide::Right, 0.20f);
//			break;
//		case DockRegion::Bottom:
//			SplitWindowAtLeaf(reference, window, DockSplitSide::Bottom, 0.28f);
//			break;
//		case DockRegion::Top:
//			SplitWindowAtLeaf(reference, window, DockSplitSide::Top, 0.25f);
//			break;
//		default:
//			return;
//		}
//		auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
//		if (it != m_FloatingWindows.end()) m_FloatingWindows.erase(it);
//
//		RebuildLayout();
//	}
//
//	void DockSystem::UndockWindow(uiWindow* window)
//	{
//		FloatWindow(window);
//	}
//
//	DockNode* DockSystem::FindLeaf(uiWindow* window)
//	{
//		if (!m_Root) return nullptr;
//		std::function<DockNode* (DockNode*)> rec = [&](DockNode* n) -> DockNode*
//			{
//				if (!n) return nullptr;
//				if (n->IsLeaf())
//				{
//					for (auto* w : n->tabs) if (w == window) return n;
//					return nullptr;
//				}
//				if (auto r = rec(n->a.get())) return r;
//				return rec(n->b.get());
//			};
//		return rec(m_Root.get());
//	}
//
//	DockNode* DockSystem::FindParent(DockNode* target, DockNode* start)
//	{
//		if (!m_Root) return nullptr;
//		DockNode* root = start ? start : m_Root.get();
//		std::function<DockNode* (DockNode*)> rec = [&](DockNode* n) -> DockNode*
//			{
//				if (!n || n->IsLeaf()) return nullptr;
//				if (n->a.get() == target || n->b.get() == target) return n;
//				if (auto r = rec(n->a.get())) return r;
//				return rec(n->b.get());
//			};
//		return rec(root);
//	}
//
//	void DockSystem::CollectLeaves(DockNode* node, std::vector<DockNode*>& out)
//	{
//		if (!node) return;
//		if (node->IsLeaf()) { out.push_back(node); return; }
//		CollectLeaves(node->a.get(), out);
//		CollectLeaves(node->b.get(), out);
//	}
//
//	uiWindow* DockSystem::FindWindow(DockNode* leaf) const
//	{
//		if (!leaf || !leaf->IsLeaf() || leaf->tabs.empty()) return nullptr;
//		const int idx = std::clamp(leaf->activeTab, 0, (int)leaf->tabs.size() - 1);
//		return leaf->tabs[idx];
//	}
//
//	void DockSystem::RebuildLayout(bool instant)
//	{
//		if (!m_Root) return;
//
//		if (m_MaximizedLeaf)
//		{
//			bool found = false;
//			std::function<void(DockNode*)> check = [&](DockNode* n)
//				{
//					if (!n || found) return;
//					if (n == m_MaximizedLeaf) { found = true; return; }
//					if (!n->IsLeaf()) { check(n->a.get()); check(n->b.get()); }
//				};
//			check(m_Root.get());
//			if (!found) m_MaximizedLeaf = nullptr;
//		}
//
//		m_InstantLayout = instant;
//		LayoutNode(*m_Root, m_MainX, m_MainY, m_MainW, m_MainH);
//
//		if (instant)
//		{
//			std::function<void(DockNode*)> snap = [&](DockNode* n)
//				{
//					if (!n) return;
//					n->x = n->targetX; n->y = n->targetY;
//					n->w = n->targetW; n->h = n->targetH;
//					if (n->IsLeaf()) return;
//					snap(n->a.get()); snap(n->b.get());
//				};
//			snap(m_Root.get());
//		}
//
//		SyncWindowsToLeaves();
//
//		m_CenterX = m_MainX; m_CenterY = m_MainY;
//		m_CenterW = m_MainW; m_CenterH = m_MainH;
//
//		std::function<void(DockNode*)> findCenter = [&](DockNode* n)
//			{
//				if (!n) return;
//				if (n->IsLeaf())
//				{
//					if (n->reserved)
//					{
//						m_CenterX = n->targetX;
//						m_CenterY = n->targetY;
//						m_CenterW = n->targetW;
//						m_CenterH = n->targetH;
//					}
//					return;
//				}
//				findCenter(n->a.get());
//				findCenter(n->b.get());
//			};
//		findCenter(m_Root.get());
//	}
//
//	void DockSystem::LayoutNode(DockNode& node, float x, float y, float w, float h)
//	{
//		if (m_MaximizedLeaf)
//		{
//			if (node.IsLeaf())
//			{
//				if (&node == m_MaximizedLeaf)
//				{
//					node.targetX = x; node.targetY = y;
//					node.targetW = w; node.targetH = h;
//				}
//				else
//				{
//					node.targetX = x; node.targetY = y;
//					node.targetW = 1.0f; node.targetH = 1.0f;
//				}
//				if (m_InstantLayout) { node.x = node.targetX; node.y = node.targetY; node.w = node.targetW; node.h = node.targetH; }
//				return;
//			}
//			LayoutNode(*node.a, x, y, w, h);
//			LayoutNode(*node.b, x, y, w, h);
//			return;
//		}
//
//		node.targetX = x; node.targetY = y;
//		node.targetW = w; node.targetH = h;
//		if (m_InstantLayout) { node.x = x; node.y = y; node.w = w; node.h = h; }
//
//		if (node.IsLeaf()) return;
//
//		const float spacing = s_DockSpacing;
//		const float collapsedSize = kCollapsedSize * m_DpiScale;
//
//		if (node.horizontal)
//		{
//			const float totalW = std::max(0.0f, w - spacing);
//			float aw, bw;
//
//			if (node.a->IsLeaf() && node.a->collapsed)
//			{
//				aw = collapsedSize;
//				bw = totalW - aw;
//			}
//			else if (node.b->IsLeaf() && node.b->collapsed)
//			{
//				bw = collapsedSize;
//				aw = totalW - bw;
//			}
//			else
//			{
//				aw = totalW * node.ratio;
//				bw = totalW - aw;
//			}
//
//			LayoutNode(*node.a, x, y, aw, h);
//			LayoutNode(*node.b, x + aw + spacing, y, bw, h);
//		}
//		else
//		{
//			const float totalH = std::max(0.0f, h - spacing);
//			float ah, bh;
//
//			if (node.a->IsLeaf() && node.a->collapsed)
//			{
//				ah = collapsedSize;
//				bh = totalH - ah;
//			}
//			else if (node.b->IsLeaf() && node.b->collapsed)
//			{
//				bh = collapsedSize;
//				ah = totalH - bh;
//			}
//			else
//			{
//				ah = totalH * node.ratio;
//				bh = totalH - ah;
//			}
//
//			LayoutNode(*node.a, x, y, w, ah);
//			LayoutNode(*node.b, x, y + ah + spacing, w, bh);
//		}
//	}
//
//	void DockSystem::SyncWindowsToLeaves()
//	{
//		if (!m_Root) return;
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n) return;
//				if (n->IsLeaf())
//				{
//					if (n->tabs.empty() || n->reserved) return;
//					if (n->targetW <= 0.0f || n->targetH <= 0.0f) return;
//					if (n->activeTab < 0 || n->activeTab >= (int)n->tabs.size())
//						n->activeTab = 0;
//
//					const float tabH = (n->tabs.size() >= 2 && !n->collapsed) ? kTabBarH * m_DpiScale : 0.0f;
//
//					for (auto* w : n->tabs)
//						w->SetSize(n->targetX, n->targetY + tabH, n->targetW, n->targetH - tabH);
//					return;
//				}
//				rec(n->a.get());
//				rec(n->b.get());
//			};
//		rec(m_Root.get());
//	}
//
//	void DockSystem::SortTabsByPinned(DockNode& leaf)
//	{
//		if (leaf.tabs.empty()) return;
//		uiWindow* activeWin = (leaf.activeTab >= 0 && leaf.activeTab < (int)leaf.tabs.size()) ? leaf.tabs[leaf.activeTab] : nullptr;
//
//		std::stable_sort(leaf.tabs.begin(), leaf.tabs.end(), [](uiWindow* a, uiWindow* b) {
//			return a->m_IsPinned && !b->m_IsPinned;
//			});
//
//		if (activeWin)
//		{
//			for (int i = 0; i < (int)leaf.tabs.size(); ++i)
//				if (leaf.tabs[i] == activeWin) { leaf.activeTab = i; break; }
//		}
//	}
//
//	float DockSystem::CalcTabWidth(DockNode& leaf, int tabIndex, float shrinkScale) const
//	{
//		if (tabIndex < 0 || tabIndex >= (int)leaf.tabs.size()) return 0.0f;
//		const float tw = TextRenderer::Get().GetTextWidth(leaf.tabs[tabIndex]->GetTitle());
//		const float padX = (kTabMinPadX + (kTabPadX - kTabMinPadX) * shrinkScale) * m_DpiScale;
//		return tw * shrinkScale + padX * 2 + (kTabCloseSize + 8.0f) * m_DpiScale;
//	}
//
//	float DockSystem::CalcTabBarTotalWidth(DockNode& leaf, float shrinkScale) const
//	{
//		float total = 0;
//		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
//			total += CalcTabWidth(leaf, i, shrinkScale);
//		return total;
//	}
//
//	int DockSystem::FindTabIndexAtX(DockNode& leaf, float localX, float shrinkScale) const
//	{
//		float tx = 0;
//		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
//		{
//			const float w = CalcTabWidth(leaf, i, shrinkScale);
//			if (localX >= tx && localX <= tx + w) return i;
//			tx += w;
//		}
//		return -1;
//	}
//
//	void DockSystem::CloseTab(DockNode* leaf, int tabIndex)
//	{
//		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;
//		uiWindow* w = leaf->tabs[tabIndex];
//		w->m_IsVisible = false;
//		leaf->tabs.erase(leaf->tabs.begin() + tabIndex);
//		if (leaf->activeTab >= (int)leaf->tabs.size())
//			leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
//		RebuildLayout();
//	}
//
//	void DockSystem::PinTab(DockNode* leaf, int tabIndex, bool pin)
//	{
//		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;
//		leaf->tabs[tabIndex]->m_IsPinned = pin;
//		SortTabsByPinned(*leaf);
//		RebuildLayout();
//	}
//
//	void DockSystem::ReorderTab(DockNode* leaf, int from, int to)
//	{
//		if (!leaf || from < 0 || to < 0) return;
//		if (from >= (int)leaf->tabs.size() || to >= (int)leaf->tabs.size()) return;
//		if (from == to) return;
//
//		const bool fromPinned = leaf->tabs[from]->m_IsPinned;
//		const bool toPinned = leaf->tabs[to]->m_IsPinned;
//		if (fromPinned != toPinned) return;
//
//		uiWindow* w = leaf->tabs[from];
//		leaf->tabs.erase(leaf->tabs.begin() + from);
//		leaf->tabs.insert(leaf->tabs.begin() + to, w);
//		leaf->activeTab = to;
//		RebuildLayout();
//	}
//
//	void DockSystem::ToggleCollapse(DockNode* leaf)
//	{
//		if (!leaf || !leaf->IsLeaf()) return;
//		leaf->collapsed = !leaf->collapsed;
//		RebuildLayout();
//	}
//
//	void DockSystem::ToggleMaximize(DockNode* leaf)
//	{
//		if (!leaf || !leaf->IsLeaf()) return;
//		m_MaximizedLeaf = (m_MaximizedLeaf == leaf) ? nullptr : leaf;
//		RebuildLayout();
//	}
//
//	void DockSystem::DrawNode(DockNode& node)
//	{
//		if (node.IsLeaf())
//		{
//			if (node.reserved && node.tabs.empty()) return;
//			if (node.targetW <= 0.0f || node.targetH <= 0.0f) return;
//			if (node.targetW < 2.0f && node.targetH < 2.0f) return;
//
//			if (node.collapsed)
//			{
//				Renderer2D::DrawQuad(node.x, node.y, node.w, node.h, 0.10f, 0.12f, 0.16f, 1.0f);
//				Renderer2D::DrawQuad(node.x, node.y, node.w, 1.0f * m_DpiScale, 0.0f, 0.9f, 1.0f, 0.5f);
//				return;
//			}
//
//			if (node.tabs.size() >= 2)
//				DrawTabBarForLeaf(node);
//
//			uiWindow* win = FindWindow(&node);
//			if (win && win->IsVisible())
//			{
//				win->DrawContent();
//
//				if (win == m_FocusedWindow)
//				{
//					const float x = win->m_RectX;
//					const float y = win->m_RectY;
//					const float w = win->m_RectWidth;
//					const float h = win->m_RectHeight;
//					const Color cyan{ 0.0f, 0.9f, 1.0f, 0.9f };
//					const float lw = 1.0f * m_DpiScale;
//
//					Renderer2D::DrawQuad(x, y, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
//					Renderer2D::DrawQuad(x, y + h - lw, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
//					Renderer2D::DrawQuad(x, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
//					Renderer2D::DrawQuad(x + w - lw, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
//				}
//			}
//			return;
//		}
//		if (node.a) DrawNode(*node.a);
//		if (node.b) DrawNode(*node.b);
//	}
//
//	void DockSystem::DrawTabBarForLeaf(DockNode& leaf)
//	{
//		const float y = leaf.y;
//		const float h = kTabBarH * m_DpiScale;
//		const float s = m_DpiScale;
//
//		Renderer2D::DrawQuad(leaf.x, y, leaf.w, h, 0.08f, 0.09f, 0.12f, 1.0f);
//		Renderer2D::DrawQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, 0.0f, 0.9f, 1.0f, 0.25f);
//
//		double mxd, myd;
//		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mxd, &myd);
//		const float mx = (float)mxd;
//		const float my = (float)myd;
//
//		float totalW = CalcTabBarTotalWidth(leaf, 1.0f);
//		float shrink = 1.0f;
//		if (totalW > leaf.w)
//		{
//			totalW = CalcTabBarTotalWidth(leaf, 0.9f);
//			shrink = 0.9f;
//			if (totalW > leaf.w) { totalW = CalcTabBarTotalWidth(leaf, 0.7f); shrink = 0.7f; }
//		}
//
//		const float availableW = leaf.w - 4.0f * s;
//		const bool needScroll = (totalW > availableW);
//		const float maxScroll = needScroll ? (totalW - availableW) : 0.0f;
//		leaf.tabScrollOffset = std::clamp(leaf.tabScrollOffset, 0.0f, maxScroll);
//
//		const float arrowW = 20.0f * s;
//		if (needScroll)
//		{
//			const bool canL = leaf.tabScrollOffset > 0.5f;
//			const bool canR = leaf.tabScrollOffset < maxScroll - 0.5f;
//
//			if (canL)
//			{
//				Renderer2D::DrawQuad(leaf.x, y, arrowW, h, 0.10f, 0.11f, 0.14f, 1.0f);
//				TextRenderer::Get().DrawTextUTF8("<", leaf.x + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
//			}
//			if (canR)
//			{
//				Renderer2D::DrawQuad(leaf.x + leaf.w - arrowW, y, arrowW, h, 0.10f, 0.11f, 0.14f, 1.0f);
//				TextRenderer::Get().DrawTextUTF8(">", leaf.x + leaf.w - arrowW + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
//			}
//		}
//
//		const float contentLeft = leaf.x + (needScroll ? arrowW : 0.0f);
//		const float contentRight = leaf.x + leaf.w - (needScroll ? arrowW : 0.0f);
//
//		float tx = contentLeft - leaf.tabScrollOffset;
//		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
//		{
//			uiWindow* w = leaf.tabs[i];
//			const float tabW = CalcTabWidth(leaf, i, shrink);
//
//			if (tx + tabW > contentLeft - 1 && tx < contentRight + 1)
//			{
//				const bool hovered = (mx >= tx && mx <= tx + tabW && my >= y && my <= y + h && mx >= contentLeft && mx <= contentRight);
//				const bool isBeingDragged = (m_IsDraggingTab && m_TabDragSourceLeaf == &leaf && m_TabDragSourceIndex == i);
//
//				const float neonLineH = 2.0f * s;
//
//				if (i == leaf.activeTab)
//				{
//					Renderer2D::DrawQuad(tx, y, tabW, h, 0.14f, 0.16f, 0.22f, isBeingDragged ? 0.3f : 1.0f);
//					Renderer2D::DrawQuad(tx, y, tabW, neonLineH, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.2f : 1.0f);
//					Renderer2D::DrawQuad(tx, y + neonLineH, tabW, neonLineH, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.1f : 0.25f);
//				}
//				else if (hovered)
//				{
//					Renderer2D::DrawQuad(tx, y, tabW, h, 0.11f, 0.13f, 0.18f, isBeingDragged ? 0.3f : 1.0f);
//				}
//
//				const Color titleColor = isBeingDragged ? Color{ 0.5f, 0.5f, 0.5f, 0.5f } : ((i == leaf.activeTab) ? Color{ 1.0f, 1.0f, 1.0f, 1.0f } : Color{ 0.65f, 0.72f, 0.82f, 1.0f });
//
//				const float textX = tx + (kTabMinPadX + (kTabPadX - kTabMinPadX) * shrink) * s;
//
//				if (w->m_IsPinned)
//				{
//					Renderer2D::DrawQuad(textX, y + 12.0f * s, 6.0f * s, 6.0f * s, 1.0f, 0.7f, 0.2f, 1.0f);
//				}
//
//				const float labelOffset = w->m_IsPinned ? 10.0f * s : 0.0f;
//				TextRenderer::Get().DrawTextUTF8(w->GetTitle(), textX + labelOffset, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, titleColor.r, titleColor.g, titleColor.b, titleColor.a);
//
//				if (!w->m_IsPinned)
//				{
//					const float tabCloseSize = kTabCloseSize * s;
//					const float closeX = tx + tabW - tabCloseSize - 6.0f * s;
//					const float closeY = y + (h - tabCloseSize) * 0.5f;
//					const bool closeHovered = (mx >= closeX && mx <= closeX + tabCloseSize && my >= closeY && my <= closeY + tabCloseSize && mx >= contentLeft && mx <= contentRight);
//					if (closeHovered)
//						Renderer2D::DrawQuad(closeX - 2.0f * s, closeY - 2.0f * s, tabCloseSize + 4.0f * s, tabCloseSize + 4.0f * s, 0.85f, 0.25f, 0.30f, 1.0f);
//
//					const float cx = closeX + 3.0f * s, cy = closeY + 3.0f * s;
//					const float cx2 = closeX + tabCloseSize - 3.0f * s, cy2 = closeY + tabCloseSize - 3.0f * s;
//					Renderer2D::DrawLine(cx, cy, cx2, cy2, 1.5f * s, 1.0f, 1.0f, 1.0f, 1.0f);
//					Renderer2D::DrawLine(cx2, cy, cx, cy2, 1.5f * s, 1.0f, 1.0f, 1.0f, 1.0f);
//				}
//			}
//
//			tx += tabW;
//		}
//
//		if (m_IsDraggingTab && m_TabDragSourceLeaf == &leaf)
//		{
//			const float localX = m_TabDragCurrentX - contentLeft + leaf.tabScrollOffset;
//			const int targetIdx = FindTabIndexAtX(leaf, localX, shrink);
//			if (targetIdx >= 0)
//			{
//				float lineX = contentLeft - leaf.tabScrollOffset;
//				for (int i = 0; i < targetIdx; ++i) lineX += CalcTabWidth(leaf, i, shrink);
//
//				const float tabW = CalcTabWidth(leaf, targetIdx, shrink);
//				const float tabCenter = lineX + tabW * 0.5f;
//				if (m_TabDragCurrentX > tabCenter)
//					lineX += tabW;
//				Renderer2D::DrawQuad(lineX, y + 4.0f * s, 2.0f * s, h - 8.0f * s, 0.0f, 0.9f, 1.0f, 1.0f);
//			}
//		}
//
//		Renderer2D::DrawQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, 0.30f, 0.32f, 0.38f, 1.0f);
//	}
//
//	void DockSystem::DrawAreas()
//	{
//		if (m_Root) DrawNode(*m_Root);
//
//		for (auto* win : m_FloatingWindows)
//		{
//			if (!win || !win->IsVisible()) continue;
//			win->DrawContent();
//
//			if (win == m_FocusedWindow)
//			{
//				const float x = win->m_RectX;
//				const float y = win->m_RectY;
//				const float w = win->m_RectWidth;
//				const float h = win->m_RectHeight;
//				const Color cyan{ 0.0f, 0.9f, 1.0f, 0.9f };
//				const float lw = 1.5f * m_DpiScale;
//
//				Renderer2D::DrawQuad(x, y, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
//				Renderer2D::DrawQuad(x, y + h - lw, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
//				Renderer2D::DrawQuad(x, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
//				Renderer2D::DrawQuad(x + w - lw, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
//			}
//		}
//	}
//
//	void DockSystem::DrawSplitters()
//	{
//		if (!m_Root) return;
//		const float s = m_DpiScale;
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n || n->IsLeaf()) return;
//				const float spacing = s_DockSpacing;
//
//				const bool dragging = (m_DragSplitter == n);
//				const bool hovered = (m_HoveredSplitterNode == n);
//
//				if (n->horizontal)
//				{
//					const float sx = n->a->x + n->a->w + spacing * 0.5f;
//
//					if (dragging)
//					{
//						Renderer2D::DrawQuad(sx - 3.5f * s, n->y, 7.0f * s, n->h, 0.20f, 0.55f, 1.00f, 1.0f);
//					}
//					else if (hovered)
//					{
//						Renderer2D::DrawQuad(sx - 3.0f * s, n->y, 6.0f * s, n->h, 0.10f, 0.70f, 1.00f, 0.55f);
//						Renderer2D::DrawQuad(sx - 1.0f * s, n->y, 2.0f * s, n->h, 0.20f, 0.90f, 1.00f, 1.00f);
//					}
//					else
//					{
//						Renderer2D::DrawQuad(sx - 1.5f * s, n->y, 3.0f * s, n->h, 0.55f, 0.55f, 0.60f, 0.55f);
//					}
//				}
//				else
//				{
//					const float sy = n->a->y + n->a->h + spacing * 0.5f;
//
//					if (dragging)
//					{
//						Renderer2D::DrawQuad(n->x, sy - 3.5f * s, n->w, 7.0f * s, 0.20f, 0.55f, 1.00f, 1.0f);
//					}
//					else if (hovered)
//					{
//						Renderer2D::DrawQuad(n->x, sy - 3.0f * s, n->w, 6.0f * s, 0.10f, 0.70f, 1.00f, 0.55f);
//						Renderer2D::DrawQuad(n->x, sy - 1.0f * s, n->w, 2.0f * s, 0.20f, 0.90f, 1.00f, 1.00f);
//					}
//					else
//					{
//						Renderer2D::DrawQuad(n->x, sy - 1.5f * s, n->w, 3.0f * s, 0.55f, 0.55f, 0.60f, 0.55f);
//					}
//				}
//
//				rec(n->a.get());
//				rec(n->b.get());
//			};
//		rec(m_Root.get());
//	}
//
//	void DockSystem::DrawOverlay(float mx, float my)
//	{
//		if (m_DragPreview.kind != DockPreview::Kind::None && m_DragPreview.targetLeaf)
//		{
//			const Color overlayColor = Color{ 0.15f, 0.55f, 0.95f, 0.30f };
//			const Color borderColor = Color{ 0.30f, 0.80f, 1.00f, 1.00f };
//			const float borderW = 2.0f * m_DpiScale;
//
//			const auto& p = m_DragPreview;
//			Renderer2D::DrawQuad(p.x, p.y, p.w, p.h, overlayColor.r, overlayColor.g, overlayColor.b, overlayColor.a);
//			Renderer2D::DrawQuad(p.x, p.y, p.w, borderW, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
//			Renderer2D::DrawQuad(p.x, p.y + p.h - borderW, p.w, borderW, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
//			Renderer2D::DrawQuad(p.x, p.y, borderW, p.h, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
//			Renderer2D::DrawQuad(p.x + p.w - borderW, p.y, borderW, p.h, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
//		}
//
//		if (m_DraggingWindow)
//		{
//			float rx = 0, ry = 0;
//			DockNode* leaf = HitTestLeaf(mx, my, rx, ry);
//			if (leaf && leaf->targetW > 100 && leaf->targetH > 100)
//			{
//				const float cx = leaf->targetX + leaf->targetW * 0.5f;
//				const float cy = leaf->targetY + leaf->targetH * 0.5f;
//				DrawIndicator(cx, cy, mx, my);
//			}
//		}
//
//		if (m_TabDragCandidate && m_IsDraggingTab)
//			DrawTabGhost(mx, my);
//	}
//
//	void DockSystem::DrawIndicator(float leafCx, float leafCy)
//	{
//		const float s = kIndicatorBtnSize * m_DpiScale;
//		const float g = kIndicatorBtnGap * m_DpiScale;
//		const float half = s * 0.5f;
//
//		auto drawBtn = [&](float cx, float cy, const char* label, bool hovered)
//			{
//				const float x = cx - half;
//				const float y = cy - half;
//				const float borderW = 2.0f * m_DpiScale;
//				if (hovered)
//				{
//					Renderer2D::DrawQuad(x, y, s, s, 0.15f, 0.55f, 0.95f, 1.0f);
//					Renderer2D::DrawQuad(x, y, s, borderW, 0.30f, 0.85f, 1.00f, 1.0f);
//					Renderer2D::DrawQuad(x, y + s - borderW, s, borderW, 0.30f, 0.85f, 1.00f, 1.0f);
//					Renderer2D::DrawQuad(x, y, borderW, s, 0.30f, 0.85f, 1.00f, 1.0f);
//					Renderer2D::DrawQuad(x + s - borderW, y, borderW, s, 0.30f, 0.85f, 1.00f, 1.0f);
//				}
//				else
//				{
//					Renderer2D::DrawQuad(x, y, s, s, 0.10f, 0.13f, 0.18f, 0.95f);
//				}
//				const float tw = TextRenderer::Get().GetTextWidth(label);
//				const float th = TextRenderer::Get().GetTextHeight();
//				TextRenderer::Get().DrawTextUTF8(label, cx - tw * 0.5f, cy - th * 0.5f, 1, 1, 1, hovered ? 1.0f : 0.7f);
//			};
//
//		const IndicatorBtn hovered = HitTestIndicator(leafCx, leafCy, m_TabDragCurrentX, m_TabDragCurrentX);
//
//		drawBtn(leafCx, leafCy, "■", hovered == IndicatorBtn::Center);
//		drawBtn(leafCx, leafCy - s - g, "↑", hovered == IndicatorBtn::Up);
//		drawBtn(leafCx, leafCy + s + g, "↓", hovered == IndicatorBtn::Down);
//		drawBtn(leafCx - s - g, leafCy, "←", hovered == IndicatorBtn::Left);
//		drawBtn(leafCx + s + g, leafCy, "→", hovered == IndicatorBtn::Right);
//	}
//
//	DockSystem::IndicatorBtn DockSystem::HitTestIndicator(float leafCx, float leafCy, float mx, float my) const
//	{
//		const float s = kIndicatorBtnSize * m_DpiScale;
//		const float g = kIndicatorBtnGap * m_DpiScale;
//		const float half = s * 0.5f;
//
//		auto hit = [&](float cx, float cy) -> bool
//			{
//				return mx >= cx - half && mx <= cx + half && my >= cy - half && my <= cy + half;
//			};
//
//		if (hit(leafCx, leafCy)) return IndicatorBtn::Center;
//		if (hit(leafCx, leafCy - s - g)) return IndicatorBtn::Up;
//		if (hit(leafCx, leafCy + s + g)) return IndicatorBtn::Down;
//		if (hit(leafCx - s - g, leafCy)) return IndicatorBtn::Left;
//		if (hit(leafCx + s + g, leafCy)) return IndicatorBtn::Right;
//		return IndicatorBtn::None;
//	}
//
//	void DockSystem::DrawTabGhost(float mx, float my)
//	{
//		if (!m_TabDragCandidate) return;
//		const float s = m_DpiScale;
//		const float tw = TextRenderer::Get().GetTextWidth(m_TabDragCandidate->GetTitle());
//		const float tabW = tw + (kTabPadX * 2 + kTabCloseSize + 8.0f) * s;
//		const float tabH = kTabBarH * s;
//		const float x = mx - tabW * 0.5f;
//		const float y = my - tabH * 0.5f;
//
//		Renderer2D::DrawQuad(x, y, tabW, tabH, 0.15f, 0.18f, 0.25f, 0.75f);
//		Renderer2D::DrawQuad(x, y, tabW, 2.0f * s, 0.0f, 0.9f, 1.0f, 0.6f);
//		TextRenderer::Get().DrawTextUTF8(m_TabDragCandidate->GetTitle(), x + kTabPadX * s, y + (tabH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1, 1, 1, 0.9f);
//	}
//
//	DockNode* DockSystem::HitTestLeaf(float mx, float my, float& outRelX, float& outRelY) const
//	{
//		DockNode* found = nullptr;
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n || found) return;
//				if (n->IsLeaf())
//				{
//					if (n->targetW <= 0 || n->targetH <= 0) return;
//					if (mx >= n->targetX && mx <= n->targetX + n->targetW &&
//						my >= n->targetY && my <= n->targetY + n->targetH)
//					{
//						found = n;
//						outRelX = (n->targetW > 0) ? (mx - n->targetX) / n->targetW : 0.5f;
//						outRelY = (n->targetH > 0) ? (my - n->targetY) / n->targetH : 0.5f;
//					}
//					return;
//				}
//				rec(n->a.get());
//				rec(n->b.get());
//			};
//		if (m_Root) rec(m_Root.get());
//		return found;
//	}
//
//	DockSystem::TabHitInfo DockSystem::HitTestTab(float mx, float my) const
//	{
//		TabHitInfo info;
//		if (!m_Root) return info;
//		const float s = m_DpiScale;
//		const float tabBarH = kTabBarH * s;
//
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n || info.leaf) return;
//				if (n->IsLeaf())
//				{
//					if (n->tabs.size() < 2 || n->collapsed) return;
//					if (n->w <= 0 || n->h <= 0) return;
//					if (my < n->y || my > n->y + tabBarH) return;
//					if (mx < n->x || mx > n->x + n->w) return;
//
//					float totalW = CalcTabBarTotalWidth(*n, 1.0f);
//					float shrink = 1.0f;
//					if (totalW > n->w) { totalW = CalcTabBarTotalWidth(*n, 0.9f); shrink = 0.9f; }
//					if (totalW > n->w) { totalW = CalcTabBarTotalWidth(*n, 0.7f); shrink = 0.7f; }
//
//					const float availableW = n->w - 4.0f * s;
//					const bool needScroll = (totalW > availableW);
//					const float arrowW = 20.0f * s;
//					const float contentLeft = n->x + (needScroll ? arrowW : 0.0f);
//					const float contentRight = n->x + n->w - (needScroll ? arrowW : 0.0f);
//
//					if (mx < contentLeft || mx > contentRight) return;
//
//					const float localX = mx - contentLeft + n->tabScrollOffset;
//					int idx = FindTabIndexAtX(*n, localX, shrink);
//					if (idx >= 0)
//					{
//						info.leaf = n;
//						info.tabIndex = idx;
//						const float tabW = CalcTabWidth(*n, idx, shrink);
//						float tabLeftLocal = 0;
//						for (int i = 0; i < idx; ++i) tabLeftLocal += CalcTabWidth(*n, i, shrink);
//						info.tabX = contentLeft - n->tabScrollOffset + tabLeftLocal;
//						info.tabW = tabW;
//
//						if (!n->tabs[idx]->m_IsPinned)
//						{
//							const float tabCloseSize = kTabCloseSize * s;
//							const float closeX = info.tabX + tabW - tabCloseSize - 6.0f * s;
//							const float closeY = n->y + (tabBarH - tabCloseSize) * 0.5f;
//							info.onCloseBtn = (mx >= closeX && mx <= closeX + tabCloseSize && my >= closeY && my <= closeY + tabCloseSize);
//						}
//					}
//					return;
//				}
//				rec(n->a.get()); rec(n->b.get());
//			};
//		rec(m_Root.get());
//		return info;
//	}
//
//	DockNode* DockSystem::HitTestTabBarArea(float mx, float my) const
//	{
//		if (!m_Root) return nullptr;
//		const float tabBarH = kTabBarH * m_DpiScale;
//		DockNode* found = nullptr;
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n || found) return;
//				if (n->IsLeaf())
//				{
//					if (n->tabs.size() < 2 || n->collapsed) return;
//					if (n->w <= 0 || n->h <= 0) return;
//					if (my >= n->y && my <= n->y + tabBarH && mx >= n->x && mx <= n->x + n->w)
//						found = n;
//					return;
//				}
//				rec(n->a.get()); rec(n->b.get());
//			};
//		rec(m_Root.get());
//		return found;
//	}
//
//	int DockSystem::HitTestSplitterRecursive(float mx, float my, DockNode* node, DockNode*& outSplit, bool& outHorizontal) const
//	{
//		if (!node || node->IsLeaf()) return 0;
//
//		const float spacing = s_DockSpacing;
//		const float hitW = kSplitterHitW * m_DpiScale;
//
//		if (node->horizontal)
//		{
//			const float sx = node->a->x + node->a->w + spacing * 0.5f;
//			if (mx >= sx - hitW && mx <= sx + hitW && my >= node->y && my <= node->y + node->h)
//			{
//				outSplit = node; outHorizontal = true; return 1;
//			}
//		}
//		else
//		{
//			const float sy = node->a->y + node->a->h + spacing * 0.5f;
//			if (my >= sy - hitW && my <= sy + hitW && mx >= node->x && mx <= node->x + node->w)
//			{
//				outSplit = node; outHorizontal = false; return 1;
//			}
//		}
//
//		if (HitTestSplitterRecursive(mx, my, node->a.get(), outSplit, outHorizontal)) return 1;
//		return HitTestSplitterRecursive(mx, my, node->b.get(), outSplit, outHorizontal);
//	}
//
//	void DockSystem::ApplySplitterDrag(DockNode* split, bool horizontal, float mx, float my)
//	{
//		if (!split) return;
//		const float spacing = s_DockSpacing;
//
//		if (horizontal)
//		{
//			const float usable = std::max(1.0f, split->w - spacing);
//			const float minRatio = (kSplitterMinPx * m_DpiScale) / usable;
//			const float maxRatio = 1.0f - minRatio;
//			split->ratio = std::clamp((mx - split->x) / usable, minRatio, maxRatio);
//		}
//		else
//		{
//			const float usable = std::max(1.0f, split->h - spacing);
//			const float minRatio = (kSplitterMinPx * m_DpiScale) / usable;
//			const float maxRatio = 1.0f - minRatio;
//			split->ratio = std::clamp((my - split->y) / usable, minRatio, maxRatio);
//		}
//		RebuildLayout(true);
//	}
//
//	void DockSystem::ComputeDragPreview(float mx, float my)
//	{
//		m_DragPreview = {};
//
//		const bool insideMain = (mx >= m_MainX && mx <= m_MainX + m_MainW && my >= m_MainY && my <= m_MainY + m_MainH);
//		if (!insideMain) return;
//
//		float rx = 0, ry = 0;
//		DockNode* leaf = HitTestLeaf(mx, my, rx, ry);
//		if (!leaf) return;
//
//		if (m_DraggingWindow)
//		{
//			for (auto* w : leaf->tabs)
//			{
//				if (w == m_DraggingWindow) return;
//			}
//		}
//
//		DockPreview::Kind kind = DockPreview::Kind::None;
//		DockSplitSide side = DockSplitSide::Left;
//
//		const float cx = leaf->targetX + leaf->targetW * 0.5f;
//		const float cy = leaf->targetY + leaf->targetH * 0.5f;
//		const float indicatorHalf = (kIndicatorTotalSize * m_DpiScale) * 0.6f;
//		const bool inIndicatorZone = std::abs(mx - cx) < indicatorHalf && std::abs(my - cy) < indicatorHalf;
//
//		if (inIndicatorZone && leaf->targetW > 100 && leaf->targetH > 100)
//		{
//			IndicatorBtn btn = HitTestIndicator(cx, cy, mx, my);
//			switch (btn)
//			{
//			case IndicatorBtn::Center:	kind = DockPreview::Kind::Merge; break;
//			case IndicatorBtn::Up:		kind = DockPreview::Kind::Split; side = DockSplitSide::Top; break;
//			case IndicatorBtn::Down:	kind = DockPreview::Kind::Split; side = DockSplitSide::Bottom; break;
//			case IndicatorBtn::Left:	kind = DockPreview::Kind::Split; side = DockSplitSide::Left; break;
//			case IndicatorBtn::Right:	kind = DockPreview::Kind::Split; side = DockSplitSide::Right; break;
//			default:					kind = DockPreview::Kind::None; break;
//			}
//		}
//
//		m_DragPreview.targetLeaf = leaf;
//		m_DragPreview.side = side;
//		m_DragPreview.kind = kind;
//
//		if (kind == DockPreview::Kind::None) return;
//
//		if (kind == DockPreview::Kind::Merge)
//		{
//			m_DragPreview.x = leaf->targetX;
//			m_DragPreview.y = leaf->targetY;
//			m_DragPreview.w = leaf->targetW;
//			m_DragPreview.h = leaf->targetH;
//		}
//		else
//		{
//			switch (side)
//			{
//			case DockSplitSide::Left:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW * 0.5f; m_DragPreview.h = leaf->targetH; break;
//			case DockSplitSide::Right:	m_DragPreview.x = leaf->targetX + leaf->targetW * 0.5f; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW * 0.5f; m_DragPreview.h = leaf->targetH; break;
//			case DockSplitSide::Top:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW; m_DragPreview.h = leaf->targetH * 0.5f; break;
//			case DockSplitSide::Bottom:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY + leaf->targetH * 0.5f; m_DragPreview.w = leaf->targetW; m_DragPreview.h = leaf->targetH * 0.5f; break;
//			default: break;
//			}
//		}
//	}
//
//	void DockSystem::BeginDrag(uiWindow* window, float mx, float my)
//	{
//		if (!window) return;
//		m_DraggingWindow = window;
//		if (window->IsDocked()) FloatWindow(window);
//		else
//		{
//			auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
//			if (it != m_FloatingWindows.end())
//			{
//				m_FloatingWindows.erase(it);
//				m_FloatingWindows.push_back(window);
//			}
//		}
//		ComputeDragPreview(mx, my);
//	}
//
//	void DockSystem::EndDrag(uiWindow* window, float mx, float my)
//	{
//		if (!window || m_DraggingWindow != window) return;
//
//		ComputeDragPreview(mx, my);
//		const DockPreview preview = m_DragPreview;
//		m_DragPreview = {};
//		m_DraggingWindow = nullptr;
//		m_IsDraggingTab = false;
//		m_TabDragCandidate = nullptr;
//
//		if (preview.kind == DockPreview::Kind::Merge && preview.targetLeaf)
//		{
//			uiWindow* target = FindWindow(preview.targetLeaf);
//			if (target) AddAsTab(target, window);
//			else RebuildLayout();
//		}
//		else if (preview.kind == DockPreview::Kind::Split && preview.targetLeaf)
//		{
//			if (preview.targetLeaf->reserved)
//				SplitWindowAtLeaf(preview.targetLeaf, window, preview.side, 0.25f);
//			else
//			{
//				uiWindow* target = FindWindow(preview.targetLeaf);
//				if (target) SplitWindow(target, window, preview.side, 0.25f);
//				else RebuildLayout();
//			}
//		}
//		else RebuildLayout();
//	}
//
//	void DockSystem::UpdateDrag(float mx, float my)
//	{
//		if (!m_DraggingWindow) return;
//		ComputeDragPreview(mx, my);
//	}
//
//	void DockSystem::SetFocusedWindow(uiWindow* w)
//	{
//		if (m_FocusedWindow == w) return;
//		m_FocusedWindow = w;
//		if (w && w->IsFloating())
//		{
//			auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), w);
//			if (it != m_FloatingWindows.end())
//			{
//				m_FloatingWindows.erase(it);
//				m_FloatingWindows.push_back(w);
//			}
//		}
//	}
//
//	bool DockSystem::HandleGlobalShortcut(KeyPressedEvent& e)
//	{
//		const int key = e.GetKeyCode();
//		const int mods = e.GetMods();
//		const bool ctrl = (mods & FX_KEY_CONTROL) != 0;
//		const bool shift = (mods & FX_KEY_SHIFT) != 0;
//
//		if (!ctrl) return false;
//
//		if (key == FX_KEY_W && !shift)
//		{
//			if (m_FocusedWindow)
//			{
//				DockNode* leaf = FindLeaf(m_FocusedWindow);
//				if (leaf && leaf->tabs.size() > 1)
//				{
//					CloseTab(leaf, leaf->activeTab);
//					return true;
//				}
//			}
//			return false;
//		}
//
//		if (key == FX_KEY_TAB)
//		{
//			if (m_FocusedWindow)
//			{
//				DockNode* leaf = FindLeaf(m_FocusedWindow);
//				if (leaf && leaf->tabs.size() > 1)
//				{
//					int n = (int)leaf->tabs.size();
//					leaf->activeTab = (leaf->activeTab + (shift ? -1 : 1) + n) % n;
//					RebuildLayout();
//					return true;
//				}
//			}
//			return false;
//		}
//
//		if (key == FX_KEY_B)
//		{
//			uiWindow* se = FindWindowByName("Solution Explorer");
//			if (se)
//			{
//				DockNode* leaf = FindLeaf(se);
//				if (leaf) { ToggleCollapse(leaf); return true; }
//			}
//			return false;
//		}
//
//		return false;
//	}
//
//	void DockSystem::ShowTabContextMenu(DockNode* leaf, int tabIndex, float mx, float my)
//	{
//		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;
//
//		std::vector<PopupMenu::Item> items;
//		const int n = (int)leaf->tabs.size();
//		uiWindow* target = leaf->tabs[tabIndex];
//		const bool isPinned = target->m_IsPinned;
//		const std::string targetName = WindowName(target);
//
//		{
//			PopupMenu::Item it;
//			it.label = isPinned ? "Unpin" : "Pin";
//			it.onClick = [this, leaf, tabIndex, isPinned]() { PinTab(leaf, tabIndex, !isPinned); };
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it; it.separator = true; items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Close";
//			it.enabled = (n > 1) && !isPinned;
//			it.onClick = [this, leaf, tabIndex]() { CloseTab(leaf, tabIndex); };
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Close Others";
//			it.enabled = (n > 1);
//
//			it.onClick = [this, leaf, tabIndex, targetName]()
//				{
//					for (int i = (int)leaf->tabs.size() - 1; i >= 0; --i)
//						if (i != tabIndex && !leaf->tabs[i]->m_IsPinned)
//						{
//							leaf->tabs[i]->m_IsVisible = false;
//							leaf->tabs.erase(leaf->tabs.begin() + i);
//						}
//					leaf->activeTab = 0;
//					for (int i = 0; i < (int)leaf->tabs.size(); ++i)
//						if (WindowName(leaf->tabs[i]) == targetName) { leaf->activeTab = i; break; }
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Close to Right";
//			it.enabled = (tabIndex < n - 1);
//			it.onClick = [this, leaf, tabIndex]()
//				{
//					for (int i = (int)leaf->tabs.size() - 1; i > tabIndex; --i)
//						if (!leaf->tabs[i]->m_IsPinned)
//						{
//							leaf->tabs[i]->m_IsVisible = false;
//							leaf->tabs.erase(leaf->tabs.begin() + i);
//						}
//					if (leaf->activeTab > tabIndex) leaf->activeTab = tabIndex;
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it; it.separator = true; items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Maximize";
//			it.onClick = [this, leaf]() { ToggleMaximize(leaf); };
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Split Right";
//			it.onClick = [this, target]() { SplitWindow(target, target, DockSplitSide::Right, 0.25f); };
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Split Down";
//			it.onClick = [this, target]() { SplitWindow(target, target, DockSplitSide::Bottom, 0.25f); };
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it; it.separator = true; items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Float";
//			it.enabled = (n >= 2);
//			it.onClick = [this, leaf, tabIndex]()
//				{
//					if (leaf->tabs.size() < 2) return;
//					uiWindow* w = leaf->tabs[tabIndex];
//					leaf->tabs.erase(leaf->tabs.begin() + tabIndex);
//					if (leaf->activeTab >= (int)leaf->tabs.size())
//						leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
//					w->m_RectWidth = 400.0f * m_DpiScale;
//					w->m_RectHeight = 300.0f * m_DpiScale;
//					w->m_RectX = m_MainX + 100.0f * m_DpiScale;
//					w->m_RectY = m_MainY + 100.0f * m_DpiScale;
//					FloatWindow(w);
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//
//		PopupMenu::Get().Open(mx, my, std::move(items));
//	}
//
//	void DockSystem::ShowWindowContextMenu(uiWindow* window, float mx, float my)
//	{
//		if (!window) return;
//
//		std::vector<PopupMenu::Item> items;
//		{
//			PopupMenu::Item it;
//			it.label = "Close";
//			it.onClick = [this, window]()
//				{
//					DockNode* leaf = FindLeaf(window);
//					if (leaf)
//					{
//						auto it2 = std::find(leaf->tabs.begin(), leaf->tabs.end(), window);
//						if (it2 != leaf->tabs.end()) leaf->tabs.erase(it2);
//						if (leaf->activeTab >= (int)leaf->tabs.size())
//							leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
//					}
//					window->m_IsVisible = false;
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Maximize";
//			it.onClick = [this, window]()
//				{
//					DockNode* leaf = FindLeaf(window);
//					if (leaf) ToggleMaximize(leaf);
//				};
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it;
//			it.label = "Collapse";
//			it.onClick = [this, window]()
//				{
//					DockNode* leaf = FindLeaf(window);
//					if (leaf) ToggleCollapse(leaf);
//				};
//			items.push_back(it);
//		}
//		{
//			PopupMenu::Item it; it.separator = true; items.push_back(it);
//		}
//		if (window->IsFloating())
//		{
//			PopupMenu::Item it;
//			it.label = "Dock";
//			it.onClick = [this, window]()
//				{
//					DockNode* leaf = m_Root.get();
//					while (leaf && !leaf->IsLeaf()) leaf = leaf->a.get();
//					if (leaf) { leaf->tabs.push_back(window); leaf->activeTab = (int)leaf->tabs.size() - 1; }
//					window->SetDocked(true);
//					window->SetFloating(false);
//					auto it2 = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
//					if (it2 != m_FloatingWindows.end()) m_FloatingWindows.erase(it2);
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//		else
//		{
//			PopupMenu::Item it;
//			it.label = "Float";
//			it.onClick = [this, window]()
//				{
//					window->m_RectWidth = 500.0f * m_DpiScale;
//					window->m_RectHeight = 400.0f * m_DpiScale;
//					window->m_RectX = m_MainX + m_MainW * 0.5f - 250.0f * m_DpiScale;
//					window->m_RectY = m_MainY + m_MainH * 0.5f - 200.0f * m_DpiScale;
//					FloatWindow(window);
//					RebuildLayout();
//				};
//			items.push_back(it);
//		}
//
//		PopupMenu::Get().Open(mx, my, std::move(items));
//	}
//
//	bool DockSystem::HandleSplitterEvent(Event& event)
//	{
//		EventDispatcher d(event);
//
//		d.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& e) -> bool
//			{
//				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//				if (m_DraggingWindow) return false;
//
//				DockNode* hit = nullptr;
//				bool horizontal = true;
//				if (HitTestSplitterRecursive(e.GetMouseX(), e.GetMouseY(), m_Root.get(), hit, horizontal))
//				{
//					const double now = glfwGetTime();
//					if (m_LastSplitterClickNode == hit && (now - m_LastSplitterClickTime) < kDoubleClickTime)
//					{
//						hit->ratio = 0.5f;
//						m_LastSplitterClickTime = 0;
//						m_LastSplitterClickNode = nullptr;
//						RebuildLayout();
//						return true;
//					}
//					m_LastSplitterClickTime = now;
//					m_LastSplitterClickNode = hit;
//
//					m_DragSplitter = hit;
//					m_DragSplitterHorizontal = horizontal;
//					return true;
//				}
//				return false;
//			});
//
//		d.Dispatch<MouseMovedEvent>([this](MouseMovedEvent& e) -> bool
//			{
//				const float mx = e.GetX();
//				const float my = e.GetY();
//
//				if (m_DragSplitter)
//				{
//					ApplySplitterDrag(m_DragSplitter, m_DragSplitterHorizontal, mx, my);
//					return true;
//				}
//
//				DockNode* hit = nullptr;
//				bool horizontal = true;
//				HitTestSplitterRecursive(mx, my, m_Root.get(), hit, horizontal);
//
//				if (hit != m_HoveredSplitterNode)
//				{
//					m_HoveredSplitterNode = hit;
//					m_HoveredSplitterHorizontal = horizontal;
//
//					GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
//					GLFWcursor* cur = hit ? glfwCreateStandardCursor(horizontal ? GLFW_HRESIZE_CURSOR : GLFW_VRESIZE_CURSOR) : glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
//					glfwSetCursor(w, cur);
//				}
//				return false;
//			});
//
//		d.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& e) -> bool
//			{
//				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//				if (m_DragSplitter)
//				{
//					m_DragSplitter = nullptr;
//					GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
//					glfwSetCursor(w, glfwCreateStandardCursor(GLFW_ARROW_CURSOR));
//					return true;
//				}
//				return false;
//			});
//
//		return event.m_Handled;
//	}
//
//	bool DockSystem::OnEvent(Event& event)
//	{
//		const float s = m_DpiScale;
//		const float tabBarH = kTabBarH * s;
//
//		if (event.GetEventType() == EventType::MouseButtonPressed)
//		{
//
//			if (m_TabDragCandidate && !m_IsDraggingTab)
//			{
//				auto& eCheck = static_cast<MouseButtonPressedEvent&>(event);
//				const float checkX = eCheck.GetMouseX();
//				const float checkY = eCheck.GetMouseY();
//
//				bool stillInTabBar = false;
//				if (m_TabDragSourceLeaf)
//				{
//					stillInTabBar = (checkY >= m_TabDragSourceLeaf->y && checkY <= m_TabDragSourceLeaf->y + tabBarH && checkX >= m_TabDragSourceLeaf->x && checkX <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);
//				}
//
//				m_TabDragCandidate = nullptr;
//				m_TabDragSourceLeaf = nullptr;
//				m_TabDragSourceIndex = -1;
//
//				if (stillInTabBar) return true;
//			}
//
//			auto& e = static_cast<MouseButtonPressedEvent&>(event);
//			const float mx = e.GetMouseX();
//			const float my = e.GetMouseY();
//
//			if (e.GetMouseButton() == GLFW_MOUSE_BUTTON_RIGHT)
//			{
//				TabHitInfo hit = HitTestTab(mx, my);
//				if (hit.leaf && hit.tabIndex >= 0) { ShowTabContextMenu(hit.leaf, hit.tabIndex, mx, my); return true; }
//
//				uiWindow* win = nullptr;
//				for (auto it = m_FloatingWindows.rbegin(); it != m_FloatingWindows.rend(); ++it)
//				{
//					uiWindow* w = *it;
//					if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
//					{
//						win = w; break;
//					}
//				}
//				if (!win && m_Root)
//				{
//					std::function<void(DockNode*)> rec = [&](DockNode* n)
//						{
//							if (!n || win) return;
//							if (n->IsLeaf())
//							{
//								uiWindow* w = FindWindow(n);
//								if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
//									win = w;
//								return;
//							}
//							rec(n->a.get()); rec(n->b.get());
//						};
//					rec(m_Root.get());
//				}
//				if (win) { SetFocusedWindow(win); ShowWindowContextMenu(win, mx, my); return true; }
//				return false;
//			}
//
//			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//			if (m_DraggingWindow) return false;
//
//			const double now = glfwGetTime();
//			const float clickDx = mx - m_LastClickX;
//			const float clickDy = my - m_LastClickY;
//			const float dblDistSq = kDoubleClickDistSq * s * s;
//			const bool nearLastPos = (clickDx * clickDx + clickDy * clickDy < dblDistSq);
//			const bool doubleClick = (now - m_LastClickTime < kDoubleClickTime) && nearLastPos && (m_LastClickTarget != nullptr);
//
//			TabHitInfo hit = HitTestTab(mx, my);
//			if (hit.leaf)
//			{
//				const void* target = hit.leaf;
//
//				if (doubleClick && target == m_LastClickTarget && !hit.onCloseBtn)
//				{
//					ToggleMaximize(hit.leaf);
//					m_LastClickTime = 0;
//					m_LastClickTarget = nullptr;
//					return true;
//				}
//
//				SetFocusedWindow(hit.leaf->tabs[hit.tabIndex]);
//
//				if (hit.onCloseBtn)
//				{
//					CloseTab(hit.leaf, hit.tabIndex);
//					return true;
//				}
//
//				m_TabDragCandidate = hit.leaf->tabs[hit.tabIndex];
//				m_TabDragSourceLeaf = hit.leaf;
//				m_TabDragSourceIndex = hit.tabIndex;
//				m_TabDragStartX = mx;
//				m_TabDragStartY = my;
//				m_TabDragCurrentX = mx;
//				m_IsDraggingTab = false;
//
//				m_LastClickTime = now;
//				m_LastClickX = mx;
//				m_LastClickY = my;
//				m_LastClickTarget = target;
//				return true;
//			}
//
//			DockNode* tabBarLeaf = HitTestTabBarArea(mx, my);
//			if (tabBarLeaf)
//			{
//				float totalW = CalcTabBarTotalWidth(*tabBarLeaf, 1.0f);
//				float shrink = 1.0f;
//				if (totalW > tabBarLeaf->w) { totalW = CalcTabBarTotalWidth(*tabBarLeaf, 0.9f); shrink = 0.9f; }
//				if (totalW > tabBarLeaf->w) { totalW = CalcTabBarTotalWidth(*tabBarLeaf, 0.7f); shrink = 0.7f; }
//				const bool needScroll = (totalW > tabBarLeaf->w - 4.0f * s);
//
//				if (needScroll)
//				{
//					if (mx < tabBarLeaf->x + 20.0f * s)
//					{
//						tabBarLeaf->tabScrollOffset = std::max(0.0f, tabBarLeaf->tabScrollOffset - 60.0f * s);
//						return true;
//					}
//					if (mx > tabBarLeaf->x + tabBarLeaf->w - 20.0f * s)
//					{
//						tabBarLeaf->tabScrollOffset += 60.0f * s;
//						return true;
//					}
//				}
//
//				const void* target = tabBarLeaf;
//				if (doubleClick && target == m_LastClickTarget)
//				{
//					ToggleMaximize(tabBarLeaf);
//					m_LastClickTime = 0;
//					m_LastClickTarget = nullptr;
//					return true;
//				}
//				m_LastClickTime = now;
//				m_LastClickX = mx;
//				m_LastClickY = my;
//				m_LastClickTarget = target;
//				return true;
//			}
//
//			m_TabDragCandidate = nullptr;
//			m_TabDragSourceLeaf = nullptr;
//			m_TabDragSourceIndex = -1;
//			m_IsDraggingTab = false;
//
//			uiWindow* hitWindow = nullptr;
//			bool hitOnTitleBar = false;
//			for (auto it = m_FloatingWindows.rbegin(); it != m_FloatingWindows.rend(); ++it)
//			{
//				uiWindow* w = *it;
//				if (!w || !w->IsVisible()) continue;
//				if (mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
//				{
//					hitWindow = w;
//					hitOnTitleBar = (my <= w->m_RectY + 30.0f * s);
//					break;
//				}
//			}
//			if (!hitWindow && m_Root)
//			{
//				std::function<void(DockNode*)> rec = [&](DockNode* n)
//					{
//						if (!n || hitWindow) return;
//						if (n->IsLeaf()) {
//							uiWindow* w = FindWindow(n);
//							if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
//							{
//								hitWindow = w;
//								hitOnTitleBar = (my <= w->m_RectY + 30.0f * s);
//							}
//							return;
//						}
//						rec(n->a.get()); rec(n->b.get());
//					};
//				rec(m_Root.get());
//			}
//
//			if (hitWindow)
//			{
//				if (doubleClick && hitOnTitleBar && hitWindow == m_LastClickTarget)
//				{
//					if (hitWindow->IsFloating())
//					{
//						float relX = 0, relY = 0;
//						DockNode* target = HitTestLeaf(mx, my, relX, relY);
//						if (!target) target = m_Root.get();
//						if (target)
//						{
//							if (target->reserved) { target->reserved = false; target->tabs.push_back(hitWindow); target->activeTab = 0; }
//							else { target->tabs.push_back(hitWindow); target->activeTab = (int)target->tabs.size() - 1; }
//							hitWindow->SetDocked(true);
//							hitWindow->SetFloating(false);
//							auto it2 = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), hitWindow);
//							if (it2 != m_FloatingWindows.end()) m_FloatingWindows.erase(it2);
//							RebuildLayout();
//						}
//					}
//					else
//					{
//						hitWindow->m_RectWidth = 600.0f * s;
//						hitWindow->m_RectHeight = 400.0f * s;
//						hitWindow->m_RectX = m_MainX + m_MainW * 0.5f - 300.0f * s;
//						hitWindow->m_RectY = m_MainY + m_MainH * 0.5f - 200.0f * s;
//						FloatWindow(hitWindow);
//						RebuildLayout();
//					}
//					m_LastClickTime = 0;
//					m_LastClickTarget = nullptr;
//					return true;
//				}
//
//				if (hitWindow->IsDocked() && hitOnTitleBar && !m_DraggingWindow)
//				{
//					hitWindow->StartDrag(mx, my);
//					m_LastClickTime = now;
//					m_LastClickX = mx;
//					m_LastClickY = my;
//					m_LastClickTarget = hitWindow;
//					return true;
//				}
//
//				SetFocusedWindow(hitWindow);
//				m_LastClickTime = now;
//				m_LastClickX = mx;
//				m_LastClickY = my;
//				m_LastClickTarget = hitWindow;
//				return false;
//			}
//
//			SetFocusedWindow(nullptr);
//			m_LastClickTime = now;
//			m_LastClickX = mx;
//			m_LastClickY = my;
//			m_LastClickTarget = nullptr;
//			return false;
//		}
//
//		if (event.GetEventType() == EventType::MouseMoved)
//		{
//			auto& e = static_cast<MouseMovedEvent&>(event);
//
//			if (m_DraggingWindow)
//			{
//				ComputeDragPreview(e.GetX(), e.GetY());
//				return false;
//			}
//
//			if (m_TabDragCandidate && !m_IsDraggingTab)
//			{
//				const float dx = e.GetX() - m_TabDragStartX;
//				const float dy = e.GetY() - m_TabDragStartY;
//				m_TabDragCurrentX = e.GetX();
//
//				if (dx * dx + dy * dy > kTabDragThresholdSq * s * s)
//				{
//					const bool stillInTabBar = (std::abs(dy) < kTabReorderMaxDist * s && m_TabDragSourceLeaf && e.GetY() >= m_TabDragSourceLeaf->y && e.GetY() <= m_TabDragSourceLeaf->y + tabBarH && e.GetX() >= m_TabDragSourceLeaf->x && e.GetX() <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);
//
//					if (stillInTabBar)
//					{
//						m_IsDraggingTab = true;
//						return true;
//					}
//					else
//					{
//						uiWindow* w = m_TabDragCandidate;
//						m_TabDragCandidate = nullptr;
//						m_TabDragSourceLeaf = nullptr;
//						m_TabDragSourceIndex = -1;
//						m_IsDraggingTab = true;
//
//						DockNode* leaf = FindLeaf(w);
//						if (leaf)
//						{
//							auto it = std::find(leaf->tabs.begin(), leaf->tabs.end(), w);
//							if (it != leaf->tabs.end()) leaf->tabs.erase(it);
//							if (leaf->activeTab >= (int)leaf->tabs.size())
//								leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
//						}
//						FloatWindow(w);
//						w->m_RectWidth = std::max(400.0f * s, w->m_RectWidth);
//						w->m_RectHeight = std::max(300.0f * s, w->m_RectHeight);
//						w->StartDrag(e.GetX() - w->m_RectWidth * 0.5f, e.GetY() - 15.0f * s);
//						RebuildLayout();
//						return true;
//					}
//				}
//
//				if (m_TabDragSourceLeaf)
//				{
//					const bool inTabBar = (e.GetY() >= m_TabDragSourceLeaf->y && e.GetY() <= m_TabDragSourceLeaf->y + tabBarH && e.GetX() >= m_TabDragSourceLeaf->x && e.GetX() <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);
//					if (inTabBar) return true;
//				}
//				return false;
//			}
//			return false;
//		}
//
//		if (event.GetEventType() == EventType::MouseButtonReleased)
//		{
//			auto& e = static_cast<MouseButtonReleasedEvent&>(event);
//			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
//
//			if (m_DraggingWindow)
//			{
//				uiWindow* win = m_DraggingWindow;
//				m_IsDraggingTab = false;
//				win->EndDrag(e.GetMouseX(), e.GetMouseY());
//				return true;
//			}
//
//			if (m_TabDragCandidate || m_IsDraggingTab)
//			{
//				if (m_IsDraggingTab && m_TabDragSourceLeaf && m_TabDragSourceIndex >= 0)
//				{
//					DockNode* leaf = m_TabDragSourceLeaf;
//					float totalW = CalcTabBarTotalWidth(*leaf, 1.0f);
//					float shrink = 1.0f;
//					if (totalW > leaf->w) { totalW = CalcTabBarTotalWidth(*leaf, 0.9f); shrink = 0.9f; }
//					if (totalW > leaf->w) { totalW = CalcTabBarTotalWidth(*leaf, 0.7f); shrink = 0.7f; }
//
//					const bool needScroll = (totalW > leaf->w - 4.0f * s);
//					const float contentLeft = leaf->x + (needScroll ? 20.0f * s : 0.0f);
//
//					const float localX = e.GetMouseX() - contentLeft + leaf->tabScrollOffset;
//					int targetIdx = FindTabIndexAtX(*leaf, localX, shrink);
//					if (targetIdx >= 0 && targetIdx != m_TabDragSourceIndex)
//					{
//						const float tabW = CalcTabWidth(*leaf, targetIdx, shrink);
//						float tabLeftLocal = 0;
//						for (int i = 0; i < targetIdx; ++i) tabLeftLocal += CalcTabWidth(*leaf, i, shrink);
//						if (localX > tabLeftLocal + tabW * 0.5f && targetIdx + 1 < (int)leaf->tabs.size())
//							targetIdx += 1;
//
//						ReorderTab(leaf, m_TabDragSourceIndex, targetIdx);
//					}
//				}
//
//				else if (m_TabDragCandidate)
//				{
//					TabHitInfo hit = HitTestTab(e.GetMouseX(), e.GetMouseY());
//					if (hit.leaf && hit.tabIndex >= 0 && !hit.onCloseBtn)
//					{
//						hit.leaf->activeTab = hit.tabIndex;
//						RebuildLayout();
//					}
//				}
//
//				m_TabDragCandidate = nullptr;
//				m_TabDragSourceLeaf = nullptr;
//				m_TabDragSourceIndex = -1;
//				m_IsDraggingTab = false;
//
//				return false;
//			}
//
//			return false;
//		}
//
//		return false;
//	}
//
//	void DockSystem::RegisterWindow(const std::string& name, uiWindow* window)
//	{
//		if (!window) return;
//		m_WindowRegistry[name] = window;
//		m_WindowNames[window] = name;
//	}
//
//	void DockSystem::UnregisterWindow(uiWindow* window)
//	{
//		if (!window) return;
//		auto it = m_WindowNames.find(window);
//		if (it != m_WindowNames.end())
//		{
//			m_WindowRegistry.erase(it->second);
//			m_WindowNames.erase(it);
//		}
//	}
//
//	uiWindow* DockSystem::FindWindowByName(const std::string& name) const
//	{
//		auto it = m_WindowRegistry.find(name);
//		return it != m_WindowRegistry.end() ? it->second : nullptr;
//	}
//
//	std::string DockSystem::WindowName(uiWindow* window) const
//	{
//		auto it = m_WindowNames.find(window);
//		return it != m_WindowNames.end() ? it->second : std::string();
//	}
//
//	nlohmann::json DockSystem::SerializeNode(const DockNode* node) const
//	{
//		nlohmann::json j;
//		if (!node) return j;
//
//		if (node->IsLeaf())
//		{
//			j["type"] = "leaf";
//			if (node->reserved) j["reserved"] = true;
//			else
//			{
//				nlohmann::json tabs = nlohmann::json::array();
//				for (auto* w : node->tabs)
//				{
//					const std::string name = WindowName(w);
//					if (!name.empty()) tabs.push_back(name);
//				}
//				j["tabs"] = tabs;
//				j["activeTab"] = node->activeTab;
//			}
//			if (node->collapsed) j["collapsed"] = true;
//		}
//		else
//		{
//			j["type"] = "split";
//			j["horizontal"] = node->horizontal;
//			j["ratio"] = node->ratio;
//			j["a"] = SerializeNode(node->a.get());
//			j["b"] = SerializeNode(node->b.get());
//		}
//		return j;
//	}
//
//	void DockSystem::SaveLayout(const std::filesystem::path& path) const
//	{
//		if (!m_Root) return;
//
//		nlohmann::json root;
//		root["version"] = 3;
//		root["root"] = SerializeNode(m_Root.get());
//
//		nlohmann::json pinned = nlohmann::json::array();
//		std::function<void(DockNode*)> rec = [&](DockNode* n)
//			{
//				if (!n) return;
//				if (n->IsLeaf())
//				{
//					for (auto* w : n->tabs) if (w->m_IsPinned)
//					{
//						const std::string name = WindowName(w);
//						if (!name.empty()) pinned.push_back(name);
//					}
//					return;
//				}
//				rec(n->a.get()); rec(n->b.get());
//			};
//		if (m_Root) rec(m_Root.get());
//		root["pinned"] = pinned;
//
//		if (m_MaximizedLeaf && !m_MaximizedLeaf->tabs.empty())
//			root["maximized"] = WindowName(m_MaximizedLeaf->tabs[0]);
//		else root["maximized"] = nullptr;
//
//		if (m_FocusedWindow) root["focused"] = WindowName(m_FocusedWindow);
//		else root["focused"] = nullptr;
//
//		nlohmann::json floating = nlohmann::json::array();
//		for (auto* w : m_FloatingWindows)
//		{
//			if (!w) continue;
//			const std::string name = WindowName(w);
//			if (name.empty()) continue;
//			nlohmann::json f;
//			f["name"] = name;
//			f["x"] = w->m_RectX; f["y"] = w->m_RectY;
//			f["w"] = w->m_RectWidth; f["h"] = w->m_RectHeight;
//			floating.push_back(f);
//		}
//		root["floating"] = floating;
//
//		std::error_code ec;
//		std::filesystem::create_directories(path.parent_path(), ec);
//		std::ofstream file(path);
//		if (!file) return;
//		file << root.dump(4);
//	}
//
//	std::unique_ptr<DockNode> DockSystem::DeserializeNode(const nlohmann::json& j)
//	{
//		if (!j.contains("type")) return nullptr;
//
//		auto node = std::make_unique<DockNode>();
//		const std::string type = j["type"].get<std::string>();
//
//		if (type == "leaf")
//		{
//			node->type = DockNode::Type::Leaf;
//			node->reserved = j.value("reserved", false);
//			node->collapsed = j.value("collapsed", false);
//
//			if (!node->reserved && j.contains("tabs"))
//			{
//				for (const auto& tabName : j["tabs"])
//				{
//					uiWindow* w = FindWindowByName(tabName.get<std::string>());
//					if (w)
//					{
//						node->tabs.push_back(w);
//						w->SetDocked(true);
//						w->SetFloating(false);
//					}
//				}
//				node->activeTab = std::clamp(j.value("activeTab", 0), 0, std::max(0, (int)node->tabs.size() - 1));
//			}
//		}
//		else if (type == "split")
//		{
//			node->type = DockNode::Type::Split;
//			node->horizontal = j.value("horizontal", true);
//			node->ratio = std::clamp(j.value("ratio", 0.5f), 0.1f, 0.9f);
//
//			if (j.contains("a")) node->a = DeserializeNode(j["a"]);
//			if (j.contains("b")) node->b = DeserializeNode(j["b"]);
//
//			if (!node->a && !node->b) return nullptr;
//			if (!node->a) return std::move(node->b);
//			if (!node->b) return std::move(node->a);
//		}
//
//		return node;
//	}
//
//	bool DockSystem::LoadLayout(const std::filesystem::path& path)
//	{
//		std::ifstream file(path);
//		if (!file) return false;
//
//		nlohmann::json j;
//		try { file >> j; }
//		catch (...) { return false; }
//
//		if (!j.contains("root")) return false;
//
//		auto newRoot = DeserializeNode(j["root"]);
//		if (!newRoot) return false;
//
//		m_Root = std::move(newRoot);
//		m_MaximizedLeaf = nullptr;
//		m_FocusedWindow = nullptr;
//
//		if (j.contains("pinned") && j["pinned"].is_array())
//		{
//			for (const auto& n : j["pinned"])
//			{
//				uiWindow* w = FindWindowByName(n.get<std::string>());
//				if (w) w->m_IsPinned = true;
//			}
//			std::vector<DockNode*> leaves;
//			CollectLeaves(m_Root.get(), leaves);
//			for (auto* l : leaves) SortTabsByPinned(*l);
//		}
//
//		m_FloatingWindows.clear();
//		if (j.contains("floating") && j["floating"].is_array())
//		{
//			for (const auto& f : j["floating"])
//			{
//				const std::string name = f.value("name", "");
//				uiWindow* w = FindWindowByName(name);
//				if (!w) continue;
//				w->m_RectX = f.value("x", 100.0f * m_DpiScale);
//				w->m_RectY = f.value("y", 100.0f * m_DpiScale);
//				w->m_RectWidth = f.value("w", 400.0f * m_DpiScale);
//				w->m_RectHeight = f.value("h", 300.0f * m_DpiScale);
//				w->SetDocked(false);
//				w->SetFloating(true);
//				m_FloatingWindows.push_back(w);
//			}
//		}
//
//		if (j.contains("maximized") && !j["maximized"].is_null())
//		{
//			const std::string mn = j["maximized"].get<std::string>();
//			uiWindow* mw = FindWindowByName(mn);
//			if (mw && mw->IsVisible())
//			{
//				DockNode* leaf = FindLeaf(mw);
//				if (leaf) m_MaximizedLeaf = leaf;
//			}
//		}
//
//		if (j.contains("focused") && !j["focused"].is_null())
//		{
//			const std::string fn = j["focused"].get<std::string>();
//			uiWindow* fw = FindWindowByName(fn);
//			if (fw) SetFocusedWindow(fw);
//		}
//
//		RebuildLayout(true);
//		return true;
//	}
//
//	void DockSystem::DrawIndicator(float leafCx, float leafCy, float mx, float my)
//	{
//		DropZone zone = DropZone::None;
//		switch (HitTestIndicator(leafCx, leafCy, mx, my))
//		{
//		case IndicatorBtn::Center:	zone = DropZone::Center; break;
//		case IndicatorBtn::Up:		zone = DropZone::Up;     break;
//		case IndicatorBtn::Down:	zone = DropZone::Down;   break;
//		case IndicatorBtn::Left:	zone = DropZone::Left;   break;
//		case IndicatorBtn::Right:	zone = DropZone::Right;  break;
//		default:					zone = DropZone::None;   break;
//		}
//		m_Indicator.Draw(leafCx, leafCy, zone, kIndicatorBtnSize * m_DpiScale, kIndicatorBtnGap * m_DpiScale);
//	}
//
//}
#include <fxpch.h>
#include "DockSystem.h"
#include "uiWindow.h"
#include "TextRenderer.h"
#include "MouseCircle.h"
#include "PopupMenu.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "../CodeEditor/CodeEditor.h"
#include <GLFW/glfw3.h>
#include <cmath>

namespace Frostnux {

	float DockSystem::s_DockSpacing = 7.0f;

	namespace {
		constexpr float kTabBarH = 30.0f;
		constexpr float kTabPadX = 12.0f;
		constexpr float kTabMinPadX = 4.0f;
		constexpr float kTabCloseSize = 14.0f;
		constexpr float kEdgeThreshold = 0.22f;
		constexpr float kSplitterHitW = 6.0f;
		constexpr double kDoubleClickTime = 0.35;
		constexpr float kDoubleClickDistSq = 100.0f;
		constexpr float kTabDragThresholdSq = 25.0f;
		constexpr float kTabReorderMaxDist = 60.0f;
		constexpr float kSplitterMinPx = 120.0f;
		constexpr float kCollapsedSize = 30.0f;
		constexpr float kAutoHideWidth = 30.0f;
		constexpr float kAutoHideExpandedSize = 280.0f;
		constexpr float kIndicatorBtnSize = 40.0f;
		constexpr float kIndicatorBtnGap = 4.0f;
		constexpr float kIndicatorTotalSize = kIndicatorBtnSize * 3 + kIndicatorBtnGap * 2;
		constexpr float kDropArrowW = 20.0f;
	}

	DockSystem& DockSystem::Get()
	{
		static DockSystem instance;
		return instance;
	}

	void DockSystem::SetDpiScale(float scale)
	{
		if (scale <= 0.0f) scale = 1.0f;
		if (m_DpiScale == scale) return;
		m_DpiScale = scale;
		if (m_Initialized) RebuildLayout(true);
	}

	void DockSystem::Initialize(float x, float y, float w, float h)
	{
		m_MainX = x; m_MainY = y; m_MainW = w; m_MainH = h;
		m_Initialized = true;
		RebuildLayout(true);
	}

	void DockSystem::Update(float dt)
	{
		GLFWwindow* win = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
		if (win)
		{
			double mx, my;
			glfwGetCursorPos(win, &mx, &my);
			m_LastMouseX = (float)mx;
			m_LastMouseY = (float)my;
		}

		if (!m_Root) return;

		bool needRebuild = false;
		const float s = m_DpiScale;
		const float narrowW = kAutoHideWidth * s;
		const float expandedW = kAutoHideExpandedSize * s;

		std::function<void(DockNode*)> checkAutoHide = [&](DockNode* n)
			{
				if (!n) return;
				if (n->IsLeaf() && n->autoHidden)
				{
					if (!n->autoHideExpanded)
					{
						if (m_LastMouseX >= n->x && m_LastMouseX <= n->x + narrowW &&
							m_LastMouseY >= n->y && m_LastMouseY <= n->y + n->h)
						{
							n->autoHideExpanded = true;
							needRebuild = true;
						}
					}
					else
					{
						if (!(m_LastMouseX >= n->x && m_LastMouseX <= n->x + expandedW &&
							m_LastMouseY >= n->y && m_LastMouseY <= n->y + n->h))
						{
							n->autoHideExpanded = false;
							needRebuild = true;
						}
					}
					return;
				}
				checkAutoHide(n->a.get());
				checkAutoHide(n->b.get());
			};
		checkAutoHide(m_Root.get());

		if (needRebuild)
		{
			m_InstantLayout = false;
			LayoutNode(*m_Root, m_MainX, m_MainY, m_MainW, m_MainH);
		}

		const float k = std::min(1.0f, dt * 15.0f);
		if (k < 0.99f)
		{
			std::function<void(DockNode*)> rec = [&](DockNode* n)
				{
					if (!n) return;
					n->x += (n->targetX - n->x) * k;
					n->y += (n->targetY - n->y) * k;
					n->w += (n->targetW - n->w) * k;
					n->h += (n->targetH - n->h) * k;
					if (n->IsLeaf()) return;
					rec(n->a.get()); rec(n->b.get());
				};
			rec(m_Root.get());
		}
		else
		{
			std::function<void(DockNode*)> snap = [&](DockNode* n)
				{
					if (!n) return;
					n->x = n->targetX; n->y = n->targetY;
					n->w = n->targetW; n->h = n->targetH;
					if (n->IsLeaf()) return;
					snap(n->a.get()); snap(n->b.get());
				};
			snap(m_Root.get());
		}
		SyncWindowsToLeaves();
	}

	void DockSystem::SetRootWindow(uiWindow* window)
	{
		m_Root = std::make_unique<DockNode>();
		m_Root->type = DockNode::Type::Leaf;
		m_Root->reserved = false;
		if (window) m_Root->tabs.push_back(window);
		RebuildLayout(true);
	}

	void DockSystem::AddAsTab(uiWindow* target, uiWindow* newWindow)
	{
		if (!newWindow) return;
		DockNode* leaf = FindLeaf(target);
		if (!leaf) return;

		DockNode* oldLeaf = FindLeaf(newWindow);
		if (oldLeaf && oldLeaf != leaf)
		{
			auto it = std::find(oldLeaf->tabs.begin(), oldLeaf->tabs.end(), newWindow);
			if (it != oldLeaf->tabs.end()) oldLeaf->tabs.erase(it);
			if (oldLeaf->activeTab >= (int)oldLeaf->tabs.size())
				oldLeaf->activeTab = std::max(0, (int)oldLeaf->tabs.size() - 1);
			if (oldLeaf->tabs.empty()) FloatWindow(nullptr);
		}

		if (std::find(leaf->tabs.begin(), leaf->tabs.end(), newWindow) == leaf->tabs.end())
		{
			leaf->tabs.push_back(newWindow);
			leaf->activeTab = (int)leaf->tabs.size() - 1;
			SortTabsByPinned(*leaf);
		}

		newWindow->SetDocked(true);
		newWindow->SetFloating(false);
		auto fit = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), newWindow);
		if (fit != m_FloatingWindows.end()) m_FloatingWindows.erase(fit);

		RebuildLayout();
	}

	void DockSystem::SplitWindow(uiWindow* target, uiWindow* newWindow, DockSplitSide side, float newWindowShare)
	{
		DockNode* leaf = FindLeaf(target);
		if (!leaf) { SetRootWindow(newWindow); return; }
		SplitWindowAtLeaf(leaf, newWindow, side, newWindowShare);
	}

	void DockSystem::SplitWindowAtLeaf(DockNode* leaf, uiWindow* newWindow, DockSplitSide side, float newWindowShare)
	{
		if (!leaf || !newWindow) return;

		DockNode* oldLeaf = FindLeaf(newWindow);
		if (oldLeaf && oldLeaf != leaf)
		{
			auto it = std::find(oldLeaf->tabs.begin(), oldLeaf->tabs.end(), newWindow);
			if (it != oldLeaf->tabs.end()) oldLeaf->tabs.erase(it);
			if (oldLeaf->activeTab >= (int)oldLeaf->tabs.size())
				oldLeaf->activeTab = std::max(0, (int)oldLeaf->tabs.size() - 1);
		}

		auto newSplit = std::make_unique<DockNode>();
		newSplit->type = DockNode::Type::Split;
		newSplit->horizontal = (side == DockSplitSide::Left || side == DockSplitSide::Right);

		const bool newFirst = (side == DockSplitSide::Left || side == DockSplitSide::Top);
		newWindowShare = std::clamp(newWindowShare, 0.05f, 0.95f);
		newSplit->ratio = newFirst ? newWindowShare : (1.0f - newWindowShare);

		auto newLeaf = std::make_unique<DockNode>();
		newLeaf->type = DockNode::Type::Leaf;
		newLeaf->tabs.push_back(newWindow);

		auto keepLeaf = std::make_unique<DockNode>();
		keepLeaf->type = DockNode::Type::Leaf;
		keepLeaf->tabs = leaf->tabs;
		keepLeaf->activeTab = leaf->activeTab;
		keepLeaf->reserved = leaf->reserved;

		if (newFirst)
		{
			newSplit->a = std::move(newLeaf);
			newSplit->b = std::move(keepLeaf);
		}
		else
		{
			newSplit->a = std::move(keepLeaf);
			newSplit->b = std::move(newLeaf);
		}

		DockNode* parent = FindParent(leaf);
		if (parent == nullptr)
			m_Root = std::move(newSplit);
		else
		{
			if (parent->a.get() == leaf)	parent->a = std::move(newSplit);
			else							parent->b = std::move(newSplit);
		}

		newWindow->SetDocked(true);
		newWindow->SetFloating(false);

		RebuildLayout();
	}

	//void DockSystem::FloatWindow(uiWindow* window)
	//{
	//	if (window)
	//	{
	//		DockNode* leaf = FindLeaf(window);
	//		if (leaf)
	//		{
	//			auto it = std::find(leaf->tabs.begin(), leaf->tabs.end(), window);
	//			if (it != leaf->tabs.end()) leaf->tabs.erase(it);
	//			if (leaf->activeTab >= (int)leaf->tabs.size())
	//				leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);

	//			if (std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window) == m_FloatingWindows.end())
	//				m_FloatingWindows.push_back(window);

	//			window->SetDocked(false);
	//			window->SetFloating(true);
	//			window->SetShowTitleBar(true);
	//		}
	//	}

	//	std::function<void(DockNode*)> pruneEmpty = [&](DockNode* n)
	//		{
	//			if (!n || n->IsLeaf()) return;
	//			pruneEmpty(n->a.get());
	//			pruneEmpty(n->b.get());

	//			auto isDeadLeaf = [](DockNode* leaf)
	//				{
	//					return leaf && leaf->IsLeaf() && leaf->tabs.empty() && !leaf->reserved;
	//				};

	//			if (isDeadLeaf(n->a.get()) && n->b)
	//			{
	//				auto keep = std::move(n->b);
	//				n->type = keep->type;
	//				n->horizontal = keep->horizontal;
	//				n->ratio = keep->ratio;
	//				n->tabs = std::move(keep->tabs);
	//				n->activeTab = keep->activeTab;
	//				n->reserved = keep->reserved;
	//				n->collapsed = keep->collapsed;
	//				n->autoHidden = keep->autoHidden;
	//				n->autoHideExpanded = keep->autoHideExpanded;
	//				n->a = std::move(keep->a);
	//				n->b = std::move(keep->b);
	//			}
	//			else if (isDeadLeaf(n->b.get()) && n->a)
	//			{
	//				auto keep = std::move(n->a);
	//				n->type = keep->type;
	//				n->horizontal = keep->horizontal;
	//				n->ratio = keep->ratio;
	//				n->tabs = std::move(keep->tabs);
	//				n->activeTab = keep->activeTab;
	//				n->reserved = keep->reserved;
	//				n->collapsed = keep->collapsed;
	//				n->autoHidden = keep->autoHidden;
	//				n->autoHideExpanded = keep->autoHideExpanded;
	//				n->a = std::move(keep->a);
	//				n->b = std::move(keep->b);
	//			}
	//		};
	//	if (m_Root && !m_Root->IsLeaf()) pruneEmpty(m_Root.get());

	//	RebuildLayout();
	//}
	void DockSystem::FloatWindow(uiWindow* window)
	{
		if (!window) return;

		DockNode* leaf = FindLeaf(window);
		if (leaf)
		{
			auto it = std::find(leaf->tabs.begin(), leaf->tabs.end(), window);
			if (it != leaf->tabs.end()) leaf->tabs.erase(it);
			if (leaf->activeTab >= (int)leaf->tabs.size())
				leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
		}

		if (std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window) == m_FloatingWindows.end())
			m_FloatingWindows.push_back(window);

		window->SetDocked(false);
		window->SetFloating(true);
		window->SetShowTitleBar(true);

		std::function<void(DockNode*)> pruneEmpty = [&](DockNode* n)
			{
				if (!n || n->IsLeaf()) return;
				pruneEmpty(n->a.get());
				pruneEmpty(n->b.get());

				auto isDeadLeaf = [](DockNode* leaf)
					{
						return leaf && leaf->IsLeaf() && leaf->tabs.empty() && !leaf->reserved;
					};

				if (isDeadLeaf(n->a.get()) && n->b)
				{
					auto keep = std::move(n->b);
					n->type = keep->type;
					n->horizontal = keep->horizontal;
					n->ratio = keep->ratio;
					n->tabs = std::move(keep->tabs);
					n->activeTab = keep->activeTab;
					n->reserved = keep->reserved;
					n->collapsed = keep->collapsed;
					n->autoHidden = keep->autoHidden;
					n->autoHideExpanded = keep->autoHideExpanded;
					n->a = std::move(keep->a);
					n->b = std::move(keep->b);
				}
				else if (isDeadLeaf(n->b.get()) && n->a)
				{
					auto keep = std::move(n->a);
					n->type = keep->type;
					n->horizontal = keep->horizontal;
					n->ratio = keep->ratio;
					n->tabs = std::move(keep->tabs);
					n->activeTab = keep->activeTab;
					n->reserved = keep->reserved;
					n->collapsed = keep->collapsed;
					n->autoHidden = keep->autoHidden;
					n->autoHideExpanded = keep->autoHideExpanded;
					n->a = std::move(keep->a);
					n->b = std::move(keep->b);
				}
			};
		if (m_Root && !m_Root->IsLeaf()) pruneEmpty(m_Root.get());

		RebuildLayout();
	}

	void DockSystem::ActivateTab(uiWindow* window)
	{
		DockNode* leaf = FindLeaf(window);
		if (!leaf) return;
		for (int i = 0; i < (int)leaf->tabs.size(); ++i)
			if (leaf->tabs[i] == window) { leaf->activeTab = i; break; }
		RebuildLayout();
	}

	void DockSystem::DockWindow(uiWindow* window, DockRegion region)
	{
		if (!window) return;

		if (!m_Root)
		{
			auto centerLeaf = std::make_unique<DockNode>();
			centerLeaf->type = DockNode::Type::Leaf;
			centerLeaf->reserved = true;
			m_Root = std::move(centerLeaf);
		}

		DockNode* reference = nullptr;
		{
			std::vector<DockNode*> leaves;
			CollectLeaves(m_Root.get(), leaves);
			for (auto* l : leaves)
				if (l->reserved) { reference = l; break; }
			if (!reference)
				for (auto* l : leaves)
					if (!l->tabs.empty()) { reference = l; break; }
			if (!reference && !leaves.empty()) reference = leaves[0];
		}
		if (!reference) return;

		switch (region)
		{
		case DockRegion::Center:
			if (reference->reserved)
			{
				reference->reserved = false;
				reference->tabs.push_back(window);
				reference->activeTab = 0;
			}
			else
			{
				reference->tabs.push_back(window);
				reference->activeTab = (int)reference->tabs.size() - 1;
			}
			window->SetDocked(true);
			window->SetFloating(false);
			break;

		case DockRegion::Left:
			SplitWindowAtLeaf(reference, window, DockSplitSide::Left, 0.20f);
			break;
		case DockRegion::Right:
			SplitWindowAtLeaf(reference, window, DockSplitSide::Right, 0.20f);
			break;
		case DockRegion::Bottom:
			SplitWindowAtLeaf(reference, window, DockSplitSide::Bottom, 0.28f);
			break;
		case DockRegion::Top:
			SplitWindowAtLeaf(reference, window, DockSplitSide::Top, 0.25f);
			break;
		default:
			return;
		}
		auto it = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
		if (it != m_FloatingWindows.end()) m_FloatingWindows.erase(it);

		RebuildLayout();
	}

	void DockSystem::UndockWindow(uiWindow* window)
	{
		FloatWindow(window);
	}

	DockNode* DockSystem::FindLeaf(uiWindow* window)
	{
		if (!m_Root) return nullptr;
		std::function<DockNode* (DockNode*)> rec = [&](DockNode* n) -> DockNode*
			{
				if (!n) return nullptr;
				if (n->IsLeaf())
				{
					for (auto* w : n->tabs) if (w == window) return n;
					return nullptr;
				}
				if (auto r = rec(n->a.get())) return r;
				return rec(n->b.get());
			};
		return rec(m_Root.get());
	}

	DockNode* DockSystem::FindParent(DockNode* target, DockNode* start)
	{
		if (!m_Root) return nullptr;
		DockNode* root = start ? start : m_Root.get();
		std::function<DockNode* (DockNode*)> rec = [&](DockNode* n) -> DockNode*
			{
				if (!n || n->IsLeaf()) return nullptr;
				if (n->a.get() == target || n->b.get() == target) return n;
				if (auto r = rec(n->a.get())) return r;
				return rec(n->b.get());
			};
		return rec(root);
	}

	void DockSystem::CollectLeaves(DockNode* node, std::vector<DockNode*>& out)
	{
		if (!node) return;
		if (node->IsLeaf()) { out.push_back(node); return; }
		CollectLeaves(node->a.get(), out);
		CollectLeaves(node->b.get(), out);
	}

	uiWindow* DockSystem::FindWindow(DockNode* leaf) const
	{
		if (!leaf || !leaf->IsLeaf() || leaf->tabs.empty()) return nullptr;
		const int idx = std::clamp(leaf->activeTab, 0, (int)leaf->tabs.size() - 1);
		return leaf->tabs[idx];
	}

	void DockSystem::RebuildLayout(bool instant)
	{
		if (!m_Root) return;

		if (m_MaximizedLeaf)
		{
			bool found = false;
			std::function<void(DockNode*)> check = [&](DockNode* n)
				{
					if (!n || found) return;
					if (n == m_MaximizedLeaf) { found = true; return; }
					if (!n->IsLeaf()) { check(n->a.get()); check(n->b.get()); }
				};
			check(m_Root.get());
			if (!found) m_MaximizedLeaf = nullptr;
		}

		m_InstantLayout = instant;
		LayoutNode(*m_Root, m_MainX, m_MainY, m_MainW, m_MainH);

		if (instant)
		{
			std::function<void(DockNode*)> snap = [&](DockNode* n)
				{
					if (!n) return;
					n->x = n->targetX; n->y = n->targetY;
					n->w = n->targetW; n->h = n->targetH;
					if (n->IsLeaf()) return;
					snap(n->a.get()); snap(n->b.get());
				};
			snap(m_Root.get());
		}

		SyncWindowsToLeaves();

		m_CenterX = m_MainX; m_CenterY = m_MainY;
		m_CenterW = m_MainW; m_CenterH = m_MainH;

		std::function<void(DockNode*)> findCenter = [&](DockNode* n)
			{
				if (!n) return;
				if (n->IsLeaf())
				{
					if (n->reserved)
					{
						m_CenterX = n->targetX;
						m_CenterY = n->targetY;
						m_CenterW = n->targetW;
						m_CenterH = n->targetH;
					}
					return;
				}
				findCenter(n->a.get());
				findCenter(n->b.get());
			};
		findCenter(m_Root.get());
	}

	void DockSystem::LayoutNode(DockNode& node, float x, float y, float w, float h)
	{
		if (m_MaximizedLeaf)
		{
			if (node.IsLeaf())
			{
				if (&node == m_MaximizedLeaf)
				{
					node.targetX = x; node.targetY = y;
					node.targetW = w; node.targetH = h;
				}
				else
				{
					node.targetX = x; node.targetY = y;
					node.targetW = 1.0f; node.targetH = 1.0f;
				}
				if (m_InstantLayout) { node.x = node.targetX; node.y = node.targetY; node.w = node.targetW; node.h = node.targetH; }
				return;
			}
			LayoutNode(*node.a, x, y, w, h);
			LayoutNode(*node.b, x, y, w, h);
			return;
		}

		node.targetX = x; node.targetY = y;
		node.targetW = w; node.targetH = h;
		if (m_InstantLayout) { node.x = x; node.y = y; node.w = w; node.h = h; }

		if (node.IsLeaf()) return;

		const float spacing = s_DockSpacing;
		const float collapsedSize = kCollapsedSize * m_DpiScale;
		const float autoHideNarrow = kAutoHideWidth * m_DpiScale;
		const float autoHideExpanded = kAutoHideExpandedSize * m_DpiScale;

		if (node.horizontal)
		{
			const float totalW = std::max(0.0f, w - spacing);
			float aw, bw;

			if (node.a->IsLeaf() && node.a->collapsed)
			{
				aw = collapsedSize;
				bw = totalW - aw;
			}
			else if (node.b->IsLeaf() && node.b->collapsed)
			{
				bw = collapsedSize;
				aw = totalW - bw;
			}
			else if (node.a->IsLeaf() && node.a->autoHidden)
			{
				aw = node.a->autoHideExpanded ? autoHideExpanded : autoHideNarrow;
				bw = totalW - aw;
			}
			else if (node.b->IsLeaf() && node.b->autoHidden)
			{
				bw = node.b->autoHideExpanded ? autoHideExpanded : autoHideNarrow;
				aw = totalW - bw;
			}
			else
			{
				aw = totalW * node.ratio;
				bw = totalW - aw;
			}

			LayoutNode(*node.a, x, y, aw, h);
			LayoutNode(*node.b, x + aw + spacing, y, bw, h);
		}
		else
		{
			const float totalH = std::max(0.0f, h - spacing);
			float ah, bh;

			if (node.a->IsLeaf() && node.a->collapsed)
			{
				ah = collapsedSize;
				bh = totalH - ah;
			}
			else if (node.b->IsLeaf() && node.b->collapsed)
			{
				bh = collapsedSize;
				ah = totalH - bh;
			}
			else if (node.a->IsLeaf() && node.a->autoHidden)
			{
				ah = node.a->autoHideExpanded ? autoHideExpanded : autoHideNarrow;
				bh = totalH - ah;
			}
			else if (node.b->IsLeaf() && node.b->autoHidden)
			{
				bh = node.b->autoHideExpanded ? autoHideExpanded : autoHideNarrow;
				ah = totalH - bh;
			}
			else
			{
				ah = totalH * node.ratio;
				bh = totalH - ah;
			}

			LayoutNode(*node.a, x, y, w, ah);
			LayoutNode(*node.b, x, y + ah + spacing, w, bh);
		}
	}

	void DockSystem::SyncWindowsToLeaves()
	{
		if (!m_Root) return;
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n) return;
				if (n->IsLeaf())
				{
					if (n->tabs.empty() || n->reserved) return;
					if (n->targetW <= 0.0f || n->targetH <= 0.0f) return;
					if (n->activeTab < 0 || n->activeTab >= (int)n->tabs.size())
						n->activeTab = 0;

					if (n->autoHidden)
					{
						if (n->autoHideExpanded)
						{
							const float tabH = (n->tabs.size() >= 2) ? kTabBarH * m_DpiScale : 0.0f;
							for (auto* w : n->tabs)
							{
								w->SetShowTitleBar(n->tabs.size() == 1);
								w->SetSize(n->targetX, n->targetY + tabH, n->targetW, n->targetH - tabH);
							}
						}
						else
						{
							for (auto* w : n->tabs)
								w->SetSize(n->targetX, n->targetY, 1.0f, 1.0f);
						}
						return;
					}

					const float tabH = (n->tabs.size() >= 2 && !n->collapsed) ? kTabBarH * m_DpiScale : 0.0f;
					for (auto* w : n->tabs)
					{
						w->SetShowTitleBar(n->tabs.size() == 1);
						w->SetSize(n->targetX, n->targetY + tabH, n->targetW, n->targetH - tabH);
					}
					return;
				}
				rec(n->a.get());
				rec(n->b.get());
			};
		rec(m_Root.get());
	}

	void DockSystem::SortTabsByPinned(DockNode& leaf)
	{
		if (leaf.tabs.empty()) return;
		uiWindow* activeWin = (leaf.activeTab >= 0 && leaf.activeTab < (int)leaf.tabs.size()) ? leaf.tabs[leaf.activeTab] : nullptr;

		std::stable_sort(leaf.tabs.begin(), leaf.tabs.end(), [](uiWindow* a, uiWindow* b) {
			return a->m_IsPinned && !b->m_IsPinned;
			});

		if (activeWin)
		{
			for (int i = 0; i < (int)leaf.tabs.size(); ++i)
				if (leaf.tabs[i] == activeWin) { leaf.activeTab = i; break; }
		}
	}

	float DockSystem::CalcTabWidth(DockNode& leaf, int tabIndex, float shrinkScale) const
	{
		if (tabIndex < 0 || tabIndex >= (int)leaf.tabs.size()) return 0.0f;
		const float tw = TextRenderer::Get().GetTextWidth(leaf.tabs[tabIndex]->GetTitle());
		const float padX = (kTabMinPadX + (kTabPadX - kTabMinPadX) * shrinkScale) * m_DpiScale;
		return tw * shrinkScale + padX * 2 + (kTabCloseSize + 8.0f) * m_DpiScale;
	}

	float DockSystem::CalcTabBarTotalWidth(DockNode& leaf, float shrinkScale) const
	{
		float total = 0;
		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
			total += CalcTabWidth(leaf, i, shrinkScale);
		return total;
	}

	int DockSystem::FindTabIndexAtX(DockNode& leaf, float localX, float shrinkScale) const
	{
		float tx = 0;
		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
		{
			const float w = CalcTabWidth(leaf, i, shrinkScale);
			if (localX >= tx && localX <= tx + w) return i;
			tx += w;
		}
		return -1;
	}

	void DockSystem::CloseTab(DockNode* leaf, int tabIndex)
	{
		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;
		uiWindow* w = leaf->tabs[tabIndex];
		w->m_IsVisible = false;
		leaf->tabs.erase(leaf->tabs.begin() + tabIndex);
		if (leaf->activeTab >= (int)leaf->tabs.size())
			leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
		RebuildLayout();
	}

	void DockSystem::PinTab(DockNode* leaf, int tabIndex, bool pin)
	{
		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;
		leaf->tabs[tabIndex]->m_IsPinned = pin;
		SortTabsByPinned(*leaf);
		RebuildLayout();
	}

	void DockSystem::ReorderTab(DockNode* leaf, int from, int to)
	{
		if (!leaf || from < 0 || to < 0) return;
		if (from >= (int)leaf->tabs.size() || to >= (int)leaf->tabs.size()) return;
		if (from == to) return;

		const bool fromPinned = leaf->tabs[from]->m_IsPinned;
		const bool toPinned = leaf->tabs[to]->m_IsPinned;
		if (fromPinned != toPinned) return;

		uiWindow* w = leaf->tabs[from];
		leaf->tabs.erase(leaf->tabs.begin() + from);
		leaf->tabs.insert(leaf->tabs.begin() + to, w);
		leaf->activeTab = to;
		RebuildLayout();
	}

	void DockSystem::ToggleCollapse(DockNode* leaf)
	{
		if (!leaf || !leaf->IsLeaf()) return;
		leaf->collapsed = !leaf->collapsed;
		RebuildLayout();
	}

	void DockSystem::ToggleMaximize(DockNode* leaf)
	{
		if (!leaf || !leaf->IsLeaf()) return;
		m_MaximizedLeaf = (m_MaximizedLeaf == leaf) ? nullptr : leaf;
		RebuildLayout();
	}

	void DockSystem::ToggleAutoHide(DockNode* leaf)
	{
		if (!leaf || !leaf->IsLeaf()) return;
		leaf->autoHidden = !leaf->autoHidden;
		leaf->autoHideExpanded = false;
		RebuildLayout();
	}

	void DockSystem::DrawNode(DockNode& node)
	{
		const float s = m_DpiScale;

		if (node.IsLeaf())
		{
			if (node.reserved && node.tabs.empty()) return;
			if (node.targetW <= 0.0f || node.targetH <= 0.0f) return;
			if (node.targetW < 2.0f && node.targetH < 2.0f) return;

			if (node.autoHidden && !node.autoHideExpanded)
			{
				Renderer2D::DrawQuad(node.x, node.y, node.w, node.h, 0.08f, 0.09f, 0.12f, 1.0f);
				Renderer2D::DrawQuad(node.x, node.y, node.w, 2.0f * s, 0.0f, 0.9f, 1.0f, 0.5f);

				if (!node.tabs.empty())
				{
					std::string title = WindowName(node.tabs[node.activeTab]);
					if (title.empty()) title = node.tabs[node.activeTab]->GetTitle();

					const float ch = TextRenderer::Get().GetTextHeight() + 2.0f * s;
					const float startY = node.y + 12.0f * s;
					for (int i = 0; i < (int)title.size(); i++)
					{
						const float cy = startY + i * ch;
						if (cy + ch > node.y + node.h - 8.0f * s) break;

						std::string c(1, title[i]);
						float cw = TextRenderer::Get().GetTextWidth(c);
						TextRenderer::Get().DrawTextUTF8(c, node.x + (node.w - cw) * 0.5f, cy, 0.85f, 0.85f, 0.85f, 1.0f);
					}
				}
				return;
			}

			if (node.autoHidden && node.autoHideExpanded)
			{
				if (node.tabs.size() >= 2) DrawTabBarForLeaf(node);
				uiWindow* win = FindWindow(&node);
				if (win && win->IsVisible())
				{
					win->DrawContent();
				}
				return;
			}

			if (node.collapsed)
			{
				Renderer2D::DrawQuad(node.x, node.y, node.w, node.h, 0.10f, 0.12f, 0.16f, 1.0f);
				Renderer2D::DrawQuad(node.x, node.y, node.w, 1.0f * s, 0.0f, 0.9f, 1.0f, 0.5f);
				return;
			}

			if (node.tabs.size() >= 2)
				DrawTabBarForLeaf(node);

			uiWindow* win = FindWindow(&node);
			if (win && win->IsVisible())
			{
				win->DrawContent();

				if (win == m_FocusedWindow)
				{
					const float x = win->m_RectX;
					const float y = win->m_RectY;
					const float w = win->m_RectWidth;
					const float h = win->m_RectHeight;
					const Color cyan{ 0.0f, 0.9f, 1.0f, 0.9f };
					const float lw = 1.0f * s;

					Renderer2D::DrawQuad(x, y, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawQuad(x, y + h - lw, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawQuad(x, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawQuad(x + w - lw, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
				}
			}
			return;
		}
		if (node.a) DrawNode(*node.a);
		if (node.b) DrawNode(*node.b);
	}

	void DockSystem::DrawTabBarForLeaf(DockNode& leaf)
	{
		const float y = leaf.y;
		const float h = kTabBarH * m_DpiScale;
		const float s = m_DpiScale;

		Renderer2D::DrawQuad(leaf.x, y, leaf.w, h, 0.08f, 0.09f, 0.12f, 1.0f);
		Renderer2D::DrawQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, 0.0f, 0.9f, 1.0f, 0.25f);

		double mxd, myd;
		glfwGetCursorPos(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow()), &mxd, &myd);
		const float mx = (float)mxd;
		const float my = (float)myd;

		float totalW = CalcTabBarTotalWidth(leaf, 1.0f);
		float shrink = 1.0f;
		if (totalW > leaf.w)
		{
			totalW = CalcTabBarTotalWidth(leaf, 0.9f);
			shrink = 0.9f;
			if (totalW > leaf.w) { totalW = CalcTabBarTotalWidth(leaf, 0.7f); shrink = 0.7f; }
		}

		const float dropW = kDropArrowW * s;
		const float availableW = leaf.w - dropW - 4.0f * s;
		const bool needScroll = (totalW > availableW);
		const float maxScroll = needScroll ? (totalW - availableW) : 0.0f;
		leaf.tabScrollOffset = std::clamp(leaf.tabScrollOffset, 0.0f, maxScroll);

		const float arrowW = 20.0f * s;
		if (needScroll)
		{
			const bool canL = leaf.tabScrollOffset > 0.5f;
			const bool canR = leaf.tabScrollOffset < maxScroll - 0.5f;

			if (canL)
			{
				Renderer2D::DrawQuad(leaf.x, y, arrowW, h, 0.10f, 0.11f, 0.14f, 1.0f);
				TextRenderer::Get().DrawTextUTF8("<", leaf.x + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
			}
			if (canR)
			{
				Renderer2D::DrawQuad(leaf.x + leaf.w - dropW - arrowW, y, arrowW, h, 0.10f, 0.11f, 0.14f, 1.0f);
				TextRenderer::Get().DrawTextUTF8(">", leaf.x + leaf.w - dropW - arrowW + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
			}
		}

		const float dropX = leaf.x + leaf.w - dropW;
		const bool dropHovered = (mx >= dropX && mx <= dropX + dropW && my >= y && my <= y + h);
		if (dropHovered)
			Renderer2D::DrawQuad(dropX, y, dropW, h, 0.18f, 0.20f, 0.26f, 1.0f);
		else
			Renderer2D::DrawQuad(dropX, y, dropW, h, 0.10f, 0.11f, 0.14f, 1.0f);

		TextRenderer::Get().DrawTextUTF8("v", dropX + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);

		const float contentLeft = leaf.x + (needScroll ? arrowW : 0.0f);
		const float contentRight = leaf.x + leaf.w - dropW;

		float tx = contentLeft - leaf.tabScrollOffset;
		for (int i = 0; i < (int)leaf.tabs.size(); ++i)
		{
			uiWindow* w = leaf.tabs[i];
			const float tabW = CalcTabWidth(leaf, i, shrink);

			if (tx + tabW > contentLeft - 1 && tx < contentRight + 1)
			{
				const bool hovered = (mx >= tx && mx <= tx + tabW && my >= y && my <= y + h && mx >= contentLeft && mx <= contentRight);
				const bool isBeingDragged = (m_IsDraggingTab && m_TabDragSourceLeaf == &leaf && m_TabDragSourceIndex == i);

				const float neonLineH = 2.0f * s;

				if (i == leaf.activeTab)
				{
					Renderer2D::DrawQuad(tx, y, tabW, h, 0.14f, 0.16f, 0.22f, isBeingDragged ? 0.3f : 1.0f);
					Renderer2D::DrawQuad(tx, y, tabW, neonLineH, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.2f : 1.0f);
					Renderer2D::DrawQuad(tx, y + neonLineH, tabW, neonLineH, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.1f : 0.25f);
				}
				else if (hovered)
				{
					Renderer2D::DrawQuad(tx, y, tabW, h, 0.11f, 0.13f, 0.18f, isBeingDragged ? 0.3f : 1.0f);
				}

				const Color titleColor = isBeingDragged ? Color{ 0.5f, 0.5f, 0.5f, 0.5f } : ((i == leaf.activeTab) ? Color{ 1.0f, 1.0f, 1.0f, 1.0f } : Color{ 0.65f, 0.72f, 0.82f, 1.0f });

				const float textX = tx + (kTabMinPadX + (kTabPadX - kTabMinPadX) * shrink) * s;

				if (w->m_IsPinned)
				{
					Renderer2D::DrawQuad(textX, y + 12.0f * s, 6.0f * s, 6.0f * s, 1.0f, 0.7f, 0.2f, 1.0f);
				}

				const float labelOffset = w->m_IsPinned ? 10.0f * s : 0.0f;
				TextRenderer::Get().DrawTextUTF8(w->GetTitle(), textX + labelOffset, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, titleColor.r, titleColor.g, titleColor.b, titleColor.a);

				if (!w->m_IsPinned)
				{
					const float tabCloseSize = kTabCloseSize * s;
					const float closeX = tx + tabW - tabCloseSize - 6.0f * s;
					const float closeY = y + (h - tabCloseSize) * 0.5f;
					const bool closeHovered = (mx >= closeX && mx <= closeX + tabCloseSize && my >= closeY && my <= closeY + tabCloseSize && mx >= contentLeft && mx <= contentRight);
					if (closeHovered)
						Renderer2D::DrawQuad(closeX - 2.0f * s, closeY - 2.0f * s, tabCloseSize + 4.0f * s, tabCloseSize + 4.0f * s, 0.85f, 0.25f, 0.30f, 1.0f);

					const float cx = closeX + 3.0f * s, cy = closeY + 3.0f * s;
					const float cx2 = closeX + tabCloseSize - 3.0f * s, cy2 = closeY + tabCloseSize - 3.0f * s;
					Renderer2D::DrawLine(cx, cy, cx2, cy2, 1.5f * s, 1.0f, 1.0f, 1.0f, 1.0f);
					Renderer2D::DrawLine(cx2, cy, cx, cy2, 1.5f * s, 1.0f, 1.0f, 1.0f, 1.0f);
				}
			}

			tx += tabW;
		}

		if (m_IsDraggingTab && m_TabDragSourceLeaf == &leaf)
		{
			const float localX = m_TabDragCurrentX - contentLeft + leaf.tabScrollOffset;
			const int targetIdx = FindTabIndexAtX(leaf, localX, shrink);
			if (targetIdx >= 0)
			{
				float lineX = contentLeft - leaf.tabScrollOffset;
				for (int i = 0; i < targetIdx; ++i) lineX += CalcTabWidth(leaf, i, shrink);

				const float tabW = CalcTabWidth(leaf, targetIdx, shrink);
				const float tabCenter = lineX + tabW * 0.5f;
				if (m_TabDragCurrentX > tabCenter)
					lineX += tabW;
				Renderer2D::DrawQuad(lineX, y + 4.0f * s, 2.0f * s, h - 8.0f * s, 0.0f, 0.9f, 1.0f, 1.0f);
			}
		}

		Renderer2D::DrawQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, 0.30f, 0.32f, 0.38f, 1.0f);
	}

	void DockSystem::DrawAreas()
	{
		if (m_Root) DrawNode(*m_Root);

		for (auto* win : m_FloatingWindows)
		{
			if (!win || !win->IsVisible()) continue;
			win->SetShowTitleBar(true);
			win->DrawContent();

			if (win == m_FocusedWindow)
			{
				const float x = win->m_RectX;
				const float y = win->m_RectY;
				const float w = win->m_RectWidth;
				const float h = win->m_RectHeight;
				const Color cyan{ 0.0f, 0.9f, 1.0f, 0.9f };
				const float lw = 1.5f * m_DpiScale;

				Renderer2D::DrawQuad(x, y, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawQuad(x, y + h - lw, w, lw, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawQuad(x, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawQuad(x + w - lw, y, lw, h, cyan.r, cyan.g, cyan.b, cyan.a);
			}
		}
	}

	void DockSystem::DrawSplitters()
	{
		if (!m_Root) return;
		const float s = m_DpiScale;
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n || n->IsLeaf()) return;
				const float spacing = s_DockSpacing;

				const bool dragging = (m_DragSplitter == n);
				const bool hovered = (m_HoveredSplitterNode == n);

				if (n->horizontal)
				{
					const float sx = n->a->x + n->a->w + spacing * 0.5f;

					if (dragging)
					{
						Renderer2D::DrawQuad(sx - 3.5f * s, n->y, 7.0f * s, n->h, 0.20f, 0.55f, 1.00f, 1.0f);
					}
					else if (hovered)
					{
						Renderer2D::DrawQuad(sx - 3.0f * s, n->y, 6.0f * s, n->h, 0.10f, 0.70f, 1.00f, 0.55f);
						Renderer2D::DrawQuad(sx - 1.0f * s, n->y, 2.0f * s, n->h, 0.20f, 0.90f, 1.00f, 1.00f);
					}
					else
					{
						Renderer2D::DrawQuad(sx - 1.5f * s, n->y, 3.0f * s, n->h, 0.55f, 0.55f, 0.60f, 0.55f);
					}
				}
				else
				{
					const float sy = n->a->y + n->a->h + spacing * 0.5f;

					if (dragging)
					{
						Renderer2D::DrawQuad(n->x, sy - 3.5f * s, n->w, 7.0f * s, 0.20f, 0.55f, 1.00f, 1.0f);
					}
					else if (hovered)
					{
						Renderer2D::DrawQuad(n->x, sy - 3.0f * s, n->w, 6.0f * s, 0.10f, 0.70f, 1.00f, 0.55f);
						Renderer2D::DrawQuad(n->x, sy - 1.0f * s, n->w, 2.0f * s, 0.20f, 0.90f, 1.00f, 1.00f);
					}
					else
					{
						Renderer2D::DrawQuad(n->x, sy - 1.5f * s, n->w, 3.0f * s, 0.55f, 0.55f, 0.60f, 0.55f);
					}
				}

				rec(n->a.get());
				rec(n->b.get());
			};
		rec(m_Root.get());
	}

	void DockSystem::DrawOverlay(float mx, float my)
	{
		if (m_DragPreview.kind != DockPreview::Kind::None && m_DragPreview.targetLeaf)
		{
			const Color overlayColor = Color{ 0.15f, 0.55f, 0.95f, 0.30f };
			const Color borderColor = Color{ 0.30f, 0.80f, 1.00f, 1.00f };
			const float borderW = 2.0f * m_DpiScale;

			const auto& p = m_DragPreview;
			Renderer2D::DrawQuad(p.x, p.y, p.w, p.h, overlayColor.r, overlayColor.g, overlayColor.b, overlayColor.a);
			Renderer2D::DrawQuad(p.x, p.y, p.w, borderW, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawQuad(p.x, p.y + p.h - borderW, p.w, borderW, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawQuad(p.x, p.y, borderW, p.h, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawQuad(p.x + p.w - borderW, p.y, borderW, p.h, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
		}

		if (m_DraggingWindow)
		{
			float rx = 0, ry = 0;
			DockNode* leaf = HitTestLeaf(mx, my, rx, ry);
			if (leaf && leaf->targetW > 100 && leaf->targetH > 100)
			{
				const float cx = leaf->targetX + leaf->targetW * 0.5f;
				const float cy = leaf->targetY + leaf->targetH * 0.5f;
				DrawIndicator(cx, cy, mx, my);
			}
		}

		if (m_IsDraggingTab && m_TabDragSourceLeaf)
		{
			std::vector<DockNode*> leaves;
			CollectLeaves(m_Root.get(), leaves);
			for (auto* other : leaves)
			{
				if (!other || !other->IsLeaf() || other->collapsed || other->autoHidden) continue;
				if (other == m_TabDragSourceLeaf) continue;
				if (other->tabs.size() < 1) continue;

				const float tabBarY = other->y;
				const float tabBarH = kTabBarH * m_DpiScale;
				if (mx < other->x || mx > other->x + other->w) continue;
				if (my < tabBarY || my > tabBarY + tabBarH) continue;

				float tw = CalcTabBarTotalWidth(*other, 1.0f);
				float sc = 1.0f;
				if (tw > other->w) { tw = CalcTabBarTotalWidth(*other, 0.9f); sc = 0.9f; }
				if (tw > other->w) { tw = CalcTabBarTotalWidth(*other, 0.7f); sc = 0.7f; }

				const float dropW = kDropArrowW * m_DpiScale;
				const float availableW = other->w - dropW - 4.0f * m_DpiScale;
				const bool needScroll = (tw > availableW);
				const float arrowW = 20.0f * m_DpiScale;
				const float contentLeft = other->x + (needScroll ? arrowW : 0.0f);
				const float contentRight = other->x + other->w - dropW;

				if (mx < contentLeft || mx > contentRight) continue;

				const float localX = mx - contentLeft + other->tabScrollOffset;
				const int targetIdx = FindTabIndexAtX(*other, localX, sc);
				if (targetIdx < 0) continue;

				float lineX = contentLeft - other->tabScrollOffset;
				for (int i = 0; i < targetIdx; ++i) lineX += CalcTabWidth(*other, i, sc);
				const float tabW = CalcTabWidth(*other, targetIdx, sc);
				const float tabCenter = lineX + tabW * 0.5f;
				if (mx > tabCenter) lineX += tabW;

				Renderer2D::DrawQuad(lineX, other->y + 4.0f * m_DpiScale, 2.0f * m_DpiScale, tabBarH - 8.0f * m_DpiScale, 0.0f, 0.9f, 1.0f, 1.0f);
				break;
			}
		}

		if (m_TabDragCandidate && m_IsDraggingTab)
			DrawTabGhost(mx, my);
	}

	void DockSystem::DrawIndicator(float leafCx, float leafCy)
	{
		const float s = kIndicatorBtnSize * m_DpiScale;
		const float g = kIndicatorBtnGap * m_DpiScale;
		const float half = s * 0.5f;

		auto drawBtn = [&](float cx, float cy, const char* label, bool hovered)
			{
				const float x = cx - half;
				const float y = cy - half;
				const float borderW = 2.0f * m_DpiScale;
				if (hovered)
				{
					Renderer2D::DrawQuad(x, y, s, s, 0.15f, 0.55f, 0.95f, 1.0f);
					Renderer2D::DrawQuad(x, y, s, borderW, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawQuad(x, y + s - borderW, s, borderW, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawQuad(x, y, borderW, s, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawQuad(x + s - borderW, y, borderW, s, 0.30f, 0.85f, 1.00f, 1.0f);
				}
				else
				{
					Renderer2D::DrawQuad(x, y, s, s, 0.10f, 0.13f, 0.18f, 0.95f);
				}
				const float tw = TextRenderer::Get().GetTextWidth(label);
				const float th = TextRenderer::Get().GetTextHeight();
				TextRenderer::Get().DrawTextUTF8(label, cx - tw * 0.5f, cy - th * 0.5f, 1, 1, 1, hovered ? 1.0f : 0.7f);
			};

		const IndicatorBtn hovered = HitTestIndicator(leafCx, leafCy, m_TabDragCurrentX, m_TabDragCurrentX);

		drawBtn(leafCx, leafCy, "■", hovered == IndicatorBtn::Center);
		drawBtn(leafCx, leafCy - s - g, "↑", hovered == IndicatorBtn::Up);
		drawBtn(leafCx, leafCy + s + g, "↓", hovered == IndicatorBtn::Down);
		drawBtn(leafCx - s - g, leafCy, "←", hovered == IndicatorBtn::Left);
		drawBtn(leafCx + s + g, leafCy, "→", hovered == IndicatorBtn::Right);
	}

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

	void DockSystem::DrawTabGhost(float mx, float my)
	{
		if (!m_TabDragCandidate) return;
		const float s = m_DpiScale;
		const float tw = TextRenderer::Get().GetTextWidth(m_TabDragCandidate->GetTitle());
		const float tabW = tw + (kTabPadX * 2 + kTabCloseSize + 8.0f) * s;
		const float tabH = kTabBarH * s;
		const float x = mx - tabW * 0.5f;
		const float y = my - tabH * 0.5f;

		Renderer2D::DrawQuad(x, y, tabW, tabH, 0.15f, 0.18f, 0.25f, 0.75f);
		Renderer2D::DrawQuad(x, y, tabW, 2.0f * s, 0.0f, 0.9f, 1.0f, 0.6f);
		TextRenderer::Get().DrawTextUTF8(m_TabDragCandidate->GetTitle(), x + kTabPadX * s, y + (tabH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1, 1, 1, 0.9f);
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
			switch (side)
			{
			case DockSplitSide::Left:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW * 0.5f; m_DragPreview.h = leaf->targetH; break;
			case DockSplitSide::Right:	m_DragPreview.x = leaf->targetX + leaf->targetW * 0.5f; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW * 0.5f; m_DragPreview.h = leaf->targetH; break;
			case DockSplitSide::Top:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY; m_DragPreview.w = leaf->targetW; m_DragPreview.h = leaf->targetH * 0.5f; break;
			case DockSplitSide::Bottom:	m_DragPreview.x = leaf->targetX; m_DragPreview.y = leaf->targetY + leaf->targetH * 0.5f; m_DragPreview.w = leaf->targetW; m_DragPreview.h = leaf->targetH * 0.5f; break;
			default: break;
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

	void DockSystem::ShowTabContextMenu(DockNode* leaf, int tabIndex, float mx, float my)
	{
		if (!leaf || tabIndex < 0 || tabIndex >= (int)leaf->tabs.size()) return;

		std::vector<PopupMenu::Item> items;
		const int n = (int)leaf->tabs.size();
		uiWindow* target = leaf->tabs[tabIndex];
		const bool isPinned = target->m_IsPinned;
		const std::string targetName = WindowName(target);

		{
			PopupMenu::Item it;
			it.label = isPinned ? "Unpin" : "Pin";
			it.onClick = [this, leaf, tabIndex, isPinned]() { PinTab(leaf, tabIndex, !isPinned); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it; it.separator = true; items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Close";
			it.enabled = (n > 1) && !isPinned;
			it.onClick = [this, leaf, tabIndex]() { CloseTab(leaf, tabIndex); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Close Others";
			it.enabled = (n > 1);

			it.onClick = [this, leaf, tabIndex, targetName]()
				{
					for (int i = (int)leaf->tabs.size() - 1; i >= 0; --i)
						if (i != tabIndex && !leaf->tabs[i]->m_IsPinned)
						{
							leaf->tabs[i]->m_IsVisible = false;
							leaf->tabs.erase(leaf->tabs.begin() + i);
						}
					leaf->activeTab = 0;
					for (int i = 0; i < (int)leaf->tabs.size(); ++i)
						if (WindowName(leaf->tabs[i]) == targetName) { leaf->activeTab = i; break; }
					RebuildLayout();
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Close to Right";
			it.enabled = (tabIndex < n - 1);
			it.onClick = [this, leaf, tabIndex]()
				{
					for (int i = (int)leaf->tabs.size() - 1; i > tabIndex; --i)
						if (!leaf->tabs[i]->m_IsPinned)
						{
							leaf->tabs[i]->m_IsVisible = false;
							leaf->tabs.erase(leaf->tabs.begin() + i);
						}
					if (leaf->activeTab > tabIndex) leaf->activeTab = tabIndex;
					RebuildLayout();
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it; it.separator = true; items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Maximize";
			it.onClick = [this, leaf]() { ToggleMaximize(leaf); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = leaf->autoHidden ? "Show" : "Auto Hide";
			it.onClick = [this, leaf]() { ToggleAutoHide(leaf); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Split Right";
			it.onClick = [this, target]() { SplitWindow(target, target, DockSplitSide::Right, 0.25f); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Split Down";
			it.onClick = [this, target]() { SplitWindow(target, target, DockSplitSide::Bottom, 0.25f); };
			items.push_back(it);
		}
		{
			PopupMenu::Item it; it.separator = true; items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Float";
			it.enabled = (n >= 2);
			it.onClick = [this, leaf, tabIndex]()
				{
					if (leaf->tabs.size() < 2) return;
					uiWindow* w = leaf->tabs[tabIndex];
					leaf->tabs.erase(leaf->tabs.begin() + tabIndex);
					if (leaf->activeTab >= (int)leaf->tabs.size())
						leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
					w->m_RectWidth = 400.0f * m_DpiScale;
					w->m_RectHeight = 300.0f * m_DpiScale;
					w->m_RectX = m_MainX + 100.0f * m_DpiScale;
					w->m_RectY = m_MainY + 100.0f * m_DpiScale;
					FloatWindow(w);
					RebuildLayout();
				};
			items.push_back(it);
		}

		PopupMenu::Get().Open(mx, my, std::move(items));
	}

	void DockSystem::ShowWindowContextMenu(uiWindow* window, float mx, float my)
	{
		if (!window) return;

		std::vector<PopupMenu::Item> items;
		{
			PopupMenu::Item it;
			it.label = "Close";
			it.onClick = [this, window]()
				{
					DockNode* leaf = FindLeaf(window);
					if (leaf)
					{
						auto it2 = std::find(leaf->tabs.begin(), leaf->tabs.end(), window);
						if (it2 != leaf->tabs.end()) leaf->tabs.erase(it2);
						if (leaf->activeTab >= (int)leaf->tabs.size())
							leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
					}
					window->m_IsVisible = false;
					RebuildLayout();
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Maximize";
			it.onClick = [this, window]()
				{
					DockNode* leaf = FindLeaf(window);
					if (leaf) ToggleMaximize(leaf);
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Collapse";
			it.onClick = [this, window]()
				{
					DockNode* leaf = FindLeaf(window);
					if (leaf) ToggleCollapse(leaf);
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it;
			it.label = "Auto Hide";
			it.onClick = [this, window]()
				{
					DockNode* leaf = FindLeaf(window);
					if (leaf) ToggleAutoHide(leaf);
				};
			items.push_back(it);
		}
		{
			PopupMenu::Item it; it.separator = true; items.push_back(it);
		}
		if (window->IsFloating())
		{
			PopupMenu::Item it;
			it.label = "Dock";
			it.onClick = [this, window]()
				{
					DockNode* leaf = m_Root.get();
					while (leaf && !leaf->IsLeaf()) leaf = leaf->a.get();
					if (leaf) { leaf->tabs.push_back(window); leaf->activeTab = (int)leaf->tabs.size() - 1; }
					window->SetDocked(true);
					window->SetFloating(false);
					auto it2 = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), window);
					if (it2 != m_FloatingWindows.end()) m_FloatingWindows.erase(it2);
					RebuildLayout();
				};
			items.push_back(it);
		}
		else
		{
			PopupMenu::Item it;
			it.label = "Float";
			it.onClick = [this, window]()
				{
					window->m_RectWidth = 500.0f * m_DpiScale;
					window->m_RectHeight = 400.0f * m_DpiScale;
					window->m_RectX = m_MainX + m_MainW * 0.5f - 250.0f * m_DpiScale;
					window->m_RectY = m_MainY + m_MainH * 0.5f - 200.0f * m_DpiScale;
					FloatWindow(window);
					RebuildLayout();
				};
			items.push_back(it);
		}

		PopupMenu::Get().Open(mx, my, std::move(items));
	}

	bool DockSystem::HandleSplitterEvent(Event& event)
	{
		EventDispatcher d(event);

		d.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
				if (m_DraggingWindow) return false;

				DockNode* hit = nullptr;
				bool horizontal = true;
				if (HitTestSplitterRecursive(e.GetMouseX(), e.GetMouseY(), m_Root.get(), hit, horizontal))
				{
					const double now = glfwGetTime();
					if (m_LastSplitterClickNode == hit && (now - m_LastSplitterClickTime) < kDoubleClickTime)
					{
						hit->ratio = 0.5f;
						m_LastSplitterClickTime = 0;
						m_LastSplitterClickNode = nullptr;
						RebuildLayout();
						return true;
					}
					m_LastSplitterClickTime = now;
					m_LastSplitterClickNode = hit;

					m_DragSplitter = hit;
					m_DragSplitterHorizontal = horizontal;
					return true;
				}
				return false;
			});

		d.Dispatch<MouseMovedEvent>([this](MouseMovedEvent& e) -> bool
			{
				const float mx = e.GetX();
				const float my = e.GetY();

				if (m_DragSplitter)
				{
					ApplySplitterDrag(m_DragSplitter, m_DragSplitterHorizontal, mx, my);
					return true;
				}

				DockNode* hit = nullptr;
				bool horizontal = true;
				HitTestSplitterRecursive(mx, my, m_Root.get(), hit, horizontal);

				if (hit != m_HoveredSplitterNode)
				{
					m_HoveredSplitterNode = hit;
					m_HoveredSplitterHorizontal = horizontal;

					GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
					GLFWcursor* cur = hit ? glfwCreateStandardCursor(horizontal ? GLFW_HRESIZE_CURSOR : GLFW_VRESIZE_CURSOR) : glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
					glfwSetCursor(w, cur);
				}
				return false;
			});

		d.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& e) -> bool
			{
				if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
				if (m_DragSplitter)
				{
					m_DragSplitter = nullptr;
					GLFWwindow* w = static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
					glfwSetCursor(w, glfwCreateStandardCursor(GLFW_ARROW_CURSOR));
					return true;
				}
				return false;
			});

		return event.m_Handled;
	}

	bool DockSystem::OnEvent(Event& event)
	{
		const float s = m_DpiScale;
		const float tabBarH = kTabBarH * s;

		if (event.GetEventType() == EventType::KeyPressed)
		{
			auto& ke = static_cast<KeyPressedEvent&>(event);
			if (ke.GetKeyCode() == FX_KEY_ESCAPE)
			{
				if (m_DraggingWindow || m_IsDraggingTab)
				{
					CancelDrag();
					return true;
				}
			}
		}

		if (event.GetEventType() == EventType::MouseButtonPressed)
		{
			if (m_TabDragCandidate && !m_IsDraggingTab)
			{
				auto& eCheck = static_cast<MouseButtonPressedEvent&>(event);
				const float checkX = eCheck.GetMouseX();
				const float checkY = eCheck.GetMouseY();

				bool stillInTabBar = false;
				if (m_TabDragSourceLeaf)
				{
					stillInTabBar = (checkY >= m_TabDragSourceLeaf->y && checkY <= m_TabDragSourceLeaf->y + tabBarH && checkX >= m_TabDragSourceLeaf->x && checkX <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);
				}

				m_TabDragCandidate = nullptr;
				m_TabDragSourceLeaf = nullptr;
				m_TabDragSourceIndex = -1;

				if (stillInTabBar) return true;
			}

			auto& e = static_cast<MouseButtonPressedEvent&>(event);
			const float mx = e.GetMouseX();
			const float my = e.GetMouseY();

			if (e.GetMouseButton() == GLFW_MOUSE_BUTTON_LEFT)
			{
				std::vector<DockNode*> leaves;
				CollectLeaves(m_Root.get(), leaves);
				for (auto* leaf : leaves)
				{
					if (!leaf->IsLeaf() || leaf->collapsed || leaf->autoHidden) continue;
					if (leaf->tabs.size() < 1) continue;
					if (my < leaf->y || my > leaf->y + tabBarH) continue;

					const float dropW = kDropArrowW * s;
					const float dropX = leaf->x + leaf->w - dropW;
					if (mx >= dropX && mx <= dropX + dropW)
					{
						std::vector<PopupMenu::Item> items;
						for (int i = 0; i < (int)leaf->tabs.size(); i++)
						{
							uiWindow* w = leaf->tabs[i];
							PopupMenu::Item it;
							it.label = w->GetTitle();
							it.onClick = [this, leaf, i]() { leaf->activeTab = i; RebuildLayout(); };
							items.push_back(it);
						}
						PopupMenu::Get().Open(mx, my, std::move(items));
						return true;
					}
				}
			}

			if (e.GetMouseButton() == GLFW_MOUSE_BUTTON_RIGHT)
			{
				TabHitInfo hit = HitTestTab(mx, my);
				if (hit.leaf && hit.tabIndex >= 0) { ShowTabContextMenu(hit.leaf, hit.tabIndex, mx, my); return true; }

				uiWindow* win = nullptr;
				for (auto it = m_FloatingWindows.rbegin(); it != m_FloatingWindows.rend(); ++it)
				{
					uiWindow* w = *it;
					if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
					{
						win = w; break;
					}
				}
				if (!win && m_Root)
				{
					std::function<void(DockNode*)> rec = [&](DockNode* n)
						{
							if (!n || win) return;
							if (n->IsLeaf())
							{
								uiWindow* w = FindWindow(n);
								if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
									win = w;
								return;
							}
							rec(n->a.get()); rec(n->b.get());
						};
					rec(m_Root.get());
				}
				if (win) { SetFocusedWindow(win); ShowWindowContextMenu(win, mx, my); return true; }
				return false;
			}

			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;
			if (m_DraggingWindow) return false;

			const double now = glfwGetTime();
			const float clickDx = mx - m_LastClickX;
			const float clickDy = my - m_LastClickY;
			const float dblDistSq = kDoubleClickDistSq * s * s;
			const bool nearLastPos = (clickDx * clickDx + clickDy * clickDy < dblDistSq);
			const bool doubleClick = (now - m_LastClickTime < kDoubleClickTime) && nearLastPos && (m_LastClickTarget != nullptr);

			TabHitInfo hit = HitTestTab(mx, my);
			if (hit.leaf)
			{
				const void* target = hit.leaf;

				if (doubleClick && target == m_LastClickTarget && !hit.onCloseBtn)
				{
					ToggleMaximize(hit.leaf);
					m_LastClickTime = 0;
					m_LastClickTarget = nullptr;
					return true;
				}

				SetFocusedWindow(hit.leaf->tabs[hit.tabIndex]);

				if (hit.onCloseBtn)
				{
					CloseTab(hit.leaf, hit.tabIndex);
					return true;
				}

				m_TabDragCandidate = hit.leaf->tabs[hit.tabIndex];
				m_TabDragSourceLeaf = hit.leaf;
				m_TabDragSourceIndex = hit.tabIndex;
				m_TabDragStartX = mx;
				m_TabDragStartY = my;
				m_TabDragCurrentX = mx;
				m_IsDraggingTab = false;

				m_LastClickTime = now;
				m_LastClickX = mx;
				m_LastClickY = my;
				m_LastClickTarget = target;
				return true;
			}

			DockNode* tabBarLeaf = HitTestTabBarArea(mx, my);
			if (tabBarLeaf)
			{
				float totalW = CalcTabBarTotalWidth(*tabBarLeaf, 1.0f);
				float shrink = 1.0f;
				if (totalW > tabBarLeaf->w) { totalW = CalcTabBarTotalWidth(*tabBarLeaf, 0.9f); shrink = 0.9f; }
				if (totalW > tabBarLeaf->w) { totalW = CalcTabBarTotalWidth(*tabBarLeaf, 0.7f); shrink = 0.7f; }
				const bool needScroll = (totalW > tabBarLeaf->w - 4.0f * s);

				if (needScroll)
				{
					if (mx < tabBarLeaf->x + 20.0f * s)
					{
						tabBarLeaf->tabScrollOffset = std::max(0.0f, tabBarLeaf->tabScrollOffset - 60.0f * s);
						return true;
					}
					if (mx > tabBarLeaf->x + tabBarLeaf->w - 20.0f * s)
					{
						tabBarLeaf->tabScrollOffset += 60.0f * s;
						return true;
					}
				}

				const void* target = tabBarLeaf;
				if (doubleClick && target == m_LastClickTarget)
				{
					ToggleMaximize(tabBarLeaf);
					m_LastClickTime = 0;
					m_LastClickTarget = nullptr;
					return true;
				}
				m_LastClickTime = now;
				m_LastClickX = mx;
				m_LastClickY = my;
				m_LastClickTarget = target;
				return true;
			}

			m_TabDragCandidate = nullptr;
			m_TabDragSourceLeaf = nullptr;
			m_TabDragSourceIndex = -1;
			m_IsDraggingTab = false;

			uiWindow* hitWindow = nullptr;
			bool hitOnTitleBar = false;
			for (auto it = m_FloatingWindows.rbegin(); it != m_FloatingWindows.rend(); ++it)
			{
				uiWindow* w = *it;
				if (!w || !w->IsVisible()) continue;
				if (mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
				{
					hitWindow = w;
					hitOnTitleBar = (w->GetShowTitleBar() && my <= w->m_RectY + 35.0f * s);
					break;
				}
			}
			if (!hitWindow && m_Root)
			{
				std::function<void(DockNode*)> rec = [&](DockNode* n)
					{
						if (!n || hitWindow) return;
						if (n->IsLeaf()) {
							uiWindow* w = FindWindow(n);
							if (w && w->IsVisible() && mx >= w->m_RectX && mx <= w->m_RectX + w->m_RectWidth && my >= w->m_RectY && my <= w->m_RectY + w->m_RectHeight)
							{
								hitWindow = w;
								hitOnTitleBar = (w->GetShowTitleBar() && my <= w->m_RectY + 30.0f * s);
							}
							return;
						}
						rec(n->a.get()); rec(n->b.get());
					};
				rec(m_Root.get());
			}

			if (hitWindow)
			{
				if (doubleClick && hitOnTitleBar && hitWindow == m_LastClickTarget)
				{
					if (hitWindow->IsFloating())
					{
						float relX = 0, relY = 0;
						DockNode* target = HitTestLeaf(mx, my, relX, relY);
						if (!target) target = m_Root.get();
						if (target)
						{
							if (target->reserved) { target->reserved = false; target->tabs.push_back(hitWindow); target->activeTab = 0; }
							else { target->tabs.push_back(hitWindow); target->activeTab = (int)target->tabs.size() - 1; }
							hitWindow->SetDocked(true);
							hitWindow->SetFloating(false);
							auto it2 = std::find(m_FloatingWindows.begin(), m_FloatingWindows.end(), hitWindow);
							if (it2 != m_FloatingWindows.end()) m_FloatingWindows.erase(it2);
							RebuildLayout();
						}
					}
					else
					{
						hitWindow->m_RectWidth = 600.0f * s;
						hitWindow->m_RectHeight = 400.0f * s;
						hitWindow->m_RectX = m_MainX + m_MainW * 0.5f - 300.0f * s;
						hitWindow->m_RectY = m_MainY + m_MainH * 0.5f - 200.0f * s;
						FloatWindow(hitWindow);
						RebuildLayout();
					}
					m_LastClickTime = 0;
					m_LastClickTarget = nullptr;
					return true;
				}

				//if (hitWindow->IsDocked() && hitOnTitleBar && !m_DraggingWindow)
				if (hitOnTitleBar && !m_DraggingWindow && !doubleClick)
				{
					hitWindow->StartDrag(mx, my);
					m_LastClickTime = now;
					m_LastClickX = mx;
					m_LastClickY = my;
					m_LastClickTarget = hitWindow;
					return true;
				}

				SetFocusedWindow(hitWindow);
				m_LastClickTime = now;
				m_LastClickX = mx;
				m_LastClickY = my;
				m_LastClickTarget = hitWindow;
				return false;
			}

			SetFocusedWindow(nullptr);
			m_LastClickTime = now;
			m_LastClickX = mx;
			m_LastClickY = my;
			m_LastClickTarget = nullptr;
			return false;
		}

		//if (event.GetEventType() == EventType::MouseMoved)
		//{
		//	auto& e = static_cast<MouseMovedEvent&>(event);

		//	if (m_DraggingWindow)
		//	{
		//		ComputeDragPreview(e.GetX(), e.GetY());
		//		return false;
		//	}
		if (event.GetEventType() == EventType::MouseMoved)
		{
			auto& e = static_cast<MouseMovedEvent&>(event);

			if (m_DraggingWindow)
			{
				m_DraggingWindow->OnDragMove(e.GetX(), e.GetY());
				ComputeDragPreview(e.GetX(), e.GetY());
				return true;
			}

			//if (m_TabDragCandidate && !m_IsDraggingTab)
			if (m_TabDragCandidate)
			{
				const float dx = e.GetX() - m_TabDragStartX;
				const float dy = e.GetY() - m_TabDragStartY;
				m_TabDragCurrentX = e.GetX();
				m_TabDragCurrentY = e.GetY();

				if (dx * dx + dy * dy > kTabDragThresholdSq * s * s)
				{
					const bool stillInTabBar = (std::abs(dy) < kTabReorderMaxDist * s && m_TabDragSourceLeaf && e.GetY() >= m_TabDragSourceLeaf->y && e.GetY() <= m_TabDragSourceLeaf->y + tabBarH && e.GetX() >= m_TabDragSourceLeaf->x && e.GetX() <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);

					if (stillInTabBar)
					{
						m_IsDraggingTab = true;
						return true;
					}
					//else
					//{
					//	uiWindow* w = m_TabDragCandidate;
					//	m_TabDragCandidate = nullptr;
					//	m_TabDragSourceLeaf = nullptr;
					//	m_TabDragSourceIndex = -1;
					//	m_IsDraggingTab = true;

					//	DockNode* leaf = FindLeaf(w);
					//	if (leaf)
					//	{
					//		auto it = std::find(leaf->tabs.begin(), leaf->tabs.end(), w);
					//		if (it != leaf->tabs.end()) leaf->tabs.erase(it);
					//		if (leaf->activeTab >= (int)leaf->tabs.size())
					//			leaf->activeTab = std::max(0, (int)leaf->tabs.size() - 1);
					//	}
					//	FloatWindow(w);
					//	w->m_RectWidth = std::max(400.0f * s, w->m_RectWidth);
					//	w->m_RectHeight = std::max(300.0f * s, w->m_RectHeight);
					//	w->StartDrag(e.GetX() - w->m_RectWidth * 0.5f, e.GetY() - 15.0f * s);
					//	RebuildLayout();
					//	return true;
					//}
					else
					{
						uiWindow* w = m_TabDragCandidate;
						m_TabDragCandidate = nullptr;
						m_TabDragSourceLeaf = nullptr;
						m_TabDragSourceIndex = -1;
						m_IsDraggingTab = false;

						FloatWindow(w);

						w->m_RectWidth = std::max(400.0f * s, w->m_RectWidth);
						w->m_RectHeight = std::max(300.0f * s, w->m_RectHeight);
						w->m_RectX = e.GetX() - w->m_RectWidth * 0.5f;
						w->m_RectY = e.GetY() - 15.0f * s;

						RebuildLayout();
						w->StartDrag(e.GetX(), e.GetY());
						return true;
					}
				}

				if (m_TabDragSourceLeaf)
				{
					const bool inTabBar = (e.GetY() >= m_TabDragSourceLeaf->y && e.GetY() <= m_TabDragSourceLeaf->y + tabBarH && e.GetX() >= m_TabDragSourceLeaf->x && e.GetX() <= m_TabDragSourceLeaf->x + m_TabDragSourceLeaf->w);
					if (inTabBar) return true;
				}
				return false;
			}
			return false;
		}

		if (event.GetEventType() == EventType::MouseButtonReleased)
		{
			auto& e = static_cast<MouseButtonReleasedEvent&>(event);
			if (e.GetMouseButton() != GLFW_MOUSE_BUTTON_LEFT) return false;

			if (m_DraggingWindow)
			{
				uiWindow* win = m_DraggingWindow;
				m_IsDraggingTab = false;
				win->EndDrag(e.GetMouseX(), e.GetMouseY());
				return true;
			}

			if (m_TabDragCandidate || m_IsDraggingTab)
			{
				if (m_IsDraggingTab && m_TabDragSourceLeaf && m_TabDragSourceIndex >= 0)
				{
					DockNode* leaf = m_TabDragSourceLeaf;
					float totalW = CalcTabBarTotalWidth(*leaf, 1.0f);
					float shrink = 1.0f;
					if (totalW > leaf->w) { totalW = CalcTabBarTotalWidth(*leaf, 0.9f); shrink = 0.9f; }
					if (totalW > leaf->w) { totalW = CalcTabBarTotalWidth(*leaf, 0.7f); shrink = 0.7f; }

					const bool needScroll = (totalW > leaf->w - 4.0f * s);
					const float contentLeft = leaf->x + (needScroll ? 20.0f * s : 0.0f);

					const float localX = e.GetMouseX() - contentLeft + leaf->tabScrollOffset;
					int targetIdx = FindTabIndexAtX(*leaf, localX, shrink);
					if (targetIdx >= 0 && targetIdx != m_TabDragSourceIndex)
					{
						const float tabW = CalcTabWidth(*leaf, targetIdx, shrink);
						float tabLeftLocal = 0;
						for (int i = 0; i < targetIdx; ++i) tabLeftLocal += CalcTabWidth(*leaf, i, shrink);
						if (localX > tabLeftLocal + tabW * 0.5f && targetIdx + 1 < (int)leaf->tabs.size())
							targetIdx += 1;

						ReorderTab(leaf, m_TabDragSourceIndex, targetIdx);
					}
				}

				else if (m_TabDragCandidate)
				{
					TabHitInfo hit = HitTestTab(e.GetMouseX(), e.GetMouseY());
					if (hit.leaf && hit.tabIndex >= 0 && !hit.onCloseBtn)
					{
						hit.leaf->activeTab = hit.tabIndex;
						RebuildLayout();
					}
				}

				m_TabDragCandidate = nullptr;
				m_TabDragSourceLeaf = nullptr;
				m_TabDragSourceIndex = -1;
				m_IsDraggingTab = false;

				return false;
			}

			return false;
		}

		return false;
	}

	void DockSystem::RegisterWindow(const std::string& name, uiWindow* window)
	{
		if (!window) return;
		m_WindowRegistry[name] = window;
		m_WindowNames[window] = name;
	}

	void DockSystem::UnregisterWindow(uiWindow* window)
	{
		if (!window) return;
		auto it = m_WindowNames.find(window);
		if (it != m_WindowNames.end())
		{
			m_WindowRegistry.erase(it->second);
			m_WindowNames.erase(it);
		}
	}

	uiWindow* DockSystem::FindWindowByName(const std::string& name) const
	{
		auto it = m_WindowRegistry.find(name);
		return it != m_WindowRegistry.end() ? it->second : nullptr;
	}

	std::string DockSystem::WindowName(uiWindow* window) const
	{
		auto it = m_WindowNames.find(window);
		return it != m_WindowNames.end() ? it->second : std::string();
	}

	nlohmann::json DockSystem::SerializeNode(const DockNode* node) const
	{
		nlohmann::json j;
		if (!node) return j;

		if (node->IsLeaf())
		{
			j["type"] = "leaf";
			if (node->reserved) j["reserved"] = true;
			else
			{
				nlohmann::json tabs = nlohmann::json::array();
				for (auto* w : node->tabs)
				{
					const std::string name = WindowName(w);
					if (!name.empty()) tabs.push_back(name);
				}
				j["tabs"] = tabs;
				j["activeTab"] = node->activeTab;
			}
			if (node->collapsed) j["collapsed"] = true;
			if (node->autoHidden) j["autoHidden"] = true;
		}
		else
		{
			j["type"] = "split";
			j["horizontal"] = node->horizontal;
			j["ratio"] = node->ratio;
			j["a"] = SerializeNode(node->a.get());
			j["b"] = SerializeNode(node->b.get());
		}
		return j;
	}

	void DockSystem::SaveLayout(const std::filesystem::path& path) const
	{
		if (!m_Root) return;

		nlohmann::json root;
		root["version"] = 4;
		root["root"] = SerializeNode(m_Root.get());

		nlohmann::json pinned = nlohmann::json::array();
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n) return;
				if (n->IsLeaf())
				{
					for (auto* w : n->tabs) if (w->m_IsPinned)
					{
						const std::string name = WindowName(w);
						if (!name.empty()) pinned.push_back(name);
					}
					return;
				}
				rec(n->a.get()); rec(n->b.get());
			};
		if (m_Root) rec(m_Root.get());
		root["pinned"] = pinned;

		if (m_MaximizedLeaf && !m_MaximizedLeaf->tabs.empty())
			root["maximized"] = WindowName(m_MaximizedLeaf->tabs[0]);
		else root["maximized"] = nullptr;

		if (m_FocusedWindow) root["focused"] = WindowName(m_FocusedWindow);
		else root["focused"] = nullptr;

		nlohmann::json floating = nlohmann::json::array();
		for (auto* w : m_FloatingWindows)
		{
			if (!w) continue;
			const std::string name = WindowName(w);
			if (name.empty()) continue;
			nlohmann::json f;
			f["name"] = name;
			f["x"] = w->m_RectX; f["y"] = w->m_RectY;
			f["w"] = w->m_RectWidth; f["h"] = w->m_RectHeight;
			floating.push_back(f);
		}
		root["floating"] = floating;

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream file(path);
		if (!file) return;
		file << root.dump(4);
	}

	std::unique_ptr<DockNode> DockSystem::DeserializeNode(const nlohmann::json& j)
	{
		if (!j.contains("type")) return nullptr;

		auto node = std::make_unique<DockNode>();
		const std::string type = j["type"].get<std::string>();

		if (type == "leaf")
		{
			node->type = DockNode::Type::Leaf;
			node->reserved = j.value("reserved", false);
			node->collapsed = j.value("collapsed", false);
			node->autoHidden = j.value("autoHidden", false);

			if (!node->reserved && j.contains("tabs"))
			{
				for (const auto& tabName : j["tabs"])
				{
					uiWindow* w = FindWindowByName(tabName.get<std::string>());
					if (w)
					{
						node->tabs.push_back(w);
						w->SetDocked(true);
						w->SetFloating(false);
					}
				}
				node->activeTab = std::clamp(j.value("activeTab", 0), 0, std::max(0, (int)node->tabs.size() - 1));
			}
		}
		else if (type == "split")
		{
			node->type = DockNode::Type::Split;
			node->horizontal = j.value("horizontal", true);
			node->ratio = std::clamp(j.value("ratio", 0.5f), 0.1f, 0.9f);

			if (j.contains("a")) node->a = DeserializeNode(j["a"]);
			if (j.contains("b")) node->b = DeserializeNode(j["b"]);

			if (!node->a && !node->b) return nullptr;
			if (!node->a) return std::move(node->b);
			if (!node->b) return std::move(node->a);
		}

		return node;
	}

	bool DockSystem::LoadLayout(const std::filesystem::path& path)
	{
		std::ifstream file(path);
		if (!file) return false;

		nlohmann::json j;
		try { file >> j; }
		catch (...) { return false; }

		if (!j.contains("root")) return false;

		auto newRoot = DeserializeNode(j["root"]);
		if (!newRoot) return false;

		m_Root = std::move(newRoot);
		m_MaximizedLeaf = nullptr;
		m_FocusedWindow = nullptr;

		if (j.contains("pinned") && j["pinned"].is_array())
		{
			for (const auto& n : j["pinned"])
			{
				uiWindow* w = FindWindowByName(n.get<std::string>());
				if (w) w->m_IsPinned = true;
			}
			std::vector<DockNode*> leaves;
			CollectLeaves(m_Root.get(), leaves);
			for (auto* l : leaves) SortTabsByPinned(*l);
		}

		m_FloatingWindows.clear();
		if (j.contains("floating") && j["floating"].is_array())
		{
			for (const auto& f : j["floating"])
			{
				const std::string name = f.value("name", "");
				uiWindow* w = FindWindowByName(name);
				if (!w) continue;
				w->m_RectX = f.value("x", 100.0f * m_DpiScale);
				w->m_RectY = f.value("y", 100.0f * m_DpiScale);
				w->m_RectWidth = f.value("w", 400.0f * m_DpiScale);
				w->m_RectHeight = f.value("h", 300.0f * m_DpiScale);
				w->SetDocked(false);
				w->SetFloating(true);
				m_FloatingWindows.push_back(w);
			}
		}

		if (j.contains("maximized") && !j["maximized"].is_null())
		{
			const std::string mn = j["maximized"].get<std::string>();
			uiWindow* mw = FindWindowByName(mn);
			if (mw && mw->IsVisible())
			{
				DockNode* leaf = FindLeaf(mw);
				if (leaf) m_MaximizedLeaf = leaf;
			}
		}

		if (j.contains("focused") && !j["focused"].is_null())
		{
			const std::string fn = j["focused"].get<std::string>();
			uiWindow* fw = FindWindowByName(fn);
			if (fw) SetFocusedWindow(fw);
		}

		RebuildLayout(true);
		return true;
	}

	void DockSystem::DrawIndicator(float leafCx, float leafCy, float mx, float my)
	{
		DropZone zone = DropZone::None;
		switch (HitTestIndicator(leafCx, leafCy, mx, my))
		{
		case IndicatorBtn::Center:	zone = DropZone::Center; break;
		case IndicatorBtn::Up:		zone = DropZone::Up;     break;
		case IndicatorBtn::Down:	zone = DropZone::Down;   break;
		case IndicatorBtn::Left:	zone = DropZone::Left;   break;
		case IndicatorBtn::Right:	zone = DropZone::Right;  break;
		default:					zone = DropZone::None;   break;
		}
		m_Indicator.Draw(leafCx, leafCy, zone, kIndicatorBtnSize * m_DpiScale, kIndicatorBtnGap * m_DpiScale);
	}

}
