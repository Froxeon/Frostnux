#include "fxpch.h"
#include "GDBDebugger.h"
#include "MIParser.h"
#include "Frostnux/Core/Log.h"

#ifdef FX_PLATFORM_LINUX
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <cerrno>
#endif

namespace Frostnux {

	std::unique_ptr<IDebugger> CreateDebugger()
	{
		return std::make_unique<GDBDebugger>();
	}

	GDBDebugger::GDBDebugger() = default;
	GDBDebugger::~GDBDebugger() { Shutdown(); }

	bool GDBDebugger::Launch(const std::string& exePath, const std::string& workingDir)
	{
		if (m_Alive) Shutdown();

		namespace fs = std::filesystem;
		fs::path exe = exePath;
		fs::path dir = workingDir.empty() ? exe.parent_path() : fs::path(workingDir);
		m_ExePath = exe.generic_string();
		m_WorkingDir = dir.generic_string();

		fs::path root = fs::current_path();
#ifdef FX_PLATFORM_WINDOWS
		fs::path gdbPath = root / "Resources" / "Compilers" / "bin" / "gdb.exe";
		if (!fs::exists(gdbPath)) gdbPath = "gdb.exe";
#else
		fs::path gdbPath = root / "Resources" / "Compilers" / "bin" / "gdb";
		if (!fs::exists(gdbPath)) gdbPath = "gdb";
#endif
#ifdef FX_PLATFORM_WINDOWS
		SECURITY_ATTRIBUTES sa{};
		sa.nLength = sizeof(sa);
		sa.bInheritHandle = TRUE;

		HANDLE hInR, hInW, hOutR, hOutW;
		if (!CreatePipe(&hInR, &hInW, &sa, 0)) return false;
		if (!CreatePipe(&hOutR, &hOutW, &sa, 0)) { CloseHandle(hInR); CloseHandle(hInW); return false; }

		SetHandleInformation(hInW, HANDLE_FLAG_INHERIT, 0);
		SetHandleInformation(hOutR, HANDLE_FLAG_INHERIT, 0);

		STARTUPINFOW si{};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdInput = hInR;
		si.hStdOutput = hOutW;
		si.hStdError = hOutW;

		PROCESS_INFORMATION pi{};
		std::wstring wCmd = L"\"" + gdbPath.wstring() + L"\" --interpreter=mi2 --quiet";
		std::wstring wDir = dir.wstring();

		BOOL ok = CreateProcessW(nullptr, wCmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, wDir.empty() ? nullptr : wDir.c_str(), &si, &pi);

		CloseHandle(hInR);
		CloseHandle(hOutW);

		if (!ok)
		{
			FX_CORE_ERROR("Failed to launch gdb: {}", gdbPath.string());
			CloseHandle(hInW);
			CloseHandle(hOutR);
			return false;
		}

		m_hGdbInWrite = hInW;
		m_hGdbOutRead = hOutR;
		m_hProcess = pi.hProcess;
		m_hThread = pi.hThread;
#else
		int pipeIn[2], pipeOut[2];
		if (pipe(pipeIn) != 0) return false;
		if (pipe(pipeOut) != 0) { close(pipeIn[0]); close(pipeIn[1]); return false; }

		signal(SIGPIPE, SIG_IGN);

		pid_t pid = fork();
		if (pid < 0)
		{
			close(pipeIn[0]);  close(pipeIn[1]);
			close(pipeOut[0]); close(pipeOut[1]);
			return false;
		}

		if (pid == 0)
		{
			dup2(pipeIn[0], STDIN_FILENO);
			dup2(pipeOut[1], STDOUT_FILENO);
			dup2(pipeOut[1], STDERR_FILENO);

			close(pipeIn[0]);  close(pipeIn[1]);
			close(pipeOut[0]); close(pipeOut[1]);

			if (!m_WorkingDir.empty()) chdir(m_WorkingDir.c_str());

			execlp(gdbPath.c_str(), gdbPath.c_str(), "--interpreter=mi2", "-ex", "set pagination off", "-ex", "set confirm off", "--quiet", (char*)nullptr);

			_exit(127);
		}

		close(pipeIn[0]);
		close(pipeOut[1]);

		m_PipeInFd = pipeIn[1];
		m_PipeOutFd = pipeOut[0];
		m_ChildPid = pid;
#endif

		m_Alive = true;
		m_State = DebugState::Launching;

		m_ReadThread = std::thread(&GDBDebugger::ReadLoop, this);

		SendCmd("-file-exec-and-symbols \"" + m_ExePath + "\"");
		return true;
	}

