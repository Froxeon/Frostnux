#include "fxpch.h"
#include "Frostnux/Core/Jobs.h"
#include "ProcessRunner.h"

#include <mutex>
#include <vector>

#ifdef FX_PLATFORM_WINDOWS

namespace Frostnux {

	static std::mutex			s_ProcessMutex;
	static std::vector<HANDLE>	s_Processes;

	static std::wstring Utf8ToWide(const std::string& s)
	{
		if (s.empty()) return {};
		const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
		if (len <= 0) return {};
		std::wstring out(static_cast<size_t>(len), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
		return out;
	}

	static std::wstring QuoteArg(const std::wstring& a)
	{
		if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos)
			return a;

		std::wstring r = L"\"";
		for (auto it = a.begin(); ; ++it)
		{
			size_t backslashes = 0;
			while (it != a.end() && *it == L'\\') { ++it; ++backslashes; }

			if (it == a.end())
			{
				r.append(backslashes * 2, L'\\');
				break;
			}

			if (*it == L'"')
			{
				r.append(backslashes * 2 + 1, L'\\');
				r.push_back(L'"');
			}
			else
			{
				r.append(backslashes, L'\\');
				r.push_back(*it);
			}
		}
		r.push_back(L'"');
		return r;
	}

	static std::wstring BuildCommandLine(const std::vector<std::string>& argv)
	{
		std::wstring cmd;
		for (size_t i = 0; i < argv.size(); ++i)
		{
			if (i > 0) cmd.push_back(L' ');
			cmd += QuoteArg(Utf8ToWide(argv[i]));
		}
		return cmd;
	}

	static void RegisterProcess(HANDLE h)
	{
		std::lock_guard<std::mutex> lock(s_ProcessMutex);
		s_Processes.push_back(h);
	}

	static void RetireProcess(HANDLE h)
	{
		std::lock_guard<std::mutex> lock(s_ProcessMutex);
		for (size_t i = 0; i < s_Processes.size(); ++i)
		{
			if (s_Processes[i] == h)
			{
				s_Processes.erase(s_Processes.begin() + static_cast<ptrdiff_t>(i));
				break;
			}
		}
		CloseHandle(h);
	}

	void ProcessRunner::TerminateAll()
	{
		{
			std::lock_guard<std::mutex> lock(s_ProcessMutex);
			for (HANDLE h : s_Processes)
				TerminateProcess(h, 1);
		}
		JobPool::Get().JoinAll();
	}

	struct PipePair
	{
		HANDLE read = INVALID_HANDLE_VALUE;
		HANDLE write = INVALID_HANDLE_VALUE;
	};

	static bool Spawn(const std::vector<std::string>& argv, const std::string& workingDir, PipePair& pipe, PROCESS_INFORMATION& pi, std::string& errorOut)
	{
		if (argv.empty())
		{
			errorOut = "Empty command line.";
			return false;
		}

		SECURITY_ATTRIBUTES sa{};
		sa.nLength = sizeof(SECURITY_ATTRIBUTES);
		sa.bInheritHandle = TRUE;
		sa.lpSecurityDescriptor = nullptr;

		if (!CreatePipe(&pipe.read, &pipe.write, &sa, 0))
		{
			errorOut = "CreatePipe failed. Error code: " + std::to_string(GetLastError());
			return false;
		}
		SetHandleInformation(pipe.read, HANDLE_FLAG_INHERIT, 0);

		HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

		STARTUPINFOW si{};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdInput = hNul;
		si.hStdOutput = pipe.write;
		si.hStdError = pipe.write;

		std::wstring wDir = Utf8ToWide(workingDir);
		std::wstring wCmd = BuildCommandLine(argv);

		std::vector<wchar_t> cmdLine(wCmd.begin(), wCmd.end());
		cmdLine.push_back(L'\0');

		const BOOL ok = CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
			nullptr, wDir.empty() ? nullptr : wDir.c_str(), &si, &pi);

