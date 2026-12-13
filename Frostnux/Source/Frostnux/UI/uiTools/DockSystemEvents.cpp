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

		if (event.GetEventType() == EventType::MouseMoved)
		{
			auto& e = static_cast<MouseMovedEvent&>(event);

			if (m_DraggingWindow)
			{
				m_DraggingWindow->OnDragMove(e.GetX(), e.GetY());
				ComputeDragPreview(e.GetX(), e.GetY());
				return true;
			}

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

				return true;
			}

			return false;
		}

		return false;
	}

}
