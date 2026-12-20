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

	namespace
	{
		constexpr float kPanelRadius = 12.0f;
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
				Renderer2D::DrawRoundedQuad(node.x, node.y, node.w, node.h, kPanelRadius, 0.08f, 0.09f, 0.12f, 1.0f);
				Renderer2D::DrawRoundedQuad(node.x, node.y, node.w, 2.0f * s, kPanelRadius, 0.0f, 0.9f, 1.0f, 0.5f);

				if (!node.tabs.empty())
				{
					std::string title = WindowName(node.tabs[node.activeTab]);
					if (title.empty()) title = node.tabs[node.activeTab]->GetTitle();

					const float ch = TextRenderer::Get().GetTextHeight() + 2.0f * s;
					const float startY = node.y + kPanelRadius * s;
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
				Renderer2D::DrawRoundedQuad(node.x, node.y, node.w, node.h, kPanelRadius, 0.10f, 0.12f, 0.16f, 1.0f);
				Renderer2D::DrawRoundedQuad(node.x, node.y, node.w, 1.0f * s, kPanelRadius, 0.0f, 0.9f, 1.0f, 0.5f);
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

					Renderer2D::DrawRoundedQuad(x, y, w, lw, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawRoundedQuad(x, y + h - lw, w, lw, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawRoundedQuad(x, y, lw, h, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
					Renderer2D::DrawRoundedQuad(x + w - lw, y, lw, h, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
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

		Renderer2D::DrawRoundedQuad(leaf.x, y, leaf.w, h, kPanelRadius, 0.08f, 0.09f, 0.12f, 1.0f);
		Renderer2D::DrawRoundedQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, kPanelRadius, 0.0f, 0.9f, 1.0f, 0.25f);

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
				Renderer2D::DrawRoundedQuad(leaf.x, y, arrowW, h, kPanelRadius, 0.10f, 0.11f, 0.14f, 1.0f);
				TextRenderer::Get().DrawTextUTF8("<", leaf.x + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
			}
			if (canR)
			{
				Renderer2D::DrawRoundedQuad(leaf.x + leaf.w - dropW - arrowW, y, arrowW, h, kPanelRadius, 0.10f, 0.11f, 0.14f, 1.0f);
				TextRenderer::Get().DrawTextUTF8(">", leaf.x + leaf.w - dropW - arrowW + 6.0f * s, y + (h - TextRenderer::Get().GetTextHeight()) * 0.5f, 0.9f, 0.9f, 0.9f, 1.0f);
			}
		}

		const float dropX = leaf.x + leaf.w - dropW;
		const bool dropHovered = (mx >= dropX && mx <= dropX + dropW && my >= y && my <= y + h);
		if (dropHovered)
			Renderer2D::DrawRoundedQuad(dropX, y, dropW, h, kPanelRadius, 0.18f, 0.20f, 0.26f, 1.0f);
		else
			Renderer2D::DrawRoundedQuad(dropX, y, dropW, h, kPanelRadius, 0.10f, 0.11f, 0.14f, 1.0f);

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
					Renderer2D::DrawRoundedQuad(tx, y, tabW, h, kPanelRadius, 0.14f, 0.16f, 0.22f, isBeingDragged ? 0.3f : 1.0f);
					Renderer2D::DrawRoundedQuad(tx, y, tabW, neonLineH, kPanelRadius, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.2f : 1.0f);
					Renderer2D::DrawRoundedQuad(tx, y + neonLineH, tabW, neonLineH, kPanelRadius, 0.0f, 0.9f, 1.0f, isBeingDragged ? 0.1f : 0.25f);
				}
				else if (hovered)
				{
					Renderer2D::DrawRoundedQuad(tx, y, tabW, h, kPanelRadius, 0.11f, 0.13f, 0.18f, isBeingDragged ? 0.3f : 1.0f);
				}

				const Color titleColor = isBeingDragged ? Color{ 0.5f, 0.5f, 0.5f, 0.5f } : ((i == leaf.activeTab) ? Color{ 1.0f, 1.0f, 1.0f, 1.0f } : Color{ 0.65f, 0.72f, 0.82f, 1.0f });

				const float textX = tx + (kTabMinPadX + (kTabPadX - kTabMinPadX) * shrink) * s;

				if (w->m_IsPinned)
				{
					Renderer2D::DrawRoundedQuad(textX, y + kPanelRadius * s, 6.0f * s, 6.0f * s, kPanelRadius, 1.0f, 0.7f, 0.2f, 1.0f);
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
						Renderer2D::DrawRoundedQuad(closeX - 2.0f * s, closeY - 2.0f * s, tabCloseSize + 4.0f * s, tabCloseSize + 4.0f * s, kPanelRadius, 0.85f, 0.25f, 0.30f, 1.0f);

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
				Renderer2D::DrawRoundedQuad(lineX, y + 4.0f * s, 2.0f * s, h - 8.0f * s, kPanelRadius, 0.0f, 0.9f, 1.0f, 1.0f);
			}
		}

		Renderer2D::DrawRoundedQuad(leaf.x, y + h - 1.0f * s, leaf.w, 1.0f * s, kPanelRadius, 0.30f, 0.32f, 0.38f, 1.0f);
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

				Renderer2D::DrawRoundedQuad(x, y, w, lw, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawRoundedQuad(x, y + h - lw, w, lw, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawRoundedQuad(x, y, lw, h, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
				Renderer2D::DrawRoundedQuad(x + w - lw, y, lw, h, kPanelRadius, cyan.r, cyan.g, cyan.b, cyan.a);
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
						Renderer2D::DrawRoundedQuad(sx - 3.5f * s, n->y, 7.0f * s, n->h, kPanelRadius, 0.20f, 0.55f, 1.00f, 1.0f);
					}
					else if (hovered)
					{
						Renderer2D::DrawRoundedQuad(sx - 3.0f * s, n->y, 6.0f * s, n->h, kPanelRadius, 0.10f, 0.70f, 1.00f, 0.55f);
						Renderer2D::DrawRoundedQuad(sx - 1.0f * s, n->y, 2.0f * s, n->h, kPanelRadius, 0.20f, 0.90f, 1.00f, 1.00f);
					}
					else
					{
						Renderer2D::DrawRoundedQuad(sx - 1.5f * s, n->y, 3.0f * s, n->h, kPanelRadius, 0.55f, 0.55f, 0.60f, 0.55f);
					}
				}
				else
				{
					const float sy = n->a->y + n->a->h + spacing * 0.5f;

					if (dragging)
					{
						Renderer2D::DrawRoundedQuad(n->x, sy - 3.5f * s, n->w, 7.0f * s, kPanelRadius, 0.20f, 0.55f, 1.00f, 1.0f);
					}
					else if (hovered)
					{
						Renderer2D::DrawRoundedQuad(n->x, sy - 3.0f * s, n->w, 6.0f * s, kPanelRadius, 0.10f, 0.70f, 1.00f, 0.55f);
						Renderer2D::DrawRoundedQuad(n->x, sy - 1.0f * s, n->w, 2.0f * s, kPanelRadius, 0.20f, 0.90f, 1.00f, 1.00f);
					}
					else
					{
						Renderer2D::DrawRoundedQuad(n->x, sy - 1.5f * s, n->w, 3.0f * s, kPanelRadius, 0.55f, 0.55f, 0.60f, 0.55f);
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
			Renderer2D::DrawRoundedQuad(p.x, p.y, p.w, p.h, kPanelRadius, overlayColor.r, overlayColor.g, overlayColor.b, overlayColor.a);
			Renderer2D::DrawRoundedQuad(p.x, p.y, p.w, borderW, kPanelRadius, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawRoundedQuad(p.x, p.y + p.h - borderW, p.w, borderW, kPanelRadius, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawRoundedQuad(p.x, p.y, borderW, p.h, kPanelRadius, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
			Renderer2D::DrawRoundedQuad(p.x + p.w - borderW, p.y, borderW, p.h, kPanelRadius, borderColor.r, borderColor.g, borderColor.b, borderColor.a);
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

				Renderer2D::DrawRoundedQuad(lineX, other->y + 4.0f * m_DpiScale, 2.0f * m_DpiScale, tabBarH - 8.0f * m_DpiScale, kPanelRadius, 0.0f, 0.9f, 1.0f, 1.0f);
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
					Renderer2D::DrawRoundedQuad(x, y, s, s, kPanelRadius, 0.15f, 0.55f, 0.95f, 1.0f);
					Renderer2D::DrawRoundedQuad(x, y, s, borderW, kPanelRadius, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawRoundedQuad(x, y + s - borderW, s, borderW, kPanelRadius, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawRoundedQuad(x, y, borderW, s, kPanelRadius, 0.30f, 0.85f, 1.00f, 1.0f);
					Renderer2D::DrawRoundedQuad(x + s - borderW, y, borderW, s, kPanelRadius, 0.30f, 0.85f, 1.00f, 1.0f);
				}
				else
				{
					Renderer2D::DrawRoundedQuad(x, y, s, s, kPanelRadius, 0.10f, 0.13f, 0.18f, 0.95f);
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

	void DockSystem::DrawTabGhost(float mx, float my)
	{
		if (!m_TabDragCandidate) return;
		const float s = m_DpiScale;
		const float tw = TextRenderer::Get().GetTextWidth(m_TabDragCandidate->GetTitle());
		const float tabW = tw + (kTabPadX * 2 + kTabCloseSize + 8.0f) * s;
		const float tabH = kTabBarH * s;
		const float x = mx - tabW * 0.5f;
		const float y = my - tabH * 0.5f;

		Renderer2D::DrawRoundedQuad(x, y, tabW, tabH, kPanelRadius, 0.15f, 0.18f, 0.25f, 0.75f);
		Renderer2D::DrawRoundedQuad(x, y, tabW, 2.0f * s, kPanelRadius, 0.0f, 0.9f, 1.0f, 0.6f);
		TextRenderer::Get().DrawTextUTF8(m_TabDragCandidate->GetTitle(), x + kTabPadX * s, y + (tabH - TextRenderer::Get().GetTextHeight()) * 0.5f, 1, 1, 1, 0.9f);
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
