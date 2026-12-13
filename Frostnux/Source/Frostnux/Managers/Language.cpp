#include <fxpch.h>
#include "Frostnux/Managers/Language.h"
#include "Language.h"

namespace Frostnux {

	LanguageType	LanguageManager::s_CurrentLanguageType;
	nlohmann::json	LanguageManager::s_Text = nlohmann::json::object();
	bool			LanguageManager::s_TextLoaded = false;

	const nlohmann::json& LanguageManager::GetText()
	{
		if (!s_TextLoaded)
		{
			s_Text = nlohmann::json::object();

			std::ifstream file("Resources/Languages/" + GetLanguageCode() + ".json");
			if (file)
			{
				try
				{
					file >> s_Text;
				}
				catch (const std::exception& e)
				{
					FX_CORE_ERROR("Language file parse failed: {}", e.what());
					s_Text = nlohmann::json::object();
				}
			}

			s_TextLoaded = true;
		}
		return s_Text;
	}

}
