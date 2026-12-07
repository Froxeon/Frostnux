#include "fxpch.h"
#include "ProjectIndex.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <mutex>

namespace Frostnux {

	namespace fs = std::filesystem;

	namespace {

		bool IsCodeFile(const fs::path& p)
		{
			static const std::unordered_set<std::string> exts =
			{
				".cpp", ".c", ".cc", ".cxx",
				".h", ".hpp", ".hxx", ".hh",
			};
			return exts.count(p.extension().string()) > 0;
		}

		std::string NormalizePath(const std::string& path)
		{
			std::error_code ec;
			auto p = fs::weakly_canonical(path, ec);
			if (ec) return path;
			return p.generic_string();
		}

	}

	ProjectIndex::~ProjectIndex()
	{
		WaitScan();
	}

	void ProjectIndex::WaitScan()
	{
		if (m_ScanThread.joinable())
			m_ScanThread.join();
	}

	void ProjectIndex::Scan()
	{
		if (m_Root.empty())
			return;

		Data built;
		ScanDir(m_Root, built);

		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		m_Data = std::move(built);

		for (const auto& path : m_PendingReindex)
			IndexFileInto(path, m_Data);

		m_PendingReindex.clear();
	}

	void ProjectIndex::ScanAsync()
	{
		if (m_Scanning.load(std::memory_order_acquire))
			return;
		if (m_Root.empty())
			return;

		WaitScan();

		const std::string root = m_Root;

		m_Scanning.store(true, std::memory_order_release);
		m_ScanThread = std::thread([this, root]()
			{
				Data built;
				ScanDir(root, built);

				{
					std::unique_lock<std::shared_mutex> lock(m_Mutex);
					m_Data = std::move(built);

					for (const auto& path : m_PendingReindex)
						IndexFileInto(path, m_Data);

					m_PendingReindex.clear();
				}

				m_Scanning.store(false, std::memory_order_release);
			});
	}

	void ProjectIndex::ScanDir(const std::string& dir, Data& out) const
	{
		std::error_code ec;
		fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
		if (ec) return;

		for (const auto& entry : it)
		{
			const auto& p = entry.path();
			const std::string name = p.filename().string();

			if (name == ".git" || name == "build" || name == "bin" || name == "bin-int" || name == ".fx" || name == "Binaries" || name == "Intermediate" || name == "Intermediates" || name == "Binaries-Intermediates" || name == "node_modules" || name == ".vs" || name == "vendor" || name == ".vscode" || (!name.empty() && name[0] == '.'))
				continue;

			std::error_code ec2;
			if (entry.is_directory(ec2))
			{
				ScanDir(p.generic_string(), out);
			}
			else if (entry.is_regular_file(ec2))
			{
				if (IsCodeFile(p))
					IndexFileInto(p.generic_string(), out);
			}
		}
	}

	void ProjectIndex::IndexFile(const std::string& path)
	{
		if (m_Scanning.load(std::memory_order_acquire))
		{
			std::unique_lock<std::shared_mutex> lock(m_Mutex);
			m_PendingReindex.push_back(NormalizePath(path));
			return;
		}

		const std::string key = NormalizePath(path);

		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		IndexFileInto(key, m_Data);
	}

	void ProjectIndex::IndexFileInto(const std::string& path, Data& out) const
	{
		const std::string key = NormalizePath(path);

		RemoveFileFrom(key, out);

		std::ifstream file(key, std::ios::binary | std::ios::ate);
		if (!file) return;

		const std::streamsize size = file.tellg();
		file.seekg(0, std::ios::beg);

		std::string content(static_cast<size_t>(size), '\0');
		if (!file.read(content.data(), size)) return;

		if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF && static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF)
			content.erase(0, 3);

		TextBuffer buf;
		const std::u32string text = utf8_to_u32(content);
		buf.setText(text);

		const std::vector<Semantic::Token> tokens = Semantic::Lexer::Tokenize(text);

		auto idx = std::make_shared<SymbolIndex>();
		idx->rebuild(buf);

		out.m_Declarations.IndexFile(key, text, tokens);

		idx->forEachSymbol([&](const Symbol& s)
			{
				out.m_NameToFiles[s.name].push_back(key);
			});

		std::vector<std::string> includes;
		ParseIncludes(key, buf, includes);

