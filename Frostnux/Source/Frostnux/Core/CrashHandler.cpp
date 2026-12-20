#include <fxpch.h>
#include "Frostnux/Core/Jobs.h"
#include "CrashHandler.h"
#include "Log.h"

#include <cstdarg>
#include <cstdio>

#if defined(FX_PLATFORM_WINDOWS)

#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

namespace Frostnux {

	std::filesystem::path CrashHandler::s_Dir;

	namespace {

		volatile LONG	s_Handling = 0;
		std::string		s_ReportText;
		std::wstring	s_ReportPath;
		std::wstring	s_DumpPath;

		std::string NowStamp()
		{
			SYSTEMTIME st{};
			GetLocalTime(&st);
			char buf[64];
			std::snprintf(buf, sizeof(buf), "%04u%02u%02u-%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
			return std::string(buf);
		}

		void Append(const char* fmt, ...)
		{
			char buf[1024];
			va_list ap;
			va_start(ap, fmt);
			const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
			va_end(ap);
			if (n > 0)
				s_ReportText.append(buf, static_cast<size_t>(n) < sizeof(buf) ? static_cast<size_t>(n) : sizeof(buf) - 1);
		}

		void WriteAllBytes(const std::wstring& path, const std::string& data)
		{
			HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return;
			DWORD written = 0;
			::WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
			::CloseHandle(h);
		}

		void DumpStack(CONTEXT* ctx)
		{
			const HANDLE process = ::GetCurrentProcess();

			::SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_OMAP_FIND_NEAREST);
			::SymInitialize(process, nullptr, TRUE);

			STACKFRAME64 frame{};
			frame.AddrPC.Mode = AddrModeFlat;
			frame.AddrFrame.Mode = AddrModeFlat;
			frame.AddrStack.Mode = AddrModeFlat;
			frame.AddrPC.Offset = ctx->Rip;
			frame.AddrFrame.Offset = ctx->Rbp;
			frame.AddrStack.Offset = ctx->Rsp;

			CONTEXT local = *ctx;

			Append("\nCall stack:\n");

			for (int i = 0; i < 64; ++i)
			{
				if (!::StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, ::GetCurrentThread(), &frame, &local,
					nullptr, ::SymFunctionTableAccess64, ::SymGetModuleBase64, nullptr))
					break;

				if (frame.AddrPC.Offset == 0)
					break;

				char symbolBuf[sizeof(SYMBOL_INFO) + 512]{};
				SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(symbolBuf);
				symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
				symbol->MaxNameLen = 511;

				DWORD64 displacement = 0;
				IMAGEHLP_LINE64 lineInfo{};
				lineInfo.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
				DWORD lineDisplacement = 0;

				const bool hasSymbol = ::SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol) != FALSE;
				const bool hasLine = ::SymGetLineFromAddr64(process, frame.AddrPC.Offset, &lineDisplacement, &lineInfo) != FALSE;

				if (hasLine)
				{
					const char* fileName = lineInfo.FileName ? lineInfo.FileName : "?";
					const unsigned long long pc = static_cast<unsigned long long>(frame.AddrPC.Offset);
					const unsigned long long offset = static_cast<unsigned long long>(displacement);
					const char* moduleName = hasSymbol ? "Frostnux" : "?";
					const char* symbolName = hasSymbol ? symbol->Name : "?";
					const unsigned long line = static_cast<unsigned long>(lineInfo.LineNumber);

					Append("  #%02d 0x%016llX %s!%s+0x%llX  [%s:%lu]\n", i, pc, moduleName, symbolName, offset, fileName, line);
				}
				else
				{
					const unsigned long long pc = static_cast<unsigned long long>(frame.AddrPC.Offset);
					const unsigned long long offset = static_cast<unsigned long long>(displacement);
					const char* symbolName = hasSymbol ? symbol->Name : "?";

					Append("  #%02d 0x%016llX %s+0x%llX\n", i, pc, symbolName, offset);
				}
			}