	void GDBDebugger::Shutdown()
	{
		if (!m_Alive) return;

		m_Alive = false;
		SendRaw("-gdb-exit\n");

#ifdef FX_PLATFORM_WINDOWS
		if (m_hProcess)
		{
			TerminateProcess(m_hProcess, 0);
			WaitForSingleObject(m_hProcess, 1000);
			CloseHandle(m_hProcess); m_hProcess = nullptr;
		}
#else
		if (m_ChildPid > 0)
		{
			kill(m_ChildPid, SIGKILL);
			int status = 0;
			waitpid(m_ChildPid, &status, 0);
			m_ChildPid = -1;
		}
#endif
		if (m_ReadThread.joinable())
		{
			m_ReadThread.join();
		}
#ifdef FX_PLATFORM_WINDOWS
		if (m_hThread) { CloseHandle(m_hThread); m_hThread = nullptr; }
		if (m_hGdbInWrite) { CloseHandle(m_hGdbInWrite); m_hGdbInWrite = nullptr; }
		if (m_hGdbOutRead) { CloseHandle(m_hGdbOutRead); m_hGdbOutRead = nullptr; }
#else
		if (m_PipeInFd >= 0) { close(m_PipeInFd);  m_PipeInFd = -1; }
		if (m_PipeOutFd >= 0) { close(m_PipeOutFd); m_PipeOutFd = -1; }
#endif
		m_State = DebugState::NotRunning;
	}

	int GDBDebugger::SendCmd(const std::string& cmd)
	{
		int token = ++m_NextToken;
		SendRaw(std::to_string(token) + cmd + "\n");
		return token;
	}

	void GDBDebugger::SendRaw(const std::string& bytes)
	{
#ifdef FX_PLATFORM_WINDOWS
		if (!m_hGdbInWrite || !m_Alive) return;

		DWORD written = 0;
		if (!WriteFile(m_hGdbInWrite, bytes.c_str(), (DWORD)bytes.size(), &written, nullptr))
		{
			DWORD err = GetLastError();
			if (err == ERROR_BROKEN_PIPE || err == ERROR_NO_DATA)
			{
				FX_CORE_ERROR("[GDB] Pipe broken. GDB process might have crashed or exited unexpectedly.");
				m_Alive = false;
			}
			else
			{
				FX_CORE_ERROR("[GDB] WriteFile failed with error: {}", err);
			}
		}
#else
		if (m_PipeInFd < 0 || !m_Alive) return;

		size_t offset = 0;
		while (offset < bytes.size())
		{
			ssize_t n = write(m_PipeInFd, bytes.c_str() + offset, bytes.size() - offset);
			if (n <= 0)
			{
				if (errno == EPIPE || errno == EBADF)
				{
					FX_CORE_ERROR("[GDB] Pipe broken. GDB process might have exited.");
					m_Alive = false;
				}
				break;
			}
			offset += static_cast<size_t>(n);
		}
#endif
	}

	void GDBDebugger::SendBreakInsert(const std::string& path, int line) 
	{
		int token = ++m_NextToken;
		std::string key = path + ":" + std::to_string(line);

		SendRaw(std::to_string(token) + "-break-insert \"" + path + ":" + std::to_string(line) + "\"\n");

		m_Pending[token] = [this, key](const MI::Record& r)
			{
			if (r.m_class != "done") return;
			if (auto* bkpt = r.Find("bkpt"))
			{
				int num = static_cast<int>(bkpt->GetInt("number"));
				if (num > 0)
				{
					m_BpIdByLocation[key] = num;
					m_LocationById[num] = key;
				}
			}
			};
	}

	void GDBDebugger::SendBreakDelete(int id)
	{
		SendCmd("-break-delete " + std::to_string(id));
		auto it = m_LocationById.find(id);
		if (it != m_LocationById.end())
		{
			m_BpIdByLocation.erase(it->second);
			m_LocationById.erase(it);
		}
	}

	void GDBDebugger::SyncBreakpoints(const std::unordered_set<std::string>& wanted)
	{
		if (!m_Alive) return;

		std::vector<int> toDelete;
		for (const auto& [key, id] : m_BpIdByLocation)
		{
			if (!wanted.count(key)) toDelete.push_back(id);
		}
		for (int id : toDelete) SendBreakDelete(id);

		for (const auto& key : wanted)
		{
			if (m_BpIdByLocation.count(key)) continue;

			auto colon = key.rfind(':');
			if (colon == std::string::npos) continue;

			std::string path = key.substr(0, colon);
			int line = 0;
			try { line = std::stoi(key.substr(colon + 1)); }
			catch (...) { continue; }
			if (line <= 0) continue;

			SendBreakInsert(path, line);
		}
	}

	void GDBDebugger::Continue()
	{
		if (!m_Alive) return;

		switch (m_State)
		{
		case DebugState::NotRunning:
		case DebugState::Launching:
			SendCmd("-exec-run");
			break;
		case DebugState::Stopped:
			SendCmd("-exec-continue");
			break;
		case DebugState::Running:
			break;
		}
	}

