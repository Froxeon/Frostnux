#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace Frostnux {

	class CancelToken
	{
	public:
		void Cancel();
		bool IsCancelled() const;

	private:
		std::atomic<bool> m_Cancelled{ false };
	};

	class Job
	{
	public:
		Job() = default;
		explicit Job(std::function<void()> fn);
		~Job();

		Job(const Job&) = delete;
		Job& operator=(const Job&) = delete;
		Job(Job&& other) noexcept;
		Job& operator=(Job&& other) noexcept;

		void Start(std::function<void()> fn);
		void Join();
		void Detach();
		bool Done() const;

		const std::shared_ptr<CancelToken>& Token() const { return m_Token; }

	private:
		std::thread m_Thread;
		std::shared_ptr<CancelToken> m_Token = std::make_shared<CancelToken>();
		std::atomic<bool> m_Done{ false };
	};

	class JobPool
	{
	public:
		static JobPool& Get();

		void Submit(std::function<void()> fn);
		void Reap();
		void JoinAll();
		void Abandon();

		~JobPool();

	private:
		JobPool() = default;
		void ReapLocked();

		std::mutex m_Mutex;
		std::vector<std::unique_ptr<Job>> m_Jobs;
	};

}