		if (!ok)
			errorOut = "Failed to start process. Error code: " + std::to_string(GetLastError());

		if (hNul != INVALID_HANDLE_VALUE)
			CloseHandle(hNul);

		CloseHandle(pipe.write);
		pipe.write = INVALID_HANDLE_VALUE;

		if (!ok)
		{
			CloseHandle(pipe.read);
			pipe.read = INVALID_HANDLE_VALUE;
			return false;
		}
		return true;
	}

	static void PumpOutput(HANDLE hRead, const std::function<void(const std::string&)>& onOutput, std::string& currentLine)
	{
		constexpr int bufSize = 4096;
		char buffer[bufSize];
		DWORD bytesRead = 0;

		while (ReadFile(hRead, buffer, bufSize - 1, &bytesRead, nullptr) && bytesRead > 0)
		{
			buffer[bytesRead] = '\0';
			const std::string chunk(buffer, bytesRead);

			size_t start = 0;
			size_t pos = 0;
			while ((pos = chunk.find('\n', start)) != std::string::npos)
			{
				currentLine += chunk.substr(start, pos - start);
				if (!currentLine.empty() && currentLine.back() == '\r')
					currentLine.pop_back();
				if (onOutput) onOutput(currentLine);
				currentLine.clear();
				start = pos + 1;
			}
			currentLine += chunk.substr(start);
		}
	}

	void ProcessRunner::Run(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput, std::function<void(int)> onExit)
	{
		JobPool::Get().Submit([argv, workingDir, onOutput, onExit]()
		{
			PipePair pipe;
			PROCESS_INFORMATION pi{};
			std::string error;

			if (!Spawn(argv, workingDir, pipe, pi, error))
			{
				if (onOutput) onOutput("[Error] " + error);
				if (onExit) onExit(-1);
				return;
			}

			RegisterProcess(pi.hProcess);

			std::string currentLine;
			PumpOutput(pipe.read, onOutput, currentLine);

			if (!currentLine.empty() && onOutput)
				onOutput(currentLine);

			WaitForSingleObject(pi.hProcess, INFINITE);

			DWORD exitCode = 0;
			GetExitCodeProcess(pi.hProcess, &exitCode);

			CloseHandle(pi.hThread);
			CloseHandle(pipe.read);
			RetireProcess(pi.hProcess);

			if (onExit) onExit(static_cast<int>(exitCode));
		});
	}

	int ProcessRunner::RunSync(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput)
	{
		PipePair pipe;
		PROCESS_INFORMATION pi{};
		std::string error;

		if (!Spawn(argv, workingDir, pipe, pi, error))
		{
			if (onOutput) onOutput("[Error] " + error);
			return -1;
		}

		RegisterProcess(pi.hProcess);

		std::string currentLine;
		PumpOutput(pipe.read, onOutput, currentLine);

		if (!currentLine.empty() && onOutput)
			onOutput(currentLine);

		WaitForSingleObject(pi.hProcess, INFINITE);

		DWORD exitCode = 0;
		GetExitCodeProcess(pi.hProcess, &exitCode);

		CloseHandle(pi.hThread);
		CloseHandle(pipe.read);
		RetireProcess(pi.hProcess);

		return static_cast<int>(exitCode);
	}

}

#elif defined(FX_PLATFORM_LINUX)

#include <sys/wait.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <cstdio>
#include <cstring>

namespace Frostnux {

	static std::mutex			s_ProcessMutex;
	static std::vector<pid_t>	s_Processes;

	static void RegisterProcess(pid_t pid)
	{
		std::lock_guard<std::mutex> lock(s_ProcessMutex);
		s_Processes.push_back(pid);
	}

	static void RetireProcess(pid_t pid)
	{
		std::lock_guard<std::mutex> lock(s_ProcessMutex);
		for (size_t i = 0; i < s_Processes.size(); ++i)
		{
			if (s_Processes[i] == pid)
			{
				s_Processes.erase(s_Processes.begin() + static_cast<ptrdiff_t>(i));
				break;
			}
		}
	}

