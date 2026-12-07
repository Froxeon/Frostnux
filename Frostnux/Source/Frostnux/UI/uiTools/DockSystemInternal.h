#pragma once
#include "fxpch.h"
#include "DockSystem.h"

namespace Frostnux {

	namespace dockdetail {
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

}