			::SymCleanup(process);
		}

		void WriteMiniDump(EXCEPTION_POINTERS* info)
		{
			HANDLE hFile = ::CreateFileW(s_DumpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hFile == INVALID_HANDLE_VALUE)
				return;

			MINIDUMP_EXCEPTION_INFORMATION mei{};
			mei.ThreadId = ::GetCurrentThreadId();
			mei.ExceptionPointers = info;
			mei.ClientPointers = FALSE;

			constexpr MINIDUMP_TYPE kDumpFlags = static_cast<MINIDUMP_TYPE>(
				MiniDumpNormal
				| MiniDumpWithThreadInfo
				| MiniDumpWithUnloadedModules
				| MiniDumpWithIndirectlyReferencedMemory);

			::MiniDumpWriteDump(::GetCurrentProcess(), ::GetCurrentProcessId(), hFile, kDumpFlags, info ? &mei : nullptr, nullptr, nullptr);
			::CloseHandle(hFile);
		}

		void PreparePaths()
		{
			const std::string stamp = NowStamp();
			std::filesystem::path dir = CrashHandler::ReportDirectory();
			if (dir.empty())
			{
				std::error_code ec;
				dir = std::filesystem::current_path(ec) / "logs";
				std::filesystem::create_directories(dir, ec);
			}

			s_ReportPath = (dir / ("crash-" + stamp + ".txt")).wstring();
			s_DumpPath = (dir / ("crash-" + stamp + ".dmp")).wstring();
		}

		void WriteReport()
		{
			WriteAllBytes(s_ReportPath, s_ReportText);
		}

		LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* info)
		{
			if (::InterlockedCompareExchange(&s_Handling, 1, 0) != 0)
				return EXCEPTION_EXECUTE_HANDLER;

			PreparePaths();

			s_ReportText.clear();
			s_ReportText += "Frostnux crash report\n";
			Append("Time: %s\n", NowStamp().c_str());
			Append("Process ID: %lu\n", static_cast<unsigned long>(::GetCurrentProcessId()));
			Append("Thread ID: %lu\n", static_cast<unsigned long>(::GetCurrentThreadId()));
			Append("Crash dump: %s\n", std::filesystem::path(s_DumpPath).filename().string().c_str());

			if (info && info->ExceptionRecord)
			{
				const EXCEPTION_RECORD* rec = info->ExceptionRecord;
				Append("\nException code: 0x%08lX\n", static_cast<unsigned long>(rec->ExceptionCode));
				Append("Exception address: 0x%016llX\n", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(rec->ExceptionAddress)));

				wchar_t moduleName[MAX_PATH]{};

				HMODULE module = nullptr;
				constexpr DWORD kModuleFlags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
				const LPCWSTR address = reinterpret_cast<LPCWSTR>(rec->ExceptionAddress);

				if (::GetModuleHandleExW(kModuleFlags, address, &module) && module)
				{
					::GetModuleFileNameW(module, moduleName, MAX_PATH);

					const DWORD64 moduleBase = reinterpret_cast<DWORD64>(module);
					const std::string moduleFile = std::filesystem::path(moduleName).filename().string();
					const uintptr_t rawAddress = reinterpret_cast<uintptr_t>(rec->ExceptionAddress);
					const unsigned long long offset = static_cast<unsigned long long>(rawAddress - moduleBase);

					Append("Exception module: %s + 0x%llX\n", moduleFile.c_str(), offset);
				}

				if (rec->NumberParameters > 0)
				{
					Append("Parameters:");
					for (DWORD i = 0; i < rec->NumberParameters && i < EXCEPTION_MAXIMUM_PARAMETERS; ++i)
						Append(" 0x%llX", static_cast<unsigned long long>(rec->ExceptionInformation[i]));
					Append("\n");
				}
			}

			Log::Flush();

			if (info && info->ContextRecord)
				DumpStack(info->ContextRecord);

			WriteReport();
			WriteMiniDump(info);

			Log::Flush();
			return EXCEPTION_EXECUTE_HANDLER;
		}

		void OnTerminate()
		{
			if (::InterlockedCompareExchange(&s_Handling, 1, 0) != 0)
				::TerminateProcess(::GetCurrentProcess(), 3);

			PreparePaths();

			s_ReportText.clear();
			s_ReportText += "Frostnux crash report (std::terminate)\n";
			Append("Time: %s\n", NowStamp().c_str());
			Append("Triggered by: std::terminate\n");

			Log::Flush();
			WriteReport();
			WriteMiniDump(nullptr);

			::TerminateProcess(::GetCurrentProcess(), 3);
		}

	}

	void CrashHandler::Install(const std::filesystem::path& reportDir)
	{
		s_Dir = reportDir;
		std::error_code ec;
		std::filesystem::create_directories(s_Dir, ec);

		::SetUnhandledExceptionFilter(OnUnhandledException);
		std::set_terminate(OnTerminate);
		_set_purecall_handler(OnTerminate);
	}

	const std::filesystem::path& CrashHandler::ReportDirectory()
	{
		return s_Dir;
	}

}

