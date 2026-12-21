#include "fxpch.h"
#include "Frostnux/ProjectService/ProjectIndex.h"
#include "Frostnux/Language/LanguageRegistry.h"
#include "Frostnux/Language/FileTable.h"
#include "Frostnux/Language/Usr.h"
#include "Frostnux/Semantic/MemberResolver.h"
#include "Frostnux/Semantic/StdLibrary.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <chrono>
#include <mutex>

namespace Frostnux {

	namespace fs = std::filesystem;

	namespace {

		bool IsCodeFile(const fs::path& p)
		{
			return Language::LanguageRegistry::Get().ForPath(p.generic_string()) != nullptr;
		}

		bool IsIgnoredDirectoryName(const std::string& name)
		{
			static constexpr std::string_view kIgnored[] =
			{
				".git", "build", "bin", "bin-int", ".fx", "Binaries", "Intermediate", "Intermediates",
				"Binaries-Intermediates", "node_modules", ".vs", "vendor", "Resources", ".vscode",
			};

			for (std::string_view ignored : kIgnored)
			{
				if (name == ignored)
					return true;
			}

			return !name.empty() && name[0] == '.';
		}

		std::string NormalizePath(const std::string& path)
		{
			std::error_code ec;
			auto p = fs::weakly_canonical(path, ec);
			if (ec) return path;
			return p.generic_string();
		}

		std::string ModuleNameOf(const std::string& root, const std::string& path)
		{
			if (root.empty() || path.empty())
				return {};

			std::error_code rootEc;
			std::error_code fileEc;

			const fs::path rootPath = fs::weakly_canonical(root, rootEc);
			const fs::path filePath = fs::weakly_canonical(path, fileEc);

			if (rootEc || fileEc)
				return {};

			const fs::path rel = filePath.lexically_relative(rootPath);

			if (rel.empty() || *rel.begin() == "..")
				return {};

			std::vector<std::string> parts;

			for (const auto& part : rel)
			{
				if (part == ".")
					continue;

				parts.push_back(part.string());
			}

			if (parts.empty())
				return {};

			std::string file = parts.back();
			parts.pop_back();

			const std::size_t dot = file.rfind('.');

			if (dot != std::string::npos)
				file.resize(dot);

			if (!file.empty() && file != "__init__")
				parts.push_back(file);

			std::string out;

			for (const auto& p : parts)
			{
				if (p.empty())
					continue;

				if (!out.empty())
					out.push_back('.');

				out += p;
			}

			return out;
		}

		bool IsHeaderPath(const std::string& path)
		{
			const std::size_t dot = path.find_last_of('.');
			if (dot == std::string::npos)
				return false;

			const std::string ext = path.substr(dot);
			return ext == ".h" || ext == ".hpp" || ext == ".hxx" || ext == ".hh";
		}

		int RankOf(const Semantic::UsrEntry& e, const std::string& fromKey, const std::unordered_set<std::string>& imports)
		{
			if (e.kind == Language::SymbolKind::Alias)
				return 8;

			if (!fromKey.empty() && e.path == fromKey)
				return 0;

			if (imports.count(e.path))
				return 1;

			const bool body = e.hasBody;

			if (IsHeaderPath(e.path))
				return body ? 2 : 1;

			return body ? 3 : 4;
		}

	}

	ProjectIndex::ProjectIndex()
	{
		SeedStd(m_Data);
		m_BodyThread = std::thread([this]() { BodyLoop(); });
	}

	ProjectIndex::~ProjectIndex()
	{
		{
			std::lock_guard<std::mutex> guard(m_BodyMutex);
			m_BodyStop = true;
		}

		m_BodyWork.notify_all();

		if (m_BodyThread.joinable())
			m_BodyThread.join();

		m_BodyIdle.notify_all();
		WaitScan();
	}

