#include "Frostnux/UI/uiTools/TextRenderer.h"
#pragma once
#include <glad/glad.h>
#include "Frostnux/Managers/FontManager.h"
#include "CodeEditor.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include <string>
#include <array>
#include <cstdint>

namespace Frostnux
{

	class GLRenderer : public Renderer
	{
	public:
		explicit GLRenderer(std::string fontName = "code") : m_FontName(std::move(fontName)) { RefreshFonts(); }

		void SetFontName(const std::string& name)
		{
			m_FontName = name;
			RefreshFonts();
		}

		const std::string& GetFont() const { return m_FontName; }

		float drawText(std::u32string_view text, float x, float y, float /*scale*/, Color c, FontStyle style = FontStyle::Regular) override
		{
			if (text.empty())
				return 0.0f;
			EnsureFonts();
			TextRenderer* font = m_Fonts[static_cast<size_t>(style)];
			if (!font)
				font = m_Fonts[0];
			if (!font)
				return 0.0f;
			return font->DrawTextUTF32(text, x, y, c.r, c.g, c.b, c.a);
		}

		void drawRect(float x, float y, float w, float h, Color c) override
		{
			Renderer2D::DrawRoundedQuad(x, y, w, h, 3.0f, c.r, c.g, c.b, c.a);
		}

		void drawLine(float x1, float y1, float x2, float y2, float thickness, Color c) override
		{
			Renderer2D::DrawLine(x1, y1, x2, y2, thickness, c.r, c.g, c.b, c.a);
		}

		[[nodiscard]] float measureText(std::u32string_view text, float) const override
		{
			EnsureFonts();
			TextRenderer* font = m_Fonts[0];
			return font ? font->GetTextWidthUTF32(text) : 0.0f;
		}

		[[nodiscard]] float lineHeight(float) const override
		{
			EnsureFonts();
			TextRenderer* font = m_Fonts[0];
			return font ? font->GetLineHeight() : 20.0f;
		}

		[[nodiscard]] float advanceOf(char32_t c, float) const override
		{
			EnsureFonts();
			TextRenderer* font = m_Fonts[0];
			return font ? font->GetAdvance(static_cast<unsigned int>(c)) : 0.0f;
		}
	private:
		void RefreshFonts() const
		{
			auto& fm = FontManager::Get();
			m_Fonts[0] = fm.GetFont(m_FontName, FontStyle::Regular);
			m_Fonts[1] = fm.GetFont(m_FontName, FontStyle::Bold);
			m_Fonts[2] = fm.GetFont(m_FontName, FontStyle::Italic);
			m_Fonts[3] = fm.GetFont(m_FontName, FontStyle::BoldItalic);
			m_FontGeneration = FontManager::Generation();
		}

		void EnsureFonts() const
		{
			if (m_FontGeneration != FontManager::Generation())
				RefreshFonts();
		}

		std::string m_FontName = "code";
		mutable std::array<TextRenderer*, 4> m_Fonts{};
		mutable uint64_t m_FontGeneration = 0;
	};

}