#elif defined(FX_PLATFORM_LINUX)

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstring>
#include <ctime>
#include <cxxabi.h>
#include <elf.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <dlfcn.h>
#include <pthread.h>
#include <thread>
#include <unwind.h>

namespace Frostnux {

	std::filesystem::path CrashHandler::s_Dir;

	namespace {

		constexpr int		kMaxFrames = 64;
		constexpr size_t	kAltStackSize = 64 * 1024;
		constexpr size_t	kLineSize = 2048;

		volatile sig_atomic_t s_Handling = 0;

		int  s_Fd = -1;
		char s_DirBuffer[1024] = {};
		char s_ExePath[1024] = {};

		struct SymbolEntry
		{
			uintptr_t addr;
			uint32_t  size;
			uint32_t  nameOffset;
		};

		std::vector<SymbolEntry> s_Symbols;
		std::string s_SymbolNames;
		std::atomic<bool> s_SymbolsReady{ false };

		void LoadSymbols()
		{
			if (s_ExePath[0] == '\0')
				return;

			const int fd = ::open(s_ExePath, O_RDONLY);
			if (fd < 0)
				return;

			struct stat st{};
			if (::fstat(fd, &st) != 0 || st.st_size <= 0)
			{
				::close(fd);
				return;
			}

			const size_t fileSize = static_cast<size_t>(st.st_size);
			void* raw = ::mmap(nullptr, fileSize, PROT_READ, MAP_PRIVATE, fd, 0);
			::close(fd);
			if (raw == MAP_FAILED)
				return;

			const auto* base = static_cast<const unsigned char*>(raw);
			const auto* ehdr = reinterpret_cast<const Elf64_Ehdr*>(base);

			if (fileSize > sizeof(Elf64_Ehdr) &&
				std::memcmp(ehdr->e_ident, ELFMAG, SELFMAG) == 0 &&
				ehdr->e_ident[EI_CLASS] == ELFCLASS64 &&
				ehdr->e_shoff != 0)
			{
				const auto* shdrs = reinterpret_cast<const Elf64_Shdr*>(base + ehdr->e_shoff);

				for (int i = 0; i < ehdr->e_shnum; ++i)
				{
					const Elf64_Shdr& section = shdrs[i];
					if (section.sh_type != SHT_SYMTAB || section.sh_link >= ehdr->e_shnum)
						continue;

					const Elf64_Shdr& strSection = shdrs[section.sh_link];
					if (section.sh_offset + section.sh_size > fileSize || strSection.sh_offset + strSection.sh_size > fileSize)
						continue;

					const auto* symbols = reinterpret_cast<const Elf64_Sym*>(base + section.sh_offset);
					const char* names = reinterpret_cast<const char*>(base + strSection.sh_offset);
					const size_t symbolCount = section.sh_size / sizeof(Elf64_Sym);

					s_Symbols.reserve(symbolCount);

					for (size_t s = 0; s < symbolCount; ++s)
					{
						const Elf64_Sym& symbol = symbols[s];
						if (ELF64_ST_TYPE(symbol.st_info) != STT_FUNC)
							continue;
						if (symbol.st_shndx == SHN_UNDEF || symbol.st_value == 0)
							continue;

						const size_t nameIndex = static_cast<size_t>(symbol.st_name);
						if (nameIndex >= strSection.sh_size)
							continue;

						const char* raw_name = names + nameIndex;
						const size_t rawLen = std::strlen(raw_name);
						if (rawLen == 0)
							continue;

						const char* finalName = raw_name;
						size_t finalLen = rawLen;
						char* demangled = nullptr;

						int status = 0;
						char* decoded = abi::__cxa_demangle(raw_name, nullptr, nullptr, &status);
						if (status == 0 && decoded)
						{
							demangled = decoded;
							finalName = decoded;
							finalLen = std::strlen(decoded);
						}

						SymbolEntry entry{};
						entry.addr = static_cast<uintptr_t>(symbol.st_value);
						entry.size = static_cast<uint32_t>(symbol.st_size);
						entry.nameOffset = static_cast<uint32_t>(s_SymbolNames.size());
						s_SymbolNames.append(finalName, finalLen);
						s_SymbolNames.push_back('\0');

						if (demangled)
							std::free(demangled);

						s_Symbols.push_back(entry);
					}

					break;
				}
			}

			::munmap(raw, fileSize);

			std::sort(s_Symbols.begin(), s_Symbols.end(),
				[](const SymbolEntry& a, const SymbolEntry& b) { return a.addr < b.addr; });

			s_SymbolsReady.store(true, std::memory_order_release);
		}

