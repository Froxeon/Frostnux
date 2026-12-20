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


	float DockSystem::s_DockSpacing = 7.0f;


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
		m_LayoutPath = std::filesystem::current_path() / "Resources" / "layout.json";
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
					const bool insideY = m_LastMouseY >= n->y && m_LastMouseY <= n->y + n->h;

					if (!n->autoHideExpanded)
					{
						const bool onNarrowStrip = m_LastMouseX >= n->x && m_LastMouseX <= n->x + narrowW;

						if (onNarrowStrip && insideY)
						{
							n->autoHideExpanded = true;
							needRebuild = true;
						}
					}
					else
					{
						const bool onExpandedStrip = m_LastMouseX >= n->x && m_LastMouseX <= n->x + expandedW;

						if (!onExpandedStrip || !insideY)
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

	bool DockSystem::IsWindowDocked(const uiWindow* window) const
	{
		if (!window || !m_Root) return false;

		bool found = false;
		std::function<void(const DockNode*)> rec = [&](const DockNode* n)
			{
				if (!n || found) return;
				if (n->IsLeaf())
				{
					for (const auto* w : n->tabs)
					{
						if (w == window) { found = true; return; }
					}
					return;
				}
				rec(n->a.get());
				rec(n->b.get());
			};
		rec(m_Root.get());
		return found;
	}

	void DockSystem::SaveLayoutAuto()
	{
		if (m_LayoutPath.empty()) return;
		SaveLayout(m_LayoutPath);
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

}