		out.m_Indices[key] = std::move(idx);
		out.m_Includes[key] = std::move(includes);
	}

	void ProjectIndex::RemoveFile(const std::string& path)
	{
		const std::string key = NormalizePath(path);

		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		RemoveFileFrom(key, m_Data);
	}

	void ProjectIndex::RemoveFileFrom(const std::string& path, Data& out) const
	{
		const std::string key = NormalizePath(path);

		auto it = out.m_Indices.find(key);
		if (it != out.m_Indices.end())
		{
			it->second->forEachSymbol([&](const Symbol& s)
				{
					auto nit = out.m_NameToFiles.find(s.name);
					if (nit == out.m_NameToFiles.end()) return;
					auto& v = nit->second;
					v.erase(std::remove(v.begin(), v.end(), key), v.end());
					if (v.empty()) out.m_NameToFiles.erase(nit);
				});
			out.m_Indices.erase(it);
		}
		out.m_Includes.erase(key);
		out.m_Declarations.RemoveFile(key);
	}

	void ProjectIndex::ParseIncludes(const std::string& path, const TextBuffer& buffer, std::vector<std::string>& out) const
	{
		const fs::path dir = fs::path(path).parent_path();
		const int n = buffer.lineCount();

		for (int i = 0; i < n; ++i)
		{
			auto line = buffer.line(i);
			if (line.empty()) continue;

			size_t k = 0;
			while (k < line.size() && (line[k] == U' ' || line[k] == U'\t')) ++k;
			if (k >= line.size() || line[k] != U'#') continue;
			++k;
			while (k < line.size() && (line[k] == U' ' || line[k] == U'\t')) ++k;

			constexpr std::u32string_view kw = U"include";
			if (k + kw.size() > line.size()) continue;
			if (line.substr(k, kw.size()) != kw) continue;
			k += kw.size();
			while (k < line.size() && (line[k] == U' ' || line[k] == U'\t')) ++k;
			if (k >= line.size()) continue;

			const char32_t open = line[k];
			char32_t close;
			bool isSystem;
			if (open == U'"') { close = U'"'; isSystem = false; }
			else if (open == U'<') { close = U'>'; isSystem = true; }
			else continue;

			++k;
			const size_t start = k;
			while (k < line.size() && line[k] != close) ++k;
			if (k >= line.size()) continue;

			const std::string incStr = u32_to_utf8(line.substr(start, k - start));
			if (isSystem) continue;

			std::error_code ec;
			fs::path resolved = dir / incStr;
			if (!fs::exists(resolved, ec) && !m_Root.empty())
			{
				fs::path alt = fs::path(m_Root) / incStr;
				if (fs::exists(alt, ec)) resolved = alt;
				else continue;
			}

			out.push_back(NormalizePath(resolved.generic_string()));
		}
	}

	std::vector<SymbolMatch> ProjectIndex::FindSymbol(std::u32string_view name, const std::string& fromFile, int maxResults) const
	{
		std::vector<SymbolMatch> out;
		const std::string fromKey = NormalizePath(fromFile);

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		const std::vector<std::string>* candidates = nullptr;
		{
			auto it = m_Data.m_NameToFiles.find(std::u32string(name));
			if (it == m_Data.m_NameToFiles.end()) return out;
			candidates = &it->second;
		}

		for (const auto& path : *candidates)
		{
			if (path != fromKey) continue;
			auto ij = m_Data.m_Indices.find(path);
			if (ij == m_Data.m_Indices.end()) continue;
			if (const Symbol* s = ij->second->findSymbolAnywhere(name))
				out.push_back({ ij->second, s, path, 0 });
			break;
		}

		std::unordered_set<std::string> includeSet;
		{
			auto it = m_Data.m_Includes.find(fromKey);
			if (it != m_Data.m_Includes.end())
			{
				for (const auto& inc : it->second)
				{
					includeSet.insert(inc);
					auto ij = m_Data.m_Indices.find(inc);
					if (ij == m_Data.m_Indices.end()) continue;
					if (const Symbol* s = ij->second->findSymbolAnywhere(name))
						out.push_back({ ij->second, s, inc, 1 });
				}
			}
		}

		std::unordered_set<std::string> seen;
		seen.insert(fromKey);
		seen.insert(includeSet.begin(), includeSet.end());

		for (const auto& path : *candidates)
		{
			if (seen.count(path)) continue;
			auto ij = m_Data.m_Indices.find(path);
			if (ij == m_Data.m_Indices.end()) continue;
			if (const Symbol* s = ij->second->findSymbolAnywhere(name))
			{
				out.push_back({ ij->second, s, path, 2 });
				if (static_cast<int>(out.size()) >= maxResults * 2) break;
			}
		}

		std::stable_sort(out.begin(), out.end(),
			[](const SymbolMatch& a, const SymbolMatch& b)
			{
				return a.priority < b.priority;
			});

		if (static_cast<int>(out.size()) > maxResults) out.resize(maxResults);
		return out;
	}

	std::vector<Semantic::DeclarationHit> ProjectIndex::FindDeclaration(std::string_view name, int maxResults) const
	{
		std::shared_lock<std::shared_mutex> lock(m_Mutex);
		return m_Data.m_Declarations.FindByName(name, static_cast<std::size_t>(maxResults));
	}

	bool ProjectIndex::IsIndexed(const std::string& path) const
	{
		const std::string key = NormalizePath(path);
		std::shared_lock<std::shared_mutex> lock(m_Mutex);
		return m_Data.m_Indices.count(key) > 0;
	}

	size_t ProjectIndex::FileCount() const
	{
		std::shared_lock<std::shared_mutex> lock(m_Mutex);
		return m_Data.m_Indices.size();
	}

}