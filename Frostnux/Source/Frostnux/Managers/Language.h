#pragma once
#include <string>
#include <nlohmann/json.hpp>

namespace Frostnux {

	enum class UiLocale : uint8_t
	{
		en_US,
		zh_CN,
		zh_TW,
		ru_RU,
		hu_HU
	};

	class LanguageManager
	{
	public:
		static UiLocale GetCurrentLanguage() { return s_CurrentUiLocale; }
		static void SetLanguage(UiLocale languageType)
		{
			s_CurrentUiLocale = languageType;
			s_TextLoaded = false;
		}
		static std::string GetLanguageName()
		{
			switch (s_CurrentUiLocale)
			{
			case UiLocale::en_US: return "English (US)";
			case UiLocale::zh_CN: return "简体中文";
			case UiLocale::zh_TW: return "繁體中文";
			case UiLocale::ru_RU: return "Pусский";
			case UiLocale::hu_HU: return "Magyar";
			default: return "Unknown";
			}
		}
		static std::string GetLanguageCode()
		{
			switch (s_CurrentUiLocale)
			{
			case UiLocale::en_US: return "en-US";
			case UiLocale::zh_CN: return "zh-CN";
			case UiLocale::zh_TW: return "zh-TW";
			case UiLocale::ru_RU: return "ru-RU";
			case UiLocale::hu_HU: return "hu-HU";
			default: return "Unknown";
			}
		}

		static const nlohmann::json& GetText();

		static std::string Translate(const std::string& key, const std::string& fallback)
		{
			const auto& table = GetText();
			if (!table.is_object()) return fallback;

			auto it = table.find(key);
			if (it == table.end() || !it->is_string()) return fallback;
			return it->get<std::string>();
		}

		static int GetLanguageCount() { return 5; }
	private:
		LanguageManager() = default;

		LanguageManager(const LanguageManager&) = delete;
		LanguageManager& operator=(const LanguageManager&) = delete;
		LanguageManager(LanguageManager&&) = delete;
		LanguageManager& operator=(LanguageManager&&) = delete;
		LanguageManager& operator=(const LanguageManager&&) = delete;

		static UiLocale s_CurrentUiLocale;
		static nlohmann::json s_Text;
		static bool s_TextLoaded;
	};

}
