#include <fxpch.h>
#include "Frostnux/Managers/Theme.h"
#include "DockIndicator.h"
#include "Frostnux/Renderer/Renderer2D.h"

namespace Frostnux {

	static const float kZoneDefault[4] = { 0.10f, 0.13f, 0.18f, 0.95f };
	static const float kZoneHover[4] = { 0.15f, 0.55f, 0.95f, 1.00f };

	void DockIndicator::Rebuild(float btnSize, float gap)
	{
		const ButtonStyles style = ButtonStyles::NoBackground;

		auto make = [&](const char* file)
			{
				const std::string path = m_IconDir + file;
				auto b = std::make_unique<uiImageButton>(path, 0.0f, 0.0f, btnSize, btnSize, style);
				b->SetColor(kZoneDefault[0], kZoneDefault[1], kZoneDefault[2], kZoneDefault[3]);
				return b;
			};

		if (ThemeManager::IsDarkTheme())
		{
			m_Center = make("dock_center_White.png");
			m_Up = make("dock_up_White.png");
			m_Down = make("dock_down_White.png");
			m_Left = make("dock_left_White.png");
			m_Right = make("dock_right_White.png");
		}
		else
		{
			m_Center = make("dock_center_Black.png");
			m_Up = make("dock_up_Black.png");
			m_Down = make("dock_down_Black.png");
			m_Left = make("dock_left_Black.png");
			m_Right = make("dock_right_Black.png");
		}
	}

	void DockIndicator::Draw(float leafCx, float leafCy, DropZone hovered, float btnSize, float gap)
	{
		if (btnSize <= 0.0f || !m_Center || m_Size != btnSize || m_Gap != gap || m_NeedRebuild)
		{
			Rebuild(btnSize, gap);
			m_Size = btnSize;
			m_Gap = gap;
			m_NeedRebuild = false;
		}

		const float half = btnSize * 0.5f;
		const float pos = btnSize + gap;

		auto drawZone = [&](std::unique_ptr<uiImageButton>& b, DropZone zone, float ccx, float ccy)
			{
				if (!b) return;
				b->SetPosition(ccx - half, ccy - half);
				const float* col = (hovered == zone) ? kZoneHover : kZoneDefault;
				b->SetColor(col[0], col[1], col[2], col[3]);
				b->OnUpdate(0.0f, 0.0f, true);
			};

		drawZone(m_Center, DropZone::Center, leafCx, leafCy);
		drawZone(m_Up, DropZone::Up, leafCx, leafCy - pos);
		drawZone(m_Down, DropZone::Down, leafCx, leafCy + pos);
		drawZone(m_Left, DropZone::Left, leafCx - pos, leafCy);
		drawZone(m_Right, DropZone::Right, leafCx + pos, leafCy);
	}

}

