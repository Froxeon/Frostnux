#pragma once
#include <string>
#include <tuple>

namespace Frostnux
{

	enum class Theme : uint8_t
	{
		// Dark
		Dark = 0,
		Iron,
		// Light
		Paper,
		Frost,
		// High contrast
		Contrast
	};

	class ThemeManager
	{
	public:
		static Theme GetCurrentTheme() { return s_CurrentTheme; }
		static void SetTheme(Theme theme) { s_CurrentTheme = theme; }
		static bool IsDarkTheme() { return (s_CurrentTheme == Theme::Dark || s_CurrentTheme == Theme::Iron || s_CurrentTheme == Theme::Contrast); }
		static bool IsContrastTheme() { return s_CurrentTheme == Theme::Contrast; }
		static bool IsLightTheme() { return !IsDarkTheme(); }

		static float Foreground() { return IsDarkTheme() ? 1.0f : 0.0f; }
		static float ForegroundSoft() { return IsDarkTheme() ? 0.9f : 0.1f; }
		static float TextOnSurface() { return IsDarkTheme() ? 0.95f : 0.05f; }
		static float SurfaceBase() { return IsDarkTheme() ? 0.10f : 0.90f; }

		static float HoverDelta()
		{
			if (IsContrastTheme()) return 0.20f;
			return IsDarkTheme() ? 0.05f : -0.05f;
		}

		static float Tone(float contrastValue, float darkValue, float lightValue)
		{
			if (IsContrastTheme()) return contrastValue;
			return IsDarkTheme() ? darkValue : lightValue;
		}
		static std::tuple<float, float, float> GetBGColor()
		{
			switch (s_CurrentTheme)
			{
			case Theme::Dark:
				return { 0.01f, 0.01f, 0.02f };
			case Theme::Paper:
				return { 1.0f, 0.97f, 0.93f };
			case Theme::Frost:
				return { 0.87f, 0.87f, 0.9f };
			case Theme::Iron:
				return { 0.01f, 0.03f, 0.07f };
			case Theme::Contrast:
				return { 0.0f, 0.0f, 0.0f };
			}
			return { 0.0f, 0.0f, 0.0f };
		}
		static std::string GetThemeName()
		{
			switch (s_CurrentTheme)
			{
			case Theme::Dark:   return "Dark";
			case Theme::Paper:  return "Paper";
			case Theme::Frost:  return "Frost";
			case Theme::Iron:   return "Iron";
			case Theme::Contrast: return "Contrast";
			}
			return "Unknown";
		}
		static int GetThemeCount() { return 5; }
	private:
		ThemeManager() = default;

		ThemeManager(const ThemeManager&) = delete;
		ThemeManager& operator=(const ThemeManager&) = delete;
		ThemeManager(ThemeManager&&) = delete;
		ThemeManager& operator=(ThemeManager&&) = delete;
		ThemeManager& operator=(const ThemeManager&&) = delete;

		static Theme s_CurrentTheme;
	};

}
