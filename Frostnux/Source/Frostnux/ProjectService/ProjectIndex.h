#pragma once
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/Semantic/MemberCompletion.h"
#include "Frostnux/Semantic/ScopeResolver.h"
#include "Frostnux/Semantic/ReferenceFinder.h"
#include "Frostnux/Semantic/UsrIndex.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Frostnux {

	struct SymbolMatch
	{
		std::shared_ptr<const SymbolIndex> owner;
		const Symbol* symbol = nullptr;
		std::string		filePath;
		int				priority = 0;
	};

	struct SymbolLocation
	{
		std::string	path;
		uint32_t	line = 0;
		uint32_t	column = 0;
		uint32_t	offset = 0;
		Language::SymbolKind	kind = Language::SymbolKind::Unknown;
	};

	class ProjectIndex : public Semantic::IScopeResolver
	{
	public:
		ProjectIndex();
		~ProjectIndex();

		ProjectIndex(const ProjectIndex&) = delete;
		ProjectIndex& operator=(const ProjectIndex&) = delete;

		void SetRoot(const std::string& root) { m_Root = root; }
		[[nodiscard]] const std::string& GetRoot() const { return m_Root; }

		void SetIncludeDirs(std::vector<std::string> dirs) { m_IncludeDirs = std::move(dirs); }
		void SetSystemDirs(std::vector<std::string> dirs) { m_SystemDirs = std::move(dirs); }

		void Scan();
		void ScanAsync();
		void WaitScan();
		[[nodiscard]] bool IsScanning() const { return m_Scanning.load(std::memory_order_acquire); }

		void IndexFile(const std::string& path);
		void RemoveFile(const std::string& path);

		[[nodiscard]] Semantic::SymbolScopeRef ResolveScope(std::u32string_view qualified, std::string_view fromFile) const override;

		void ResolveScopeAll(std::u32string_view qualified, std::string_view fromFile, std::vector<Semantic::SymbolScopeRef>& out) const override;

		[[nodiscard]] std::vector<SymbolMatch> FindSymbol(std::u32string_view name, const std::string& fromFile, int maxResults = 16) const;

		[[nodiscard]] bool FindDefinition(std::u32string_view name, const std::string& fromFile, SymbolLocation& out) const;

		[[nodiscard]] std::vector<SymbolLocation> FindDefinitions(std::u32string_view name, const std::string& fromFile, int maxResults = 16) const;

		[[nodiscard]] std::size_t DefinitionCount() const;

		[[nodiscard]] bool IsIndexed(const std::string& path) const;
		[[nodiscard]] size_t FileCount() const;

		bool IndexFileBodies(const std::string& path);
		bool IndexFileBodies(const std::string& path, std::u32string_view text);

		void WarmBodies();
		void WaitBodies();
		[[nodiscard]] bool IsWarmingBodies() const;

		[[nodiscard]] std::vector<Semantic::CompletionItem> CompleteMembers(const std::string& path, std::u32string_view text, std::size_t caret) const;

		[[nodiscard]] std::vector<Semantic::CompletionItem> CompleteSymbols(const std::string& path, std::u32string_view prefix, std::size_t limit = 64) const;

		[[nodiscard]] std::vector<Semantic::ReferenceHit> FindReferences(std::u32string_view name, const std::string& fromFile, std::size_t limit = 2000);

		[[nodiscard]] std::vector<Language::Definition> IndexEditingDefs(const std::string& path, std::u32string_view text) const;
	private:
		struct Data
		{
			std::unordered_map<std::string, std::shared_ptr<SymbolIndex>>	m_Indices;
			std::unordered_map<std::string, std::vector<std::string>>		m_Includes;
			std::unordered_map<std::string, std::vector<std::string>>	m_Stars;
			std::unordered_map<std::u32string, std::vector<std::string>>	m_NameToFiles;
			Semantic::UsrIndex												m_Usr;
		};

		void ScanDir(const std::string& dir, Data& out) const;
		void SeedStd(Data& out) const;
		void IndexFileInto(const std::string& path, Data& out) const;
		std::vector<Language::Definition> IndexDefs(const std::string& path, std::u32string_view text, std::vector<std::string>& includes, bool withBodies, std::vector<Language::ImportSpec>* importsOut = nullptr) const;
		void IndexUsrFile(const std::string& path, std::u32string_view text, std::vector<std::string>& includes, Data& out, bool withBodies = false) const;
		void ExpandStars(Data& out) const;
		void RemoveFileFrom(const std::string& path, Data& out) const;
		void BodyLoop();

		std::string					m_Root;
		std::vector<std::string>	m_IncludeDirs;
		std::vector<std::string>	m_SystemDirs;
		mutable std::shared_mutex	m_Mutex;
		Data						m_Data;
		std::vector<std::string>	m_PendingReindex;
		std::unordered_set<std::string>	m_BodyFiles;

		std::thread			m_ScanThread;
		std::atomic<bool>	m_Scanning{ false };

		mutable std::mutex				m_BodyMutex;
		std::condition_variable			m_BodyWork;
		std::condition_variable			m_BodyIdle;
		std::deque<std::string>			m_BodyQueue;
		std::unordered_set<std::string>	m_BodyQueued;
		bool							m_BodyBusy = false;
		bool							m_BodyStop = false;
		std::thread						m_BodyThread;
	};

}
