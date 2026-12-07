#pragma once
#include <string>
#include <mutex>

namespace Frostnux {

	class ImeInput
	{
	public:
		static void BeginComposition();
		static void SetComposition(const std::wstring& text);
		static void EndComposition();

		static bool IsComposing();
		static std::u32string Composition();
	private:
		static std::mutex s_Mutex;
		static bool s_Composing;
		static std::u32string s_Composition;
	};

}