#pragma once
#include <fxpch.h>
#include "uiImageButton.h"

namespace Frostnux {

	enum class DropZone { None = 0, Center, Up, Down, Left, Right };

	class DockIndicator
	{
	public:
		DockIndicator() = default;
		~DockIndicator() = default;

		void SetIconDir(const std::string& dir)
		{
			m_IconDir = dir;
			m_NeedRebuild = true;
		}

		void Draw(float leafCx, float leafCy, DropZone hovered, float btnSize, float gap);
	private:
		void Rebuild(float btnSize, float gap);

		std::unique_ptr<uiImageButton> m_Up, m_Down, m_Left, m_Right, m_Center;
		float m_Size = -1.0f;
		float m_Gap = -1.0f;
		bool  m_NeedRebuild = true;

		std::string m_IconDir = "Resources/Images/";
	};

}