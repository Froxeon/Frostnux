#include "fxpch.h"
#include "Tab.h"
#include "Frostnux/Language/LanguageRegistry.h"

namespace Frostnux {

	void Tab::RefreshLanguage()
	{
		language = path.empty() ? Language::LangId::Cpp : Language::LanguageOfPath(path);
	}

	void Tab::invalidateHighlight()
	{
		RefreshLanguage();

		highlighter.markAllDirty();
		longestDirty = true;

		symbolBuild.reset();
		symbolBuildRunning = false;
		buildRevision = 0;
		++symbolRevision;
		symbolsDirty = false;
		symbolsDirtyAt = 0.0;

		if (language != Language::LangId::Cpp)
		{
			symbols = SymbolIndex{};
			highlighter.clear();
			return;
		}

		symbols.rebuild(Language::LanguageRegistry::Get().IndexSource(path, textOf(buffer)));
	}

	void Tab::markSymbolsDirty(double now)
	{
		++symbolRevision;
		symbolsDirty = true;
		symbolsDirtyAt = now;
	}

}