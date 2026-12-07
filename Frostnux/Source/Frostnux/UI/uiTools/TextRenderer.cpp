#include <fxpch.h>
#include "TextRenderer.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
#include "Frostnux/Core/Log.h"
#include "Frostnux/Renderer/Renderer2D.h"

namespace Frostnux
{

	static unsigned int DecodeUTF8(const std::string& text, size_t& index)
	{
		if (index >= text.size())
			return 0;

		const unsigned char c0 = static_cast<unsigned char>(text[index]);
		if (c0 < 0x80u)
		{
			++index;
			return c0;
		}

		unsigned int cp = 0;
		int extra = 0;
		if ((c0 & 0xE0u) == 0xC0u)
		{
			cp = c0 & 0x1Fu;
			extra = 1;
		}
		else if ((c0 & 0xF0u) == 0xE0u)
		{
			cp = c0 & 0x0Fu;
			extra = 2;
		}
		else if ((c0 & 0xF8u) == 0xF0u)
		{
			cp = c0 & 0x07u;
			extra = 3;
		}
		else
		{
			++index;
			return 0xFFFDu;
		}

		++index;
		for (int k = 0; k < extra; ++k)
		{
			if (index >= text.size())
				return 0xFFFDu;
			const unsigned char cc = static_cast<unsigned char>(text[index]);
			if ((cc & 0xC0u) != 0x80u)
				return 0xFFFDu;
			cp = (cp << 6) | (cc & 0x3Fu);
			++index;
		}
		return cp;
	}

	TextRenderer& TextRenderer::Get()
	{
		static TextRenderer instance;
		return instance;
	}

	TextRenderer::~TextRenderer()
	{
		Unload();
	}

