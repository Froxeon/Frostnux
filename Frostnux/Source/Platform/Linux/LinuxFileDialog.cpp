#include "fxpch.h"

#ifdef FX_PLATFORM_LINUX

#include "Frostnux/Core/FileDialog.h"
#include <cstdio>
#include <sstream>
#include <vector>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>

namespace Frostnux {

	namespace {

		std::string FirstPattern(const std::string& filter)
		{
			auto first = filter.find('|');
			if (first == std::string::npos) return "*.*";
			auto end = filter.find('|', first + 1);
			std::string patterns = filter.substr(first + 1, end == std::string::npos ? std::string::npos : end - first - 1);

			std::string out;
			std::stringstream ss(patterns);
			std::string p;
			bool first2 = true;
			while (std::getline(ss, p, ';'))
			{
				if (!first2) out += ' ';
				out += p;
				first2 = false;
			}
			return out.empty() ? "*.*" : out;
		}

		std::string RunZenity(const std::vector<std::string>& args)
		{
			int fds[2];
			if (pipe(fds) != 0) return {};

			const pid_t pid = fork();
			if (pid == 0)
			{
				dup2(fds[1], STDOUT_FILENO);

				const int devNull = open("/dev/null", O_WRONLY);
				if (devNull >= 0)
				{
					dup2(devNull, STDERR_FILENO);
					close(devNull);
				}

				close(fds[0]);
				close(fds[1]);

				std::vector<char*> raw;
				raw.reserve(args.size() + 1);
				for (const auto& a : args)
					raw.push_back(const_cast<char*>(a.c_str()));
				raw.push_back(nullptr);

				execvp(raw[0], raw.data());
				_exit(127);
			}

			if (pid < 0)
			{
				close(fds[0]);
				close(fds[1]);
				return {};
			}

			close(fds[1]);

			std::string result;
			char buf[4096];
			ssize_t n = 0;
			while ((n = read(fds[0], buf, sizeof(buf))) > 0)
				result.append(buf, static_cast<size_t>(n));
			close(fds[0]);

			int status = 0;
			while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

			if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return {};

			while (!result.empty() && (result.back() == '\n' || result.back() == '\r'))
				result.pop_back();

			return result;
		}
	}

	std::string SaveFileDialog(const std::string& defaultName, const std::string& filter)
	{
		const std::string patterns = FirstPattern(filter);

		std::vector<std::string> args{ "zenity", "--file-selection", "--save", "--confirm-overwrite" };
		args.push_back("--file-filter=" + patterns);
		if (!defaultName.empty())
			args.push_back("--filename=" + defaultName);

		return RunZenity(args);
	}

	std::string OpenFileDialog(const std::string& filter)
	{
		const std::string patterns = FirstPattern(filter);

		std::vector<std::string> args{ "zenity", "--file-selection" };
		args.push_back("--file-filter=" + patterns);

		return RunZenity(args);
	}

	std::string SelectFolderDialog()
	{
		return RunZenity({ "zenity", "--file-selection", "--directory" });
	}

}

#endif