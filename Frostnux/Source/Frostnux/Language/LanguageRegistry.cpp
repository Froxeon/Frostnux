#include <fxpch.h>
#include "Frostnux/Language/LanguageRegistry.h"
#include "Frostnux/Language/Cpp/CppFrontend.h"
#include "Frostnux/Language/Python/PythonFrontend.h"

#include <algorithm>
#include <cctype>

namespace Frostnux::Language
{
	namespace
	{
		std::string_view ExtensionOf(std::string_view path) noexcept
		{
			const std::size_t dot = path.find_last_of('.');
			if (dot == std::string_view::npos || dot + 1 >= path.size())
				return {};

			std::string_view ext = path.substr(dot + 1);

			for (char c : ext)
			{
				if (c == '/' || c == '\\')
					return {};
			}

			return ext;
		}
	}

	LanguageRegistry& LanguageRegistry::Get()
	{
		static LanguageRegistry registry;
		static const bool initialized =
			(registry.Register(std::make_unique<Cpp::CppFrontend>()),
			 registry.Register(std::make_unique<Python::PythonFrontend>()),
			 true);

		(void)initialized;
		return registry;
	}

	void LanguageRegistry::Register(std::unique_ptr<IFrontend> frontend)
	{
		if (!frontend)
			return;

		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		m_Frontends.push_back(std::move(frontend));
	}

	IFrontend* LanguageRegistry::For(LangId id) const
	{
		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		for (const auto& frontend : m_Frontends)
		{
			if (frontend->Id() == id)
				return frontend.get();
		}

		return nullptr;
	}

	IFrontend* LanguageRegistry::ForPath(std::string_view path) const
	{
		std::string_view ext = ExtensionOf(path);
		if (ext.empty())
			return nullptr;

		std::string lowered(ext);
		std::transform(lowered.begin(), lowered.end(), lowered.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		for (const auto& frontend : m_Frontends)
		{
			for (std::string_view candidate : frontend->Extensions())
			{
				if (candidate == lowered)
					return frontend.get();
			}
		}

		return nullptr;
	}

	IFrontend* LanguageRegistry::Default() const
	{
		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		if (m_Frontends.empty())
			return nullptr;

		return m_Frontends.front().get();
	}

	std::vector<Definition> LanguageRegistry::IndexSource(std::string_view path, std::u32string_view text) const
	{
		IndexRequest request;
		request.path = std::string(path);
		request.text = text;
		return IndexSource(request);
	}

	std::vector<Definition> LanguageRegistry::IndexSource(const IndexRequest& request) const
	{
		std::vector<Definition> defs;

		IFrontend* frontend = ForPath(request.path);
		if (!frontend)
			return defs;

		frontend->IndexFile(request, defs);
		return defs;
	}

	std::vector<Token> LanguageRegistry::Tokenize(std::string_view path, std::u32string_view text) const
	{
		std::vector<Token> tokens;

		IFrontend* frontend = ForPath(path);

		if (!frontend)
			frontend = Default();

		if (!frontend)
			return tokens;

		tokens = frontend->Tokenize(text);
		return tokens;
	}

	LangId LanguageOfPath(std::string_view path) noexcept
	{
		IFrontend* frontend = LanguageRegistry::Get().ForPath(path);
		return frontend ? frontend->Id() : LangId::Unknown;
	}
}