		const char* LookupSymbol(uintptr_t fileOffset, unsigned long long* displacement)
		{
			if (!s_SymbolsReady.load(std::memory_order_acquire) || s_Symbols.empty())
				return nullptr;

			auto it = std::upper_bound(s_Symbols.begin(), s_Symbols.end(), fileOffset,
				[](uintptr_t value, const SymbolEntry& entry) { return value < entry.addr; });

			if (it == s_Symbols.begin())
				return nullptr;

			--it;

			if (it->size != 0 && fileOffset >= it->addr + it->size)
				return nullptr;

			*displacement = static_cast<unsigned long long>(fileOffset - it->addr);
			return s_SymbolNames.c_str() + it->nameOffset;
		}

		bool SameFile(const char* a, const char* b)
		{
			if (!a || !b)
				return false;

			const char* slashA = std::strrchr(a, '/');
			const char* slashB = std::strrchr(b, '/');

			return std::strcmp(slashA ? slashA + 1 : a, slashB ? slashB + 1 : b) == 0;
		}

		void WriteStr(const char* text)
		{
			if (s_Fd < 0 || !text)
				return;
			const size_t len = std::strlen(text);
			if (len > 0)
				(void)!::write(s_Fd, text, len);
		}

		void WriteLine(const char* fmt, ...)
		{
			if (s_Fd < 0)
				return;

			char buf[kLineSize];
			va_list ap;
			va_start(ap, fmt);
			const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
			va_end(ap);

			if (n > 0)
				(void)!::write(s_Fd, buf, static_cast<size_t>(n) < sizeof(buf) ? static_cast<size_t>(n) : sizeof(buf) - 1);
		}

