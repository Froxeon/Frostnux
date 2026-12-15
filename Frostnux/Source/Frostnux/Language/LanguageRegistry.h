#pragma once

#include "Frostnux/Language/Frontend.h"

#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Language
{
	class LanguageRegistry
	{
	public:
		static LanguageRegistry& Get();

		void Register(std::unique_ptr<IFrontend> frontend);

		[[nodiscard]] IFrontend* For(LangId id) const;
		[[nodiscard]] IFrontend* ForPath(std::string_view path) const;
		[[nodiscard]] IFrontend* Default() const;

		[[nodiscard]] std::vector<Definition> IndexSource(std::string_view path, std::u32string_view text) const;
		[[nodiscard]] std::vector<Definition> IndexSource(const IndexRequest& request) const;

		[[nodiscard]] std::vector<Token> Tokenize(std::string_view path, std::u32string_view text) const;

	private:
		LanguageRegistry() = default;

		mutable std::shared_mutex				m_Mutex;
		std::vector<std::unique_ptr<IFrontend>>	m_Frontends;
	};

	[[nodiscard]] LangId LanguageOfPath(std::string_view path) noexcept;
}