	void ProjectIndex::BodyLoop()
	{
		for (;;)
		{
			std::string path;

			{
				std::unique_lock<std::mutex> guard(m_BodyMutex);
				m_BodyWork.wait(guard, [this] { return m_BodyStop || !m_BodyQueue.empty(); });

				if (m_BodyStop)
					return;

				path = std::move(m_BodyQueue.front());
				m_BodyQueue.pop_front();
				m_BodyBusy = true;
			}

			while (m_Scanning.load(std::memory_order_acquire))
			{
				{
					std::lock_guard<std::mutex> guard(m_BodyMutex);

					if (m_BodyStop)
						return;
				}

				std::this_thread::sleep_for(std::chrono::milliseconds(15));
			}

			IndexFileBodies(path);

			{
				std::lock_guard<std::mutex> guard(m_BodyMutex);
				m_BodyBusy = false;
				m_BodyQueued.erase(path);
			}

			m_BodyIdle.notify_all();
		}
	}

	void ProjectIndex::WarmBodies()
	{
		std::vector<std::string> pending;

		{
			std::shared_lock<std::shared_mutex> lock(m_Mutex);

			const std::string stdKey = u32_to_utf8(Semantic::StdPath);

			for (const auto& file : m_Data.m_Usr.Files())
			{
				if (file == stdKey || m_BodyFiles.contains(file))
					continue;

				pending.push_back(file);
			}
		}

		if (pending.empty())
			return;

		{
			std::lock_guard<std::mutex> guard(m_BodyMutex);

			for (auto& file : pending)
			{
				if (m_BodyStop || !m_BodyQueued.insert(file).second)
					continue;

				m_BodyQueue.push_back(std::move(file));
			}
		}

		m_BodyWork.notify_one();
	}

	void ProjectIndex::WaitBodies()
	{
		std::unique_lock<std::mutex> guard(m_BodyMutex);
		m_BodyIdle.wait(guard, [this] { return m_BodyStop || (m_BodyQueue.empty() && !m_BodyBusy); });
	}

	bool ProjectIndex::IsWarmingBodies() const
	{
		std::lock_guard<std::mutex> guard(m_BodyMutex);
		return m_BodyBusy || !m_BodyQueue.empty();
	}

	void ProjectIndex::SeedStd(Data& out) const
	{
		std::vector<Language::Definition> defs = Semantic::StdDefinitions();
		out.m_Usr.AddFile(u32_to_utf8(Semantic::StdPath), std::move(defs));

		std::vector<Language::Definition> pyDefs;

		for (const auto& d : Semantic::PyStdDefinitions())
		{
			const std::size_t dot = d.qualifiedName.find(U'.');

			if (dot == std::u32string::npos)
			{
				if (out.m_Usr.FindQualified(d.qualifiedName))
					continue;

				pyDefs.push_back(d);
				continue;
			}

			const std::u32string_view top(d.qualifiedName.data(), dot);

			if (out.m_Usr.FindQualified(top))
				continue;

			pyDefs.push_back(d);
		}

		out.m_Usr.AddFile(u32_to_utf8(Semantic::PyStdPath), std::move(pyDefs));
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

		{
			std::unique_lock<std::shared_mutex> lock(m_Mutex);
			m_Data = std::move(built);
			SeedStd(m_Data);
			m_BodyFiles.clear();

			for (const auto& path : m_PendingReindex)
				IndexFileInto(path, m_Data);

			m_PendingReindex.clear();

			ExpandStars(m_Data);
		}

		WarmBodies();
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
					SeedStd(m_Data);
					m_BodyFiles.clear();

					for (const auto& path : m_PendingReindex)
						IndexFileInto(path, m_Data);

					m_PendingReindex.clear();

				ExpandStars(m_Data);
				}

				m_Scanning.store(false, std::memory_order_release);

				WarmBodies();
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

			if (IsIgnoredDirectoryName(name))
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

		{
			std::unique_lock<std::shared_mutex> lock(m_Mutex);
			IndexFileInto(key, m_Data);
			ExpandStars(m_Data);
			m_BodyFiles.erase(key);
		}