		void Stamp(char* out, size_t size, bool compact)
		{
			timespec ts{};
			::clock_gettime(CLOCK_REALTIME, &ts);
			tm t{};
			::localtime_r(&ts.tv_sec, &t);

			if (compact)
				std::snprintf(out, size, "%04d%02d%02d-%02d%02d%02d",
					t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
			else
				std::snprintf(out, size, "%04d-%02d-%02d %02d:%02d:%02d",
					t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
		}

		const char* SignalName(int sig)
		{
			switch (sig)
			{
			case SIGSEGV:	return "SIGSEGV (Illegal memory access)";
			case SIGABRT:	return "SIGABRT (abort)";
			case SIGFPE:	return "SIGFPE (Arithmetic Exception)";
			case SIGILL:	return "SIGILL (Illegal instruction)";
			case SIGBUS:	return "SIGBUS (Bus Error)";
			case SIGSYS:	return "SIGSYS (Illegal system call)";
			default:		return "Unknow Sign";
			}
		}

		void OpenReport(const char* kind)
		{
			char stamp[32];
			Stamp(stamp, sizeof(stamp), true);

			char path[1200];
			std::snprintf(path, sizeof(path), "%s/crash-%s-%s.txt", s_DirBuffer, kind, stamp);
			s_Fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		}

		struct UnwindState
		{
			void**	frames;
			int		count;
			int		max;
		};

		_Unwind_Reason_Code UnwindCallback(_Unwind_Context* ctx, void* arg)
		{
			UnwindState* state = static_cast<UnwindState*>(arg);
			if (state->count >= state->max)
				return _URC_END_OF_STACK;

			const uintptr_t ip = static_cast<uintptr_t>(_Unwind_GetIP(ctx));
			if (ip == 0)
				return _URC_END_OF_STACK;

			state->frames[state->count++] = reinterpret_cast<void*>(ip - 1);
			return _URC_NO_REASON;
		}

		void DumpBacktrace()
		{
			void* frames[kMaxFrames] = {};
			UnwindState state{ frames, 0, kMaxFrames };
			_Unwind_Backtrace(UnwindCallback, &state);

			WriteLine("\nCall stack (%d frames):\n", state.count);

			for (int i = 0; i < state.count; ++i)
			{
				Dl_info info{};
				const bool has = ::dladdr(frames[i], &info) != 0;

				const char* module = "?";
				if (has && info.dli_fname)
				{
					const char* slash = std::strrchr(info.dli_fname, '/');
					module = slash ? slash + 1 : info.dli_fname;
				}

				const uintptr_t addr = reinterpret_cast<uintptr_t>(frames[i]);
				const uintptr_t base = has ? reinterpret_cast<uintptr_t>(info.dli_fbase) : 0;
				const bool isExe = has && SameFile(info.dli_fname, s_ExePath);

				unsigned long long displacement = 0;
				const char* name = nullptr;

				if (isExe && base != 0)
				{
					name = LookupSymbol(addr - base, &displacement);
				}
				else if (has && info.dli_sname)
				{
					name = info.dli_sname;
					displacement = static_cast<unsigned long long>(addr - reinterpret_cast<uintptr_t>(info.dli_saddr));
				}

				if (name)
				{
					WriteLine("  #%02d 0x%016llX %s!%s+0x%llX\n", i,
						static_cast<unsigned long long>(addr),
						module,
						name,
						displacement);
				}
				else
				{
					WriteLine("  #%02d 0x%016llX %s(+0x%llX)\n", i,
						static_cast<unsigned long long>(addr),
						module,
						static_cast<unsigned long long>(has ? addr - base : 0));
				}
			}
		}

		void DumpMaps()
		{
			const int fd = ::open("/proc/self/maps", O_RDONLY);
			if (fd < 0)
				return;

			WriteStr("\nMemory map (/proc/self/maps):\n");

			char buf[4096];
			ssize_t n = 0;
			while ((n = ::read(fd, buf, sizeof(buf))) > 0)
			{
				if (s_Fd >= 0)
					(void)!::write(s_Fd, buf, static_cast<size_t>(n));
			}

			::close(fd);
		}

		void WriteHeader(const char* kind, int sig, const siginfo_t* info)
		{
			char when[32];
			Stamp(when, sizeof(when), false);

			char threadName[64] = {};
#if defined(__GLIBC__)
			::pthread_getname_np(::pthread_self(), threadName, sizeof(threadName));
#endif

			WriteLine("Frostnux crash report (%s)\n", kind);
			WriteLine("Time: %s\n", when);
			WriteLine("Executable: %s\n", s_ExePath[0] ? s_ExePath : "?");
			WriteLine("Process ID: %d\n", static_cast<int>(::getpid()));
			WriteLine("Thread ID: %ld\n", static_cast<long>(::syscall(SYS_gettid)));
			if (threadName[0])
				WriteLine("Thread name: %s\n", threadName);

			if (sig > 0)
			{
				WriteLine("Signal: %d %s\n", sig, SignalName(sig));
				if (info)
				{
					WriteLine("Signal code: %d\n", info->si_code);
					if (sig != SIGABRT)
						WriteLine("Fault address: 0x%016llX\n", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(info->si_addr)));
				}
			}

			WriteStr("\nResolve the addresses above with addr2line -f -C -e <executable> <address>; frames without a symbol only carry a module-relative offset\n");
		}

		void OnSignal(int sig, siginfo_t* info, void* ucontext)
		{
			(void)ucontext;

			if (s_Handling)
			{
				::signal(sig, SIG_DFL);
				::raise(sig);
				return;
			}
			s_Handling = 1;

			OpenReport("signal");
			if (s_Fd < 0)
			{
				::signal(sig, SIG_DFL);
				::raise(sig);
				return;
			}

			WriteHeader("signal", sig, info);
			DumpBacktrace();
			DumpMaps();

			::close(s_Fd);
			s_Fd = -1;

			::signal(sig, SIG_DFL);
			::raise(sig);
		}

		void OnTerminate()
		{
			if (s_Handling)
				::_exit(3);

			s_Handling = 1;

			OpenReport("terminate");
			if (s_Fd >= 0)
			{
				WriteHeader("std::terminate", 0, nullptr);
				DumpBacktrace();
				DumpMaps();

				::close(s_Fd);
				s_Fd = -1;
			}

			::abort();
		}

	}

