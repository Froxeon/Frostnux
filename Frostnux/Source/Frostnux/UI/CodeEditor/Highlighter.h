#include "Frostnux/Managers/Theme.h"
#pragma once
#include "Frostnux/ProjectService/TextBuffer.h"
#include <vector>
#include <string>
#include <string_view>
#include <algorithm>
#include "Frostnux/Managers/FontManager.h"

namespace Frostnux {

	enum class TokenType : uint8_t
	{
		Default, Keyword, Control, Type, Identifier, Function,
		Number, String, Char, Comment, Preprocessor, Macro, Operator
	};

	struct Token
	{
		int start, end;
		TokenType type;
	};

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

		[[nodiscard]] Color of(TokenType t) const noexcept
		{
			switch (t)
			{
			case TokenType::Control:		return control;
			case TokenType::Keyword:		return keyword;
			case TokenType::Type:			return type;
			case TokenType::Function:		return function;
			case TokenType::Number:			return number;
			case TokenType::String:
			case TokenType::Char:			return string;
			case TokenType::Comment:		return comment;
			case TokenType::Preprocessor:	return preproc;
			case TokenType::Macro:			return macro;
			default:						return text;
			}
		}

		static std::vector<FontStyle> tokenFont;

		[[nodiscard]] FontStyle fontOf(TokenType t) const noexcept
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

		static std::vector<int> GetTokenCount()
		{
			std::vector<int> tokenCount;

			for (int i = 0; i < (int)tokenFont.size(); i++)
			{
				tokenCount.push_back(static_cast<int>(tokenFont[(size_t)i]));
			}

			return tokenCount;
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

		void update(const TextBuffer& buf);

		[[nodiscard]] const std::vector<Token>& tokens(int line) const noexcept
		{
			static const std::vector<Token> empty;
			if (line < 0 || line >= (int)m_tokens.size()) return empty;
			return m_tokens[(size_t)line];
		}

		void markAllDirty() noexcept
		{
			m_dirtyFrom = 0;
			m_forceAll = true;
		}

	private:
		struct LineState
		{
			enum class Mode : uint8_t { Normal, BlockComment, RawString };

			static constexpr uint8_t kMaxDelim = 16;

			Mode	mode = Mode::Normal;
			bool	lineContinuation = false;
			uint8_t	delimLen = 0;
			char	rawDelim[kMaxDelim] = {};

			[[nodiscard]] std::string_view delim() const noexcept
			{
				return std::string_view(rawDelim, delimLen);
			}

			void setDelim(std::string_view d) noexcept
			{
				delimLen = static_cast<uint8_t>(std::min<size_t>(d.size(), kMaxDelim));
				std::copy(d.begin(), d.begin() + delimLen, rawDelim);
			}

			void clearDelim() noexcept
			{
				delimLen = 0;
			}

			[[nodiscard]] bool operator==(const LineState& o) const noexcept
			{
				return mode == o.mode
					&& lineContinuation == o.lineContinuation
					&& delimLen == o.delimLen
					&& std::equal(rawDelim, rawDelim + delimLen, o.rawDelim);
			}
		};

		void tokenizeLine(std::u32string_view s, LineState st, std::vector<Token>& out, LineState& end);

		std::vector<std::vector<Token>>	m_tokens;
		std::vector<LineState>			m_states;
		int m_dirtyFrom = INT32_MAX;

		bool m_forceAll = false;
		bool m_forceToEnd = false;
	};

}
