#include <fxpch.h>
#include "ImeInput.h"

namespace Frostnux {

	std::mutex ImeInput::s_Mutex;
	bool ImeInput::s_Composing = false;
	std::u32string ImeInput::s_Composition;

	namespace {

		std::u32string WideToUtf32(const std::wstring& text)
		{
			std::u32string out;
			out.reserve(text.size());

			for (size_t i = 0; i < text.size(); ++i)
			{
				const uint32_t c = static_cast<uint32_t>(text[i]);

				if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size())
				{
					const uint32_t low = static_cast<uint32_t>(text[i + 1]);
					if (low >= 0xDC00 && low <= 0xDFFF)
					{
						const uint32_t cp = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
						out.push_back(static_cast<char32_t>(cp));
						++i;
						continue;
					}
				}

				out.push_back(static_cast<char32_t>(c));
			}

			return out;
		}

	}

	void ImeInput::BeginComposition()
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		s_Composing = true;
		s_Composition.clear();
	}

	void ImeInput::SetComposition(const std::wstring& text)
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		s_Composing = true;
		s_Composition = WideToUtf32(text);
	}

	void ImeInput::EndComposition()
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		s_Composing = false;
		s_Composition.clear();
	}

	bool ImeInput::IsComposing()
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		return s_Composing;
	}

	std::u32string ImeInput::Composition()
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		return s_Composition;
	}

}