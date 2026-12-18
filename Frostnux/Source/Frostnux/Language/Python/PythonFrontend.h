#pragma once

#include "Frostnux/Language/Frontend.h"

namespace Frostnux::Language::Python
{
	class PythonFrontend final : public IFrontend
	{
	public:
		[[nodiscard]] LangId Id() const override { return LangId::Python; }
		[[nodiscard]] std::vector<std::string_view> Extensions() const override;
		[[nodiscard]] bool SupportsIndex() const override { return false; }

		void IndexFile(const IndexRequest& request, std::vector<Definition>& out) override;

		[[nodiscard]] std::vector<Token> Tokenize(std::u32string_view text) const override;

		void HighlightLine(std::u32string_view line, const HighlightState& in, HighlightState& out, std::vector<HighlightSpan>& spans) const override;
	};
}