	bool TextRenderer::LoadFace(FontFace& face, const std::string& path, float fontSize, int atlasSize)
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file)
		{
			FX_CORE_ERROR("Failed to open font file: {}", path);
			return false;
		}

		const std::streamsize size = file.tellg();
		file.seekg(0, std::ios::beg);

		face.buffer.resize(static_cast<size_t>(size));
		if (!file.read(reinterpret_cast<char*>(face.buffer.data()), size))
		{
			face.buffer.clear();
			return false;
		}
		file.close();

		if (!stbtt_InitFont(&face.info, face.buffer.data(), 0))
		{
			FX_CORE_ERROR("Failed to init font: {}", path);
			face.buffer.clear();
			return false;
		}

		face.scale = stbtt_ScaleForPixelHeight(&face.info, fontSize);
		stbtt_GetFontVMetrics(&face.info, &face.ascent, &face.descent, &face.lineGap);
		face.ascentPx = static_cast<float>(face.ascent) * face.scale;

		CreateAtlas(face, atlasSize, atlasSize);
		return true;
	}

	void TextRenderer::CreateAtlas(FontFace& face, int w, int h)
	{
		face.atlasW = w;
		face.atlasH = h;
		face.atlasX = 1;
		face.atlasY = 1;
		face.atlasRowHeight = 0;

		glGenTextures(1, &face.textureID);
		glBindTexture(GL_TEXTURE_2D, face.textureID);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

		std::vector<unsigned char> zero(static_cast<size_t>(w) * h, 0);
		face.pixels = zero;

		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, face.pixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	bool TextRenderer::LoadFont(const std::string& fontPath, float fontSize)
	{
		Unload();

		m_FontSize = fontSize;
		m_CharWidth = fontSize * 0.5f;

		FontFace face;
		if (!LoadFace(face, fontPath, fontSize, 256))
			return false;

		m_Faces.push_back(std::move(face));
		m_AscentPx = m_Faces[0].ascentPx;
		m_Initialized = true;
		m_GlyphCache.reserve(4096);
		m_AdvanceCache.reserve(4096);

		FX_CORE_INFO("Font loaded: {} (atlas {}x{})", fontPath, m_Faces.back().atlasW, m_Faces.back().atlasH);
		return true;
	}

	bool TextRenderer::AddFallback(const std::string& fontPath)
	{
		if (!m_Initialized)
		{
			FX_CORE_ERROR("AddFallback called before LoadFont");
			return false;
		}

		FontFace face;
		if (!LoadFace(face, fontPath, m_FontSize, 256))
			return false;

		m_Faces.push_back(std::move(face));
		for (auto& g : m_AsciiGlyphs)
			if (g.faceIdx == -2) g.faceIdx = -1;
		m_AsciiAdvanceState.fill(0);
		m_AdvanceCache.clear();
		FX_CORE_INFO("Fallback font loaded: {} (atlas {}x{})", fontPath, m_Faces.back().atlasW, m_Faces.back().atlasH);
		return true;
	}

	TextRenderer::BakeStatus TextRenderer::BakeGlyphToFace(FontFace& face, unsigned int cp, CharInfo& out)
	{
		if (stbtt_FindGlyphIndex(&face.info, cp) == 0)
			return BakeStatus::GlyphMissing;

		int advance = 0, lsb = 0;
		stbtt_GetCodepointHMetrics(&face.info, cp, &advance, &lsb);

		int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		stbtt_GetCodepointBitmapBox(&face.info, cp, face.scale, face.scale, &x0, &y0, &x1, &y1);

		const int w = x1 - x0;
		const int h = y1 - y0;

		CharInfo ci{};
		ci.advance = static_cast<float>(advance) * face.scale;
		ci.xoff = static_cast<float>(x0);
		ci.yoff = static_cast<float>(y0);
		ci.width = static_cast<float>(w);
		ci.height = static_cast<float>(h);
		ci.x0 = ci.y0 = ci.x1 = ci.y1 = 0.0f;

		if (w > 0 && h > 0)
		{
			const int pad = 1;
			const int savedX = face.atlasX;
			const int savedY = face.atlasY;
			const int savedRowH = face.atlasRowHeight;

			if (face.atlasX + w + pad > face.atlasW)
			{
				face.atlasX = pad;
				face.atlasY += face.atlasRowHeight + pad;
				face.atlasRowHeight = 0;
			}

			if (face.atlasY + h + pad > face.atlasH)
			{
				face.atlasX = savedX;
				face.atlasY = savedY;
				face.atlasRowHeight = savedRowH;
				return BakeStatus::AtlasFull;
			}

			m_ScratchBitmap.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
			stbtt_MakeCodepointBitmap(&face.info, m_ScratchBitmap.data(), w, h, w, face.scale, face.scale, cp);

			glBindTexture(GL_TEXTURE_2D, face.textureID);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexSubImage2D(GL_TEXTURE_2D, 0, face.atlasX, face.atlasY, w, h, GL_RED, GL_UNSIGNED_BYTE, m_ScratchBitmap.data());
			glBindTexture(GL_TEXTURE_2D, 0);

			if (!face.pixels.empty())
			{
				for (int row = 0; row < h; ++row)
				{
					std::memcpy(face.pixels.data() + static_cast<size_t>(face.atlasY + row) * face.atlasW + face.atlasX,
						m_ScratchBitmap.data() + static_cast<size_t>(row) * w,
						static_cast<size_t>(w));
				}
			}

			ci.x0 = static_cast<float>(face.atlasX) / face.atlasW;
			ci.y0 = static_cast<float>(face.atlasY) / face.atlasH;
			ci.x1 = static_cast<float>(face.atlasX + w) / face.atlasW;
			ci.y1 = static_cast<float>(face.atlasY + h) / face.atlasH;

			face.atlasX += w + pad;
			if (h > face.atlasRowHeight)
				face.atlasRowHeight = h;
		}

		out = ci;
		return BakeStatus::Ok;
	}

	bool TextRenderer::GrowAtlas(FontFace& face)
	{
		constexpr int kMaxAtlasSize = 4096;

		const int oldW = face.atlasW;
		const int oldH = face.atlasH;
		const int newW = (oldW * 2 <= kMaxAtlasSize) ? oldW * 2 : kMaxAtlasSize;
		const int newH = (oldH * 2 <= kMaxAtlasSize) ? oldH * 2 : kMaxAtlasSize;

		if (newW == oldW && newH == oldH)
		{
			FX_CORE_ERROR("Font atlas already at max size ({}x{})", oldW, oldH);
			return false;
		}

		std::vector<unsigned char> newData(static_cast<size_t>(newW) * newH, 0);
		if (!face.pixels.empty())
		{
			const size_t copyW = static_cast<size_t>(oldW < newW ? oldW : newW);
			const size_t copyH = static_cast<size_t>(oldH < newH ? oldH : newH);
			for (size_t row = 0; row < copyH; ++row)
			{
				std::memcpy(newData.data() + row * static_cast<size_t>(newW),
					face.pixels.data() + row * static_cast<size_t>(oldW),
					copyW);
			}
		}

		GLuint newTex = 0;
		glGenTextures(1, &newTex);
		glBindTexture(GL_TEXTURE_2D, newTex);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, newW, newH, 0, GL_RED, GL_UNSIGNED_BYTE, newData.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);

		glDeleteTextures(1, &face.textureID);
		face.textureID = newTex;

		face.pixels.swap(newData);
		face.atlasW = newW;
		face.atlasH = newH;

		int faceIdx = -1;
		for (int i = 0; i < static_cast<int>(m_Faces.size()); ++i)
		{
			if (&m_Faces[i] == &face) { faceIdx = i; break; }
		}
		if (faceIdx >= 0)
		{
			const float sx = static_cast<float>(oldW) / static_cast<float>(newW);
			const float sy = static_cast<float>(oldH) / static_cast<float>(newH);
			for (auto& [cp, cached] : m_GlyphCache)
			{
				if (cached.faceIdx != faceIdx) continue;
				cached.info.x0 *= sx;
				cached.info.y0 *= sy;
				cached.info.x1 *= sx;
				cached.info.y1 *= sy;
			}
			for (auto& cached : m_AsciiGlyphs)
			{
				if (cached.faceIdx != faceIdx) continue;
				cached.info.x0 *= sx;
				cached.info.y0 *= sy;
				cached.info.x1 *= sx;
				cached.info.y1 *= sy;
			}
		}

		FX_CORE_INFO("Font atlas grown: {}x{} -> {}x{}", oldW, oldH, newW, newH);
		return true;
	}

	const TextRenderer::CharInfo* TextRenderer::GetOrCreateGlyph(unsigned int cp, int& outFaceIdx)
	{
		CachedGlyph* asciiSlot = cp < 128 ? &m_AsciiGlyphs[cp] : nullptr;
		if (asciiSlot)
		{
			if (asciiSlot->faceIdx >= 0)
			{
				outFaceIdx = asciiSlot->faceIdx;
				return &asciiSlot->info;
			}
			if (asciiSlot->faceIdx == -2)
				return nullptr;
		}
		else
		{
			auto it = m_GlyphCache.find(cp);
			if (it != m_GlyphCache.end())
			{
				outFaceIdx = it->second.faceIdx;
				return &it->second.info;
			}
		}

		for (int i = 0; i < static_cast<int>(m_Faces.size()); ++i)
		{
			FontFace& face = m_Faces[i];
			CharInfo ci{};

			BakeStatus status = BakeGlyphToFace(face, cp, ci);
			if (status == BakeStatus::GlyphMissing)
				continue;

			if (status == BakeStatus::AtlasFull)
			{
				if (!GrowAtlas(face))
				{
					FX_CORE_ERROR("Font atlas full (max size), cannot bake U+{:04X}", cp);
					continue;
				}
				status = BakeGlyphToFace(face, cp, ci);
				if (status != BakeStatus::Ok)
				{
					FX_CORE_ERROR("Still failed to bake U+{:04X} after atlas grow", cp);
					continue;
				}
			}

			if (asciiSlot)
			{
				asciiSlot->faceIdx = i;
				asciiSlot->info = ci;
				outFaceIdx = i;
				return &asciiSlot->info;
			}

			CachedGlyph cg;
			cg.faceIdx = i;
			cg.info = ci;

			auto res = m_GlyphCache.emplace(cp, std::move(cg));
			outFaceIdx = i;
			return &res.first->second.info;
		}

		if (asciiSlot)
			asciiSlot->faceIdx = -2;
		return nullptr;
	}

	float TextRenderer::DrawTextUTF32(std::u32string_view text, float x, float y, float r, float g, float b, float a)
	{
		if (!m_Initialized || m_Faces.empty()) return 0.0f;
		if (text.empty()) return 0.0f;

		bool asciiCached = true;
		for (const char32_t ch : text)
		{
			if (ch >= 128 || m_AsciiGlyphs[(size_t)ch].faceIdx < 0)
			{
				asciiCached = false;
				break;
			}
		}

		if (asciiCached)
		{
			float curX = x;
			float curY = y + m_AscentPx;

			for (size_t i = 0; i < text.size(); ++i)
			{
				const char32_t cp = text[i];
				if (cp == U'\t') { curX += GetUTF8CharWidth('\t'); continue; }
				if (cp == U'\r') continue;
				if (cp == U'\n') { curX = x; curY += GetLineHeight(); continue; }

				const CachedGlyph& glyph = m_AsciiGlyphs[(size_t)cp];
				const CharInfo* ci = &glyph.info;
				if (glyph.faceIdx < 0) continue;

				if (ci->width > 0.0f && ci->height > 0.0f)
				{
					const float xpos = curX + ci->xoff;
					const float ypos = curY + ci->yoff;
					Renderer2D::DrawTextQuad(xpos, ypos, ci->width, ci->height, ci->x0, ci->y0, ci->x1, ci->y1, m_Faces[(size_t)glyph.faceIdx].textureID, r, g, b, a);
				}
				curX += ci->advance;
			}

			return curX - x;
		}

		m_GlyphScratch.assign(text.size(), DrawGlyph{});

		for (size_t i = 0; i < text.size(); ++i)
		{
			const char32_t cp = text[i];
			if (cp == U'\t' || cp == U'\n' || cp == U'\r') continue;
			int fi = -1;
			const CharInfo* ci = GetOrCreateGlyph(static_cast<unsigned int>(cp), fi);
			if (ci)
				m_GlyphScratch[i] = DrawGlyph{ ci, fi };
		}

		float curX = x;
		float curY = y + m_AscentPx;

		for (size_t i = 0; i < text.size(); ++i)
		{
			const char32_t cp = text[i];
			if (cp == U'\t') { curX += GetUTF8CharWidth('\t'); continue; }
			if (cp == U'\r') continue;
			if (cp == U'\n') { curX = x; curY += GetLineHeight(); continue; }

			const DrawGlyph& glyph = m_GlyphScratch[i];
			const CharInfo* ci = glyph.info;
			if (!ci) continue;

			if (ci->width > 0.0f && ci->height > 0.0f)
			{
				const float xpos = curX + ci->xoff;
				const float ypos = curY + ci->yoff;

				Renderer2D::DrawTextQuad(xpos, ypos, ci->width, ci->height, ci->x0, ci->y0, ci->x1, ci->y1, m_Faces[(size_t)glyph.faceIdx].textureID, r, g, b, a);
			}
			curX += ci->advance;
		}

		return curX - x;
	}

	void TextRenderer::DrawTextUTF8(const std::string& text, float x, float y, float r, float g, float b, float a)
	{
		if (!m_Initialized || m_Faces.empty() || text.empty())
			return;

		m_GlyphScratch.clear();
		size_t i = 0;
		while (i < text.size())
		{
			const unsigned int cp = DecodeUTF8(text, i);
			if (cp == 0) break;
			if (cp == '\t' || cp == '\n' || cp == '\r')
			{
				m_GlyphScratch.push_back(DrawGlyph{});
				continue;
			}
			int fi = -1;
			const CharInfo* ci = GetOrCreateGlyph(cp, fi);
			m_GlyphScratch.push_back(ci ? DrawGlyph{ ci, fi } : DrawGlyph{});
		}

		float curX = x;
		float curY = y + m_AscentPx;
		size_t idx = 0;
		i = 0;
		while (i < text.size())
		{
			const unsigned int cp = DecodeUTF8(text, i);
			if (cp == 0) break;

			const DrawGlyph& glyph = m_GlyphScratch[idx++];

			if (cp == '\t') { curX += GetUTF8CharWidth('\t'); continue; }
			if (cp == '\r') continue;
			if (cp == '\n') { curX = x; curY += GetLineHeight(); continue; }

			const CharInfo* ci = glyph.info;
			if (!ci) continue;

			if (ci->width > 0.0f && ci->height > 0.0f)
			{
				const float xpos = curX + ci->xoff;
				const float ypos = curY + ci->yoff;

				Renderer2D::DrawTextQuad(xpos, ypos, ci->width, ci->height, ci->x0, ci->y0, ci->x1, ci->y1, m_Faces[(size_t)glyph.faceIdx].textureID, r, g, b, a);
			}
			curX += ci->advance;
		}
	}

	float TextRenderer::GetTextWidthUTF32(std::u32string_view text) const
	{
		if (!m_Initialized)
			return 0.0f;
		float w = 0.0f;
		for (char32_t cp : text)
			w += GetAdvance(static_cast<unsigned int>(cp));
		return w;
	}

	float TextRenderer::GetTextWidth(const std::string& text) const
	{
		if (!m_Initialized)
			return 0.0f;

		float width = 0.0f;
		size_t i = 0;
		while (i < text.size())
		{
			unsigned int cp = DecodeUTF8(text, i);
			if (cp == 0)
				break;
			width += GetAdvance(cp);
		}
		return width;
	}

	float TextRenderer::GetTextHeight() const
	{
		return m_FontSize;
	}

	float TextRenderer::GetFontSize()
	{
		return Get().m_FontSize;
	}

	float TextRenderer::GetAdvance(unsigned int codepoint) const
	{
		if (!m_Initialized || m_Faces.empty())
			return 0.0f;
		if (codepoint == '\t')
			return static_cast<float>(m_TabWidth) * m_CharWidth;
		if (codepoint == '\n' || codepoint == '\r')
			return 0.0f;

		if (codepoint < 128)
		{
			const uint8_t state = m_AsciiAdvanceState[codepoint];
			if (state == 1) return m_AsciiAdvance[codepoint];
			if (state == 2) return 0.0f;

			if (m_AsciiGlyphs[codepoint].faceIdx >= 0)
			{
				const float advance = m_AsciiGlyphs[codepoint].info.advance;
				m_AsciiAdvance[codepoint] = advance;
				m_AsciiAdvanceState[codepoint] = 1;
				return advance;
			}

			for (const auto& face : m_Faces)
			{
				if (stbtt_FindGlyphIndex(&face.info, codepoint) != 0)
				{
					int advance = 0, lsb = 0;
					stbtt_GetCodepointHMetrics(&face.info, codepoint, &advance, &lsb);
					const float value = static_cast<float>(advance) * face.scale;
					m_AsciiAdvance[codepoint] = value;
					m_AsciiAdvanceState[codepoint] = 1;
					return value;
				}
			}

			m_AsciiAdvanceState[codepoint] = 2;
			return 0.0f;
		}

		auto it = m_GlyphCache.find(codepoint);
		if (it != m_GlyphCache.end())
			return it->second.info.advance;

		auto ai = m_AdvanceCache.find(codepoint);
		if (ai != m_AdvanceCache.end())
			return ai->second;

		for (const auto& face : m_Faces)
		{
			if (stbtt_FindGlyphIndex(&face.info, codepoint) != 0)
			{
				int advance = 0, lsb = 0;
				stbtt_GetCodepointHMetrics(&face.info, codepoint, &advance, &lsb);
				const float value = static_cast<float>(advance) * face.scale;
				m_AdvanceCache.emplace(codepoint, value);
				return value;
			}
		}
		return 0.0f;
	}

	float TextRenderer::GetLineHeight() const
	{
		if (!m_Initialized || m_Faces.empty())
			return m_FontSize;
		const FontFace& main = m_Faces[0];
		return static_cast<float>(main.ascent - main.descent + main.lineGap) * main.scale;
	}

	float TextRenderer::GetUTF8CharWidth(char c) const
	{
		if (c == '\t')
			return static_cast<float>(m_TabWidth) * m_CharWidth;
		if (!m_Initialized)
			return m_FontSize * 0.5f;

		const unsigned int cp = static_cast<unsigned char>(c);
		const float adv = GetAdvance(cp);
		if (adv > 0.0f)
			return adv;
		return m_FontSize * 0.5f;
	}

	void TextRenderer::Unload()
	{
		for (auto& face : m_Faces)
		{
			if (face.textureID)
			{
				glDeleteTextures(1, &face.textureID);
				face.textureID = 0;
			}
			face.buffer.clear();
			std::memset(&face.info, 0, sizeof(face.info));
		}
		m_Faces.clear();
		m_GlyphCache.clear();
		m_AdvanceCache.clear();
		m_AsciiGlyphs.fill(CachedGlyph{});
		m_AsciiAdvance.fill(0.0f);
		m_AsciiAdvanceState.fill(0);
		m_GlyphScratch.clear();
		m_ScratchBitmap.clear();

		m_Initialized = false;
		m_FontSize = 0.0f;
		m_CharWidth = 0.0f;
		m_AscentPx = 0.0f;
	}

}