	void ProcessRunner::TerminateAll()
	{
		{
			std::lock_guard<std::mutex> lock(s_ProcessMutex);
			for (pid_t pid : s_Processes)
				kill(-pid, SIGKILL);
		}
		JobPool::Get().JoinAll();
	}

	static bool Spawn(const std::vector<std::string>& argv, const std::string& workingDir, int& outReadFd, pid_t& outPid, std::string& errorOut)
	{
		if (argv.empty())
		{
			errorOut = "Empty command line.";
			return false;
		}

		int fds[2];
		if (pipe(fds) != 0)
		{
			errorOut = std::string("pipe failed: ") + std::strerror(errno);
			return false;
		}

		const pid_t pid = fork();
		if (pid == 0)
		{
			setpgid(0, 0);

			if (!workingDir.empty() && chdir(workingDir.c_str()) != 0)
				_exit(127);

			dup2(fds[1], STDOUT_FILENO);
			dup2(fds[1], STDERR_FILENO);

			const int devNull = open("/dev/null", O_RDONLY);
			if (devNull >= 0)
			{
				dup2(devNull, STDIN_FILENO);
				close(devNull);
			}

			close(fds[0]);
			close(fds[1]);

			std::vector<char*> raw;
			raw.reserve(argv.size() + 1);
			for (const auto& a : argv)
				raw.push_back(const_cast<char*>(a.c_str()));
			raw.push_back(nullptr);

			execvp(raw[0], raw.data());
			_exit(127);
		}

		if (pid < 0)
		{
			errorOut = std::string("fork failed: ") + std::strerror(errno);
			close(fds[0]);
			close(fds[1]);
			return false;
		}

		setpgid(pid, pid);
		close(fds[1]);
		outReadFd = fds[0];
		outPid = pid;
		return true;
	}

	static void PumpOutput(FILE* pipe, const std::function<void(const std::string&)>& onOutput)
	{
		char buffer[4096];
		while (fgets(buffer, sizeof(buffer), pipe) != nullptr)
		{
			std::string line(buffer);
			if (!line.empty() && line.back() == '\n') line.pop_back();
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (onOutput) onOutput(line);
		}
	}

	static int WaitForExit(pid_t pid)
	{
		int status = 0;
		while (waitpid(pid, &status, 0) < 0)
		{
			if (errno != EINTR)
				return -1;
		}
		return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
	}

	void ProcessRunner::Run(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput, std::function<void(int)> onExit)
	{
		JobPool::Get().Submit([argv, workingDir, onOutput, onExit]()
		{
			int fd = -1;
			pid_t pid = -1;
			std::string error;

			if (!Spawn(argv, workingDir, fd, pid, error))
			{
				if (onOutput) onOutput("[Error] " + error);
				if (onExit) onExit(-1);
				return;
			}

			RegisterProcess(pid);

			FILE* pipe = fdopen(fd, "r");
			if (pipe)
			{
				PumpOutput(pipe, onOutput);
				fclose(pipe);
			}
			else
			{
				close(fd);
			}

			const int exitCode = WaitForExit(pid);
			RetireProcess(pid);
			if (onExit) onExit(exitCode);
		});
	}

	int ProcessRunner::RunSync(const std::vector<std::string>& argv, const std::string& workingDir, std::function<void(const std::string&)> onOutput)
	{
		int fd = -1;
		pid_t pid = -1;
		std::string error;

		if (!Spawn(argv, workingDir, fd, pid, error))
		{
			if (onOutput) onOutput("[Error] " + error);
			return -1;
		}

		RegisterProcess(pid);

		FILE* pipe = fdopen(fd, "r");
		if (pipe)
		{
			PumpOutput(pipe, onOutput);
			fclose(pipe);
		}
		else
		{
			close(fd);
		}

		const int exitCode = WaitForExit(pid);
		RetireProcess(pid);
		return exitCode;
	}

}

#endif