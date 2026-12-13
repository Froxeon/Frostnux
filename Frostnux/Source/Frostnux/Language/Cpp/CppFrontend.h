#pragma once

#include "Frostnux/Language/Frontend.h"

namespace Frostnux::Language::Cpp
{
	class CppFrontend final : public IFrontend
	{
	public:
		[[nodiscard]] LangId Id() const override { return LangId::Cpp; }
		[[nodiscard]] std::vector<std::string_view> Extensions() const override;

		void IndexFile(const IndexRequest& request, std::vector<Definition>& out) override;
	};
}