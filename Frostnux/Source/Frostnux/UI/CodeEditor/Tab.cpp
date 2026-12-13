#include "fxpch.h"
#include "Tab.h"
#include "Frostnux/Language/LanguageRegistry.h"

namespace Frostnux {

	void Tab::invalidateHighlight()
	{
		highlighter.markAllDirty();
		longestDirty = true;
		symbols.rebuild(Language::LanguageRegistry::Get().IndexSource(path, textOf(buffer)));
		symbolsDirty = false;
		symbolsDirtyAt = 0.0;
	}

	void Tab::markSymbolsDirty(double now)
	{
		symbolsDirty = true;
		symbolsDirtyAt = now;
	}

}