	void GDBDebugger::Pause()
	{
		if (!m_Alive) return;
		if (m_State != DebugState::Running) return;
		SendCmd("-exec-interrupt");
	}

	void GDBDebugger::StepOver()
	{
		if (!m_Alive) return;
		if (m_State != DebugState::Stopped) return;
		SendCmd("-exec-next");
	}

	void GDBDebugger::StepInto()
	{
		if (!m_Alive) return;
		if (m_State != DebugState::Stopped) return;
		SendCmd("-exec-step");
	}

	void GDBDebugger::StepOut()
	{
		if (!m_Alive) return;
		if (m_State != DebugState::Stopped) return;
		SendCmd("-exec-finish");
	}

	void GDBDebugger::Stop()
	{
		if (!m_Alive) return;
		if (m_State == DebugState::Running || m_State == DebugState::Stopped)
			SendCmd("-exec-abort");
	}

	std::vector<MI::Frame> GDBDebugger::Stack() const
	{
		std::lock_guard<std::mutex> g(m_Mutex);
		return m_Stack;
	}
	std::vector<MI::Variable> GDBDebugger::Variables() const
	{
		std::lock_guard<std::mutex> g(m_Mutex);
		return m_Variables;
	}

	void GDBDebugger::ReadLoop()
	{
#ifdef FX_PLATFORM_WINDOWS
		std::string buffer;
		char buf[4096]{};

		while (m_Alive)
		{
			DWORD bytesRead = 0;
			BOOL ok = ReadFile(m_hGdbOutRead, buf, sizeof(buf) - 1, &bytesRead, nullptr);

			if (!ok)
			{
				DWORD err = GetLastError();
				if (err == ERROR_BROKEN_PIPE || err == ERROR_INVALID_HANDLE || err == ERROR_OPERATION_ABORTED)
				{
					break;
				}
				FX_CORE_WARN("[GDB] ReadFile failed with error: {}", err);
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
				continue;
			}

			if (bytesRead == 0)
			{
				break;
			}

			for (DWORD i = 0; i < bytesRead; ++i)
			{
				char c = buf[i];
				if (c == '\n')
				{
					try
					{
						HandleLine(buffer);
					}
					catch (const std::exception& e)
					{
						FX_CORE_ERROR("[GDB] Exception caught while parsing MI output: {}", e.what());
						FX_CORE_ERROR("[GDB] Faulty line: {}", buffer);
					}
					catch (...)
					{
						FX_CORE_ERROR("[GDB] Unknown exception caught while parsing MI output.");
					}
					buffer.clear();
				}
				else if (c != '\r')
				{
					buffer += c;
				}
			}
		}
#else
		std::string buffer;
		char buf[4096];

		while (m_Alive)
		{
			ssize_t n = read(m_PipeOutFd, buf, sizeof(buf) - 1);
			if (n <= 0)
			{
				if (n < 0 && errno == EINTR) continue;
				break;
			}

			for (ssize_t i = 0; i < n; ++i)
			{
				char c = buf[i];
				if (c == '\n')
				{
					try
					{
						HandleLine(buffer);
					}
					catch (const std::exception& e)
					{
						FX_CORE_ERROR("[GDB] Exception caught while parsing MI output: {}", e.what());
					}
					catch (...)
					{
						FX_CORE_ERROR("[GDB] Unknown exception caught while parsing MI output.");
					}
					buffer.clear();
				}
				else if (c != '\r')
				{
					buffer += c;
				}
			}
		}
#endif
		m_Alive = false;
	}

	void GDBDebugger::HandleLine(const std::string& line)
	{
		if (line.empty()) return;
		if (OnOutput) OnOutput(line);
		HandleRecord(MI::Parser::ParseLine(line));
	}

	void GDBDebugger::HandleRecord(const MI::Record& r)
	{
		if (!r.token.empty())
		{
			int token = 0;
			try { token = std::stoi(r.token); }
			catch (...) {}
			auto it = m_Pending.find(token);
			if (it != m_Pending.end())
			{
				auto cb = std::move(it->second);
				m_Pending.erase(it);
				cb(r);
			}
		}

		switch (r.type)
		{
		case MI::RecordType::Async:
			if (r.m_class == "stopped")  OnStopRecord(r);
			else if (r.m_class == "running")
			{
				m_State = DebugState::Running;
				if (OnRunning) OnRunning();
			}
			break;
		case MI::RecordType::Result:
			if (r.m_class == "running") { m_State = DebugState::Running; if (OnRunning) OnRunning(); }
			else if (r.m_class == "error") FX_CORE_ERROR("[GDB] {}", r.GetStr("msg"));
			break;
		default: break;
		}
	}