		WarmBodies();
	}

	bool ProjectIndex::IndexFileBodies(const std::string& path)
	{
		if (m_Scanning.load(std::memory_order_acquire))
			return false;

		const std::string key = NormalizePath(path);

		std::u32string text;
		std::string error;

		if (!Language::LoadFileText(key, text, error))
			return false;

		return IndexFileBodies(key, text);
	}

	bool ProjectIndex::IndexFileBodies(const std::string& path, std::u32string_view text)
	{
		if (m_Scanning.load(std::memory_order_acquire))
			return false;

		if (text.empty())
			return false;

		const std::string key = NormalizePath(path);

		std::vector<std::string> includes;
		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		IndexUsrFile(key, text, includes, m_Data, true);
		m_Data.m_Includes[key] = std::move(includes);
		m_BodyFiles.insert(key);

		return true;
	}

	std::vector<Semantic::CompletionItem> ProjectIndex::CompleteMembers(const std::string& path, std::u32string_view text, std::size_t caret) const
	{
		const std::string key = NormalizePath(path);

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		const std::u32string scope = Semantic::EnclosingRecordUsr(m_Data.m_Usr, key, static_cast<uint32_t>(caret));

		return Semantic::CompleteMembers(m_Data.m_Usr, text, caret, key, scope);
	}

	std::vector<Semantic::CompletionItem> ProjectIndex::CompleteSymbols(const std::string& path, std::u32string_view prefix, std::size_t limit) const
	{
		if (prefix.empty())
			return {};

		const std::string key = NormalizePath(path);

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		return Semantic::CompleteSymbols(m_Data.m_Usr, prefix, key, limit);
	}
	std::vector<Semantic::ReferenceHit> ProjectIndex::FindReferences(std::u32string_view name, const std::string& fromFile, std::size_t limit)
	{
		std::vector<Semantic::ReferenceHit> out;

		std::vector<std::string> files;

		{
			std::shared_lock<std::shared_mutex> lock(m_Mutex);
			files = m_Data.m_Usr.Files();
		}

		const std::string fromKey = NormalizePath(fromFile);
		const std::string stdKey = u32_to_utf8(Semantic::StdPath);

		WarmBodies();
		WaitBodies();

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		const std::vector<Semantic::UsrHit> hits = m_Data.m_Usr.FindByName(name, fromKey, 32);

		const Semantic::UsrEntry* target = nullptr;
		const Semantic::UsrEntry* stdFallback = nullptr;

		for (const auto& h : hits)
		{
			if (!h.entry)
				continue;

			if (h.entry->usr.find(U"@B@") != std::u32string::npos)
				continue;

			if (h.entry->path == stdKey)
			{
				if (!stdFallback)
					stdFallback = h.entry;

				continue;
			}

			if (!target)
				target = h.entry;

			if (h.entry->path == fromKey)
			{
				target = h.entry;
				break;
			}
		}

		if (!target)
			target = stdFallback;

		if (!target)
			return out;

		return Semantic::FindReferences(m_Data.m_Usr, files, target->usr, limit);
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

		if (has_utf8_bom(content))
			content.erase(0, kUtf8BomLength);

		const std::u32string text = utf8_to_u32(content);

		std::vector<std::string> includes;
		std::vector<Language::ImportSpec> imports;
		std::vector<Language::Definition> defs = IndexDefs(key, text, includes, false, &imports);

		auto idx = std::make_shared<SymbolIndex>();
		idx->rebuild(defs);

		idx->forEachSymbol([&](const Symbol& s)
			{
				out.m_NameToFiles[s.name].push_back(key);
			});

		out.m_Usr.AddFile(key, std::move(defs));
		out.m_Indices[key] = std::move(idx);
		out.m_Includes[key] = std::move(includes);

		for (const auto& spec : imports)
		{
			if (spec.star && !spec.module.empty())
				out.m_Stars[key].push_back(spec.module);
		}
	}

	std::vector<Language::Definition> ProjectIndex::IndexDefs(const std::string& path, std::u32string_view text, std::vector<std::string>& includes, bool withBodies, std::vector<Language::ImportSpec>* importsOut) const
	{
		Language::IndexRequest request;
		request.path = path;
		request.moduleName = ModuleNameOf(m_Root, path);
		request.text = text;
		request.indexBodies = withBodies;
		request.includesOut = &includes;
		request.importsOut = importsOut;

		if (!m_Root.empty())
			request.includeDirs.emplace_back(m_Root);

		for (const auto& d : m_IncludeDirs)
			request.includeDirs.emplace_back(d);

		for (const auto& d : m_SystemDirs)
			request.systemDirs.emplace_back(d);

		return Language::LanguageRegistry::Get().IndexSource(request);
	}

	std::vector<Language::Definition> ProjectIndex::IndexEditingDefs(const std::string& path, std::u32string_view text) const
	{
		std::vector<std::string> includes;
		return IndexDefs(path, text, includes, true);
	}

	void ProjectIndex::IndexUsrFile(const std::string& path, std::u32string_view text, std::vector<std::string>& includes, Data& out, bool withBodies) const
	{
		std::vector<Language::Definition> defs = IndexDefs(path, text, includes, withBodies);
		out.m_Usr.AddFile(path, std::move(defs));
	}

	void ProjectIndex::ExpandStars(Data& out) const
	{
		if (out.m_Stars.empty())
			return;

		for (const auto& entry : out.m_Stars)
		{
			const std::string& path = entry.first;

			std::vector<const Semantic::UsrEntry*> own;
			out.m_Usr.CollectFileEntries(path, own);

			std::u32string fileModuleUsr;
			std::u32string fileModuleQual;

			for (const auto* e : own)
			{
				if (e->kind == Language::SymbolKind::Module)
				{
					fileModuleUsr = e->usr;
					fileModuleQual = e->qualifiedName;
				}
			}

			if (fileModuleUsr.empty())
				continue;

			std::unordered_set<std::u32string> present;

			for (const auto* e : own)
				present.insert(e->name);

			std::vector<Language::Definition> added;

			for (const auto& module : entry.second)
			{
				const std::u32string moduleWide(module.begin(), module.end());

				const Semantic::UsrEntry* target = out.m_Usr.FindQualified(moduleWide);

				if (!target)
					continue;

				const std::vector<Semantic::UsrEntry>* children = out.m_Usr.ChildrenOf(target->usr);

				if (!children)
					continue;

				for (const auto& child : *children)
				{
					if (child.name.empty() || child.name[0] == U'_')
						continue;

					if (child.kind == Language::SymbolKind::Module)
						continue;

					if (!present.insert(child.name).second)
						continue;

					const std::u32string usr = Language::UsrAppend(fileModuleUsr, Language::UsrSigil::Alias, child.name);

					if (out.m_Usr.BestDefinition(usr, path) != nullptr)
						continue;

					Language::Definition d;
					d.usr = usr;
					d.parentUsr = fileModuleUsr;
					d.qualifiedName = fileModuleQual.empty() ? child.name : fileModuleQual + U"." + child.name;
					d.typeText = moduleWide + U"." + child.name;
					d.kind = Language::SymbolKind::Alias;

					added.push_back(std::move(d));
				}
			}

			if (!added.empty())
				out.m_Usr.AppendFile(path, std::move(added));
		}
	}

	void ProjectIndex::RemoveFile(const std::string& path)
	{
		const std::string key = NormalizePath(path);

		std::unique_lock<std::shared_mutex> lock(m_Mutex);
		RemoveFileFrom(key, m_Data);
		m_BodyFiles.erase(key);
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
		out.m_Stars.erase(key);
		out.m_Usr.RemoveFile(key);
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

	std::vector<SymbolLocation> ProjectIndex::FindDefinitions(std::u32string_view name, const std::string& fromFile, int maxResults) const
	{
		std::vector<SymbolLocation> out;
		const std::string fromKey = NormalizePath(fromFile);

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		std::unordered_set<std::string> imports;
		{
			auto it = m_Data.m_Includes.find(fromKey);

			if (it != m_Data.m_Includes.end())
				imports.insert(it->second.begin(), it->second.end());
		}

		const std::vector<Semantic::UsrHit> hits = m_Data.m_Usr.FindByName(name, fromKey, 64);

		std::vector<std::pair<int, const Semantic::UsrEntry*>> ranked;
		ranked.reserve(hits.size());

		for (const auto& h : hits)
		{
			if (!h.entry)
				continue;

			ranked.emplace_back(RankOf(*h.entry, fromKey, imports), h.entry);
		}

		std::stable_sort(ranked.begin(), ranked.end(),
			[](const auto& a, const auto& b) { return a.first < b.first; });

		for (const auto& r : ranked)
		{
			const Semantic::UsrEntry& e = *r.second;

			SymbolLocation loc;
			loc.path = e.path;
			loc.line = e.line;
			loc.column = e.column;
			loc.offset = e.offset;
			loc.kind = e.kind;

			bool duplicate = false;
			for (const auto& o : out)
			{
				if (o.path == loc.path && o.line == loc.line)
				{
					duplicate = true;
					break;
				}
			}

			if (duplicate)
				continue;

			out.push_back(std::move(loc));

			if (static_cast<int>(out.size()) >= maxResults)
				break;
		}

		return out;
	}

	bool ProjectIndex::FindDefinition(std::u32string_view name, const std::string& fromFile, SymbolLocation& out) const
	{
		const std::vector<SymbolLocation> defs = FindDefinitions(name, fromFile, 1);

		if (defs.empty())
			return false;

		out = defs.front();
		return true;
	}

	std::size_t ProjectIndex::DefinitionCount() const
	{
		std::shared_lock<std::shared_mutex> lock(m_Mutex);
		return m_Data.m_Usr.DefinitionCount();
	}

	Semantic::SymbolScopeRef ProjectIndex::ResolveScope(std::u32string_view qualified, std::string_view fromFile) const
	{
		Semantic::SymbolScopeRef ref;

		if (qualified.empty())
			return ref;

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		if (!fromFile.empty())
		{
			auto it = m_Data.m_Indices.find(std::string(fromFile));

			if (it != m_Data.m_Indices.end() && it->second)
			{
				const int scope = it->second->findScope(qualified);

				if (scope >= 0)
				{
					ref.owner = it->second;
					ref.scope = scope;
					return ref;
				}
			}
		}

		auto imports = m_Data.m_Includes.find(std::string(fromFile));

		if (imports != m_Data.m_Includes.end())
		{
			for (const auto& path : imports->second)
			{
				auto ij = m_Data.m_Indices.find(path);

				if (ij == m_Data.m_Indices.end() || !ij->second)
					continue;

				const int scope = ij->second->findScope(qualified);

				if (scope >= 0)
				{
					ref.owner = ij->second;
					ref.scope = scope;
					return ref;
				}
			}
		}

		for (const auto& entry : m_Data.m_Indices)
		{
			if (!entry.second || entry.first == fromFile)
				continue;

			const int scope = entry.second->findScope(qualified);

			if (scope >= 0)
			{
				ref.owner = entry.second;
				ref.scope = scope;
				return ref;
			}
		}

		return ref;
	}

	void ProjectIndex::ResolveScopeAll(std::u32string_view qualified, std::string_view fromFile, std::vector<Semantic::SymbolScopeRef>& out) const
	{
		out.clear();

		if (qualified.empty())
			return;

		std::shared_lock<std::shared_mutex> lock(m_Mutex);

		auto collect = [&](const std::shared_ptr<SymbolIndex>& index)
			{
				if (!index)
					return;

				const int scope = index->findScope(qualified);

				if (scope < 0)
					return;

				Semantic::SymbolScopeRef ref;
				ref.owner = index;
				ref.scope = scope;
				out.push_back(ref);
			};

		if (!fromFile.empty())
		{
			auto it = m_Data.m_Indices.find(std::string(fromFile));

			if (it != m_Data.m_Indices.end())
				collect(it->second);
		}

		std::unordered_set<std::string> imports;

		if (!fromFile.empty())
		{
			auto it = m_Data.m_Includes.find(std::string(fromFile));

			if (it != m_Data.m_Includes.end())
			{
				for (const auto& path : it->second)
				{
					auto ij = m_Data.m_Indices.find(path);

					if (ij == m_Data.m_Indices.end())
						continue;

					imports.insert(path);
					collect(ij->second);
				}
			}
		}

		for (const auto& entry : m_Data.m_Indices)
		{
			if (entry.first == fromFile)
				continue;

			if (imports.count(entry.first))
				continue;

			collect(entry.second);
		}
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
