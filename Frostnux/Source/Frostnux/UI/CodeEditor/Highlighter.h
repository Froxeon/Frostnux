#include "Frostnux/Managers/Theme.h"
#pragma once
#include "Frostnux/ProjectService/TextBuffer.h"
#include <vector>
#include <string>
#include <string_view>
#include <algorithm>
#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/Language/Highlight.h"

namespace Frostnux::Language { class IFrontend; }

namespace Frostnux {

	struct EditorTheme
	{
		Color bg{ 1.0f, 1.0f, 1.0f, 1 };
		Color text{ 0.86f, 0.86f, 0.86f, 1 };

		Color control{ 0.78f, 0.44f, 0.85f, 1 };
		Color keyword{ 0.34f, 0.61f, 1.00f, 1 };
		Color type{ 0.30f, 0.79f, 0.78f, 1 };
		Color function{ 0.86f, 0.86f, 0.66f, 1 };
		Color number{ 0.71f, 0.80f, 0.66f, 1 };
		Color string{ 0.81f, 0.43f, 0.36f, 1 };
		Color comment{ 0.34f, 0.62f, 0.34f, 1 };
		Color preproc{ 0.45f, 0.45f, 0.47f, 1 };
		Color macro{ 0.74f, 0.60f, 0.53f, 1 };

		Color cursor{ 0.90f, 0.90f, 0.90f, 1 };

		Color selection{ 0.26f, 0.40f, 0.62f, 1 };
		Color currentLine{ 1.0f, 1.0f, 1.0f, 0.05f };

		Color gutterText{ 0.40f, 0.40f, 0.42f, 1 };
		Color gutterBg{ 0.14f, 0.14f, 0.14f, 1 };

		Color tabBg{ 0.16f, 0.16f, 0.16f, 1 };
		Color tabActive{ 0.24f, 0.24f, 0.26f, 1 };

		Color scrollTrack{ 0.14f, 0.14f, 0.14f, 1 };
		Color scrollThumb{ 0.30f, 0.30f, 0.32f, 1 };

		[[nodiscard]] Color of(Language::HighlightRole t) const noexcept
		{
			switch (t)
			{
			case Language::HighlightRole::Control:		return control;
			case Language::HighlightRole::Keyword:		return keyword;
			case Language::HighlightRole::Type:			return type;
			case Language::HighlightRole::Function:		return function;
			case Language::HighlightRole::Number:		return number;
			case Language::HighlightRole::String:
			case Language::HighlightRole::Char:			return string;
			case Language::HighlightRole::Comment:		return comment;
			case Language::HighlightRole::Preprocessor:	return preproc;
			case Language::HighlightRole::Macro:		return macro;
			default:									return text;
			}
		}

		static std::vector<FontStyle> tokenFont;

		[[nodiscard]] FontStyle fontOf(Language::HighlightRole t) const noexcept
		{
			const auto idx = static_cast<size_t>(t);
			return idx < tokenFont.size() ? tokenFont[idx] : FontStyle::Regular;
		}

		void SetTokenFont(int index, FontStyle style)
		{
			tokenFont[(size_t)index] = style;
		}

		[[nodiscard]] FontStyle GetTokenFont(int index) const
		{
			return tokenFont[(size_t)index];
		}
	};

	class Highlighter
	{
	public:
		void markDirty(int fromLine, int /*toLine*/) noexcept
		{
			if (fromLine < 0) fromLine = 0;
			m_dirtyFrom = std::min(m_dirtyFrom, fromLine);
		}

		void markDirtyToEnd(int fromLine) noexcept
		{
			if (fromLine < 0) fromLine = 0;
			m_dirtyFrom = std::min(m_dirtyFrom, fromLine);
			m_forceToEnd = true;
		}

		void update(const TextBuffer& buf, const Language::IFrontend* frontend);

		[[nodiscard]] const std::vector<Language::HighlightSpan>& tokens(int line) const noexcept
		{
			static const std::vector<Language::HighlightSpan> empty;
			if (line < 0 || line >= (int)m_tokens.size()) return empty;
			return m_tokens[(size_t)line];
		}

		void markAllDirty() noexcept
		{
			m_dirtyFrom = 0;
			m_forceAll = true;
		}

		void clear() noexcept
		{
			m_tokens.clear();
			m_states.clear();
			m_dirtyFrom = 0;
			m_forceAll = true;
			m_forceToEnd = false;
		}

	private:
		std::vector<std::vector<Language::HighlightSpan>>	m_tokens;
		std::vector<Language::HighlightState>				m_states;
		int m_dirtyFrom = INT32_MAX;

		bool m_forceAll = false;
		bool m_forceToEnd = false;
	};

}