#pragma once
#include "Debugger.h"
#include <thread>
#include <atomic>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <map>
#include <unordered_map>
#include <unordered_set>

#ifdef FX_PLATFORM_WINDOWS
#include <windows.h>
#else
#include <sys/types.h>
#endif

namespace Frostnux {

	class GDBDebugger final : public IDebugger
	{
	public:
		GDBDebugger();
		~GDBDebugger() override;

		bool Launch(const std::string& exePath, const std::string& workingDir) override;
		void Shutdown() override;

		void SyncBreakpoints(const std::unordered_set<std::string>& wanted) override;

		void Continue() override;
		void Pause() override;
		void StepOver() override;
		void StepInto() override;
		void StepOut() override;
		void Stop() override;

		void SelectFrame(int level) override;
		std::string Evaluate(const std::string& expr) override;

		[[nodiscard]] DebugState State() const override { return m_State; }
		[[nodiscard]] MI::Frame CurrentFrame() const override { return m_CurrentFrame; }
		[[nodiscard]] std::vector<MI::Frame> Stack() const override;
		[[nodiscard]] std::vector<MI::Variable> Variables() const override;

		void AddWatch(const std::string& expr) override;
		void RemoveWatch(int index) override;
		std::vector<MI::Variable> GetWatches() const override;

		std::vector<MI::Variable> ExpandVariable(const std::string& path) override;

		void RequestExpand(const std::string& path) override;
		bool PollExpand(ExpandResult& out) override;
	private:
		void SendExpandChildren(const std::string& path, const std::string& varName);
		void FinishExpand(const std::string& path, std::vector<MI::Variable> children);

		std::mutex							m_ExpandMutex;
		std::deque<ExpandResult>			m_ExpandQueue;
		std::unordered_set<std::string>		m_ExpandPending;
		void SendBreakInsert(const std::string& path, int line);
		void SendBreakDelete(int id);
#ifdef FX_PLATFORM_WINDOWS
		HANDLE m_hGdbInWrite = nullptr;
		HANDLE m_hGdbOutRead = nullptr;
		HANDLE m_hProcess = nullptr;
		HANDLE m_hThread = nullptr;
#else
		int		m_PipeInFd = -1;
		int		m_PipeOutFd = -1;
		pid_t	m_ChildPid = -1;
#endif
		std::thread m_ReadThread;
		std::atomic<bool> m_Alive{ false };

		std::atomic<DebugState> m_State{ DebugState::NotRunning };
		std::atomic<int>  m_NextToken{ 0 };

		mutable std::mutex m_Mutex;
		MI::Frame m_CurrentFrame;
		std::vector<MI::Frame> m_Stack;
		std::vector<MI::Variable> m_Variables;

		std::vector<std::string> m_WatchExpressions;
		mutable std::vector<MI::Variable> m_Watches;
		mutable std::mutex m_WatchMutex;

		std::unordered_map<std::string, int> m_BpIdByLocation;
		std::unordered_map<int, std::string> m_LocationById;

		std::string m_ExePath;
		std::string m_WorkingDir;

		std::map<int, std::function<void(const MI::Record&)>> m_Pending;
		std::mutex m_PendingMutex;

		std::unordered_map<std::string, std::string> m_VarObjects;
		std::vector<std::string> m_VarObjectRoots;
		std::mutex m_VarMutex;

		int  SendCmd(const std::string& cmd);
		bool RequestSync(const std::string& cmd, MI::Record& out, int timeoutMs = 2000);
		void DeleteVarObjects();
		void SendRaw(const std::string& bytes);
		void ReadLoop();
		void HandleLine(const std::string& line);
		void HandleRecord(const MI::Record& r);
		void OnStopRecord(const MI::Record& r);
		void RefreshStackAndVars();
		void RefreshWatches();
	};

}
