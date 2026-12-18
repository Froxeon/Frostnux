#include "fxpch.h"
#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/Managers/Theme.h"
#include "Highlighter.h"
#include "Frostnux/Language/Frontend.h"

namespace Frostnux {

	std::vector<FontStyle> EditorTheme::tokenFont =
	{
		FontStyle::Regular,		// Text
		FontStyle::BoldItalic,	// Keyword
		FontStyle::Italic,		// Control
		FontStyle::Italic,		// Type
		FontStyle::Regular,		// Identifier
		FontStyle::Italic,		// Function
		FontStyle::Bold,		// Number
		FontStyle::Italic,		// String
		FontStyle::Regular,		// Char
		FontStyle::Italic,		// Comment
		FontStyle::Bold,		// Preprocessor
		FontStyle::Regular,		// Macro
		FontStyle::Regular		// Operator
	};

	void Highlighter::update(const TextBuffer& buf, const Language::IFrontend* frontend)
	{
		const int n = buf.lineCount();

		if ((int)m_tokens.size() > n) m_tokens.resize((size_t)n);
		if ((int)m_states.size() > n) m_states.resize((size_t)n);

		if ((int)m_tokens.size() < n) m_tokens.resize((size_t)n);
		if ((int)m_states.size() < n) m_states.resize((size_t)n);

		if (m_dirtyFrom == INT32_MAX) return;

		if (!frontend || m_dirtyFrom >= n) [[unlikely]]
		{
			m_dirtyFrom = INT32_MAX;
			m_forceAll = false;
			m_forceToEnd = false;
			return;
		}

		int i = m_dirtyFrom;
		Language::HighlightState st;
		if (i > 0) st = m_states[(size_t)i - 1];

		const bool forceAll = m_forceAll;
		const bool forceToEnd = m_forceToEnd;
		m_forceAll = false;
		m_forceToEnd = false;

		while (i < n)
		{
			Language::HighlightState newEnd;
			frontend->HighlightLine(buf.line(i), st, newEnd, m_tokens[(size_t)i]);

			const bool same = !forceAll && !forceToEnd && (m_states[(size_t)i] == newEnd);

			m_states[(size_t)i] = newEnd;
			st = newEnd;

			if (same) [[unlikely]] break;
			++i;
		}

		m_dirtyFrom = INT32_MAX;
	}

}