	void GDBDebugger::OnStopRecord(const MI::Record& r)
	{
		const std::string reason = r.GetStr("reason");

		if (reason == "exited-normally" || reason == "exited-signalled" || reason == "exited")
		{
			m_State = DebugState::NotRunning;

			std::lock_guard<std::mutex> g(m_Mutex);
			m_CurrentFrame = {};
			m_Stack.clear();
			m_Variables.clear();

			if (OnExited) OnExited();
			return;
		}

		m_State = DebugState::Stopped;

		MI::Frame frame;
		if (auto* f = r.Find("frame"))
		{
			frame.func = f->GetStr("func");
			frame.file = f->GetStr("file");
			frame.fullname = f->GetStr("fullname");
			frame.line = (int)f->GetInt("line");
		}

		{
			std::lock_guard<std::mutex> g(m_Mutex);
			m_CurrentFrame = frame;
		}

		RefreshStackAndVars();
		RefreshWatches();
		if (OnStopped) OnStopped(frame);
	}

	void GDBDebugger::RefreshStackAndVars()
	{
		if (m_State != DebugState::Stopped)
		{
			std::lock_guard<std::mutex> g(m_Mutex);
			m_Stack.clear();
			m_Variables.clear();
			return;
		}

		int t1 = SendCmd("-stack-list-frames");

		m_Pending[t1] = [this](const MI::Record& r)
			{
			if (r.m_class == "error")
			{
				FX_CORE_WARN("[GDB] -stack-list-frames failed: {}", r.GetStr("msg"));
				return;
			}

			std::vector<MI::Frame> frames;

			if (auto* stack = r.Find("stack"))
			{
				for (const auto& fVal : stack->list)
				{
					const MI::Value* f = fVal.Find("frame");
					if (!f) continue;

					MI::Frame frame;
					frame.level = static_cast<int>(f->GetInt("level", 0));
					frame.func = f->GetStr("func");
					frame.file = f->GetStr("file");
					frame.fullname = f->GetStr("fullname");
					frame.line = static_cast<int>(f->GetInt("line", 0));
					frame.addr = f->GetStr("addr");

					frames.push_back(std::move(frame));
				}
			}

			std::lock_guard<std::mutex> g(m_Mutex);
			m_Stack = std::move(frames);
			};

		int t2 = SendCmd("-stack-list-variables --all-values");

		m_Pending[t2] = [this](const MI::Record& r)
			{
			if (r.m_class == "error")
			{
				FX_CORE_WARN("[GDB] -stack-list-variables failed: {}", r.GetStr("msg"));
				return;
			}

			std::vector<MI::Variable> vars;

			if (auto* list = r.Find("variables"))
			{
				for (const auto& vVal : list->list)
				{
					MI::Variable var;
					var.name = vVal.GetStr("name");
					var.value = vVal.GetStr("value");
					var.type = vVal.GetStr("type");

					if (var.name.empty()) continue;

					vars.push_back(std::move(var));
				}
			}

			std::lock_guard<std::mutex> g(m_Mutex);
			m_Variables = std::move(vars);
			};
	}

	void GDBDebugger::AddWatch(const std::string& expr)
	{
		if (!m_Alive) return;
		m_WatchExpressions.push_back(expr);
		RefreshWatches();
	}

	void GDBDebugger::RemoveWatch(int index)
	{
		if (index < 0 || index >= (int)m_WatchExpressions.size()) return;
		m_WatchExpressions.erase(m_WatchExpressions.begin() + index);
		RefreshWatches();
	}

	std::vector<MI::Variable> GDBDebugger::GetWatches() const
	{
		std::lock_guard<std::mutex> g(m_WatchMutex);
		return m_Watches;
	}

	void GDBDebugger::RefreshWatches()
	{
		if (!m_Alive || m_WatchExpressions.empty()) return;

		{
			std::lock_guard<std::mutex> g(m_WatchMutex);
			m_Watches.clear();
			for (const auto& expr : m_WatchExpressions)
			{
				m_Watches.push_back({ expr, "Evaluating...", "", false });
			}
		}

		for (size_t i = 0; i < m_WatchExpressions.size(); ++i)
		{
			const std::string& expr = m_WatchExpressions[i];
			int token = SendCmd("-data-evaluate-expression \"" + expr + "\"");

			m_Pending[token] = [this, i, expr](const MI::Record& r)
				{
				std::lock_guard<std::mutex> g(m_WatchMutex);
				if (i < m_Watches.size())
				{
					if (r.m_class == "done")
					{
						std::string val = r.GetStr("value");
						m_Watches[i].value = val;
						m_Watches[i].hasChildren = (val.find("{") != std::string::npos || val.find("0x") != std::string::npos);
					}
					else
					{
						m_Watches[i].value = "<error>";
					}
				}
				};
		}
	}

	std::vector<MI::Variable> GDBDebugger::ExpandVariable(const std::string& path)
	{
		return {};
	}

}
