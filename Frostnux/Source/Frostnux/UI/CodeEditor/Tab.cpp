#include "fxpch.h"
#include "Tab.h"
#include "Frostnux/Language/Frontend.h"
#include "Frostnux/Language/LanguageRegistry.h"

namespace Frostnux {

	void Tab::RefreshLanguage()
	{
		language = path.empty() ? Language::LangId::Cpp : Language::LanguageOfPath(path);
	}

	Language::IFrontend* Tab::frontend() const
	{
		Language::LanguageRegistry& registry = Language::LanguageRegistry::Get();

		if (!path.empty())
		{
			if (Language::IFrontend* found = registry.ForPath(path))
				return found;
		}

		return registry.Default();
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

		const Language::IFrontend* source = frontend();

		if (path.empty() || !source || !source->SupportsIndex())
		{
			symbols = SymbolIndex{};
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