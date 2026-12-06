#pragma once
#include <string>
#include <nlohmann/json.hpp>

namespace Frostnux {

	enum class LanguageType : uint8_t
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
		static LanguageType GetCurrentLanguage() { return s_CurrentLanguageType; }
		static void SetLanguage(LanguageType languageType)
		{
			s_CurrentLanguageType = languageType;
			s_TextLoaded = false;
		}
		static std::string GetLanguageName()
		{
			switch (s_CurrentLanguageType)
			{
			case LanguageType::en_US: return "English (US)";
			case LanguageType::zh_CN: return "简体中文";
			case LanguageType::zh_TW: return "繁體中文";
			case LanguageType::ru_RU: return "Pусский";
			case LanguageType::hu_HU: return "Magyar";
			default: return "Unknown";
			}
		}
		static std::string GetLanguageCode()
		{
			switch (s_CurrentLanguageType)
			{
			case LanguageType::en_US: return "en-US";
			case LanguageType::zh_CN: return "zh-CN";
			case LanguageType::zh_TW: return "zh-TW";
			case LanguageType::ru_RU: return "ru-RU";
			case LanguageType::hu_HU: return "hu-HU";
			default: return "Unknown";
			}
		}

		// 返回当前语言的文本表，只在首次访问或切换语言后读盘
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

		static LanguageType s_CurrentLanguageType;
		static nlohmann::json s_Text;
		static bool s_TextLoaded;
	};

}