	void CrashHandler::Install(const std::filesystem::path& reportDir)
	{
		s_Dir = reportDir;
		std::error_code ec;
		std::filesystem::create_directories(s_Dir, ec);

		std::snprintf(s_DirBuffer, sizeof(s_DirBuffer), "%s", s_Dir.string().c_str());

		const ssize_t exeLen = ::readlink("/proc/self/exe", s_ExePath, sizeof(s_ExePath) - 1);
		if (exeLen > 0)
			s_ExePath[exeLen] = '\0';

		JobPool::Get().Submit(LoadSymbols);

		rlimit coreLimit{};
		if (::getrlimit(RLIMIT_CORE, &coreLimit) == 0 && coreLimit.rlim_cur != coreLimit.rlim_max)
		{
			coreLimit.rlim_cur = coreLimit.rlim_max;
			::setrlimit(RLIMIT_CORE, &coreLimit);
		}

		static char altStackBuffer[kAltStackSize];
		stack_t altStack{};
		altStack.ss_sp = altStackBuffer;
		altStack.ss_size = sizeof(altStackBuffer);
		altStack.ss_flags = 0;
		::sigaltstack(&altStack, nullptr);

		struct sigaction action{};
		action.sa_sigaction = OnSignal;
		action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
		::sigemptyset(&action.sa_mask);

		const int signals[] = { SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS, SIGSYS };
		for (int sig : signals)
			::sigaction(sig, &action, nullptr);

		std::set_terminate(OnTerminate);

#if defined(__GLIBC__)
		::pthread_setname_np(::pthread_self(), "MainThread");
#endif

		FX_CORE_INFO("Crash handler installed, report directory: {}", s_Dir.string());
	}

	const std::filesystem::path& CrashHandler::ReportDirectory()
	{
		return s_Dir;
	}

}

#else

namespace Frostnux {

	std::filesystem::path CrashHandler::s_Dir;

	void CrashHandler::Install(const std::filesystem::path& reportDir)
	{
		s_Dir = reportDir;
		std::error_code ec;
		std::filesystem::create_directories(s_Dir, ec);
	}

	const std::filesystem::path& CrashHandler::ReportDirectory()
	{
		return s_Dir;
	}

}

#endif