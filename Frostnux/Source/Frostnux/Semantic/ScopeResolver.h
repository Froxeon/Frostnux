#pragma once

#include <memory>
#include <string_view>
#include <vector>

namespace Frostnux {

	class SymbolIndex;
}

namespace Frostnux::Semantic {

	struct SymbolScopeRef
	{
		std::shared_ptr<const SymbolIndex>	owner;
		int									scope = -1;

		[[nodiscard]] bool valid() const { return owner && scope >= 0; }
	};

	class IScopeResolver
	{
	public:
		virtual ~IScopeResolver() = default;

		[[nodiscard]] virtual SymbolScopeRef ResolveScope(std::u32string_view qualified, std::string_view fromFile) const = 0;

		virtual void ResolveScopeAll(std::u32string_view qualified, std::string_view fromFile, std::vector<SymbolScopeRef>& out) const
		{
			out.clear();

			const SymbolScopeRef ref = ResolveScope(qualified, fromFile);

			if (ref.valid())
				out.push_back(ref);
		}
	};
}