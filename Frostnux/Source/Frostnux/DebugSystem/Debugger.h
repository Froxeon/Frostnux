#pragma once
#include "MIData.h"
#include <string>
#include <functional>
#include <memory>
#include <unordered_set>

namespace Frostnux {

	enum class DebugState : uint8_t { NotRunning, Launching, Stopped, Running };

	class IDebugger
	{
	public:
		virtual ~IDebugger() = default;

		virtual bool Launch(const std::string& exePath, const std::string& workingDir) = 0;
		virtual void Shutdown() = 0;

		virtual void SyncBreakpoints(const std::unordered_set<std::string>& wanted) = 0;

		virtual void Continue() = 0;
		virtual void Pause() = 0;
		virtual void StepOver() = 0;
		virtual void StepInto() = 0;
		virtual void StepOut() = 0;
		virtual void Stop() = 0;

		virtual void SelectFrame(int level) = 0;
		virtual std::string Evaluate(const std::string& expr) = 0;

		[[nodiscard]] virtual DebugState State() const = 0;
		[[nodiscard]] virtual MI::Frame CurrentFrame() const = 0;
		[[nodiscard]] virtual std::vector<MI::Frame> Stack() const = 0;
		[[nodiscard]] virtual std::vector<MI::Variable> Variables() const = 0;

		virtual void AddWatch(const std::string& expr) = 0;
		virtual void RemoveWatch(int index) = 0;
		virtual std::vector<MI::Variable> GetWatches() const = 0;

		virtual std::vector<MI::Variable> ExpandVariable(const std::string& path) = 0;

		struct ExpandResult
		{
			std::string					path;
			std::vector<MI::Variable>	children;
		};

		virtual void RequestExpand(const std::string& path) = 0;
		virtual bool PollExpand(ExpandResult& out) = 0;

		std::function<void()> OnRunning;
		std::function<void(const MI::Frame&)> OnStopped;
		std::function<void()> OnExited;
		std::function<void(const std::string&)> OnOutput;
		std::function<void(const std::string&)> OnError;
	};

	std::unique_ptr<IDebugger> CreateDebugger();

}
