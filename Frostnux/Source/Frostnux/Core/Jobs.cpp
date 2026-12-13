#include <fxpch.h>
#include "Frostnux/Core/Jobs.h"

namespace Frostnux {

	void CancelToken::Cancel()
	{
		m_Cancelled.store(true, std::memory_order_release);
	}

	bool CancelToken::IsCancelled() const
	{
		return m_Cancelled.load(std::memory_order_acquire);
	}

	Job::Job(std::function<void()> fn)
	{
		Start(std::move(fn));
	}

	Job::~Job()
	{
		Join();
	}

	Job::Job(Job&& other) noexcept
		: m_Thread(std::move(other.m_Thread)), m_Token(std::move(other.m_Token))
	{
		m_Done.store(other.m_Done.load(std::memory_order_acquire), std::memory_order_release);
	}

	Job& Job::operator=(Job&& other) noexcept
	{
		if (this != &other)
		{
			Join();
			m_Thread = std::move(other.m_Thread);
			m_Token = std::move(other.m_Token);
			m_Done.store(other.m_Done.load(std::memory_order_acquire), std::memory_order_release);
		}
		return *this;
	}

	void Job::Start(std::function<void()> fn)
	{
		Join();
		m_Done.store(false, std::memory_order_release);
		m_Token = std::make_shared<CancelToken>();
		m_Thread = std::thread([this, fn = std::move(fn)]()
		{
			if (fn)
				fn();
			m_Done.store(true, std::memory_order_release);
		});
	}

	void Job::Join()
	{
		if (m_Thread.joinable())
			m_Thread.join();
	}

	void Job::Detach()
	{
		if (m_Thread.joinable())
			m_Thread.detach();
	}

	bool Job::Done() const
	{
		return m_Done.load(std::memory_order_acquire);
	}

	JobPool& JobPool::Get()
	{
		static JobPool pool;
		return pool;
	}

	void JobPool::Submit(std::function<void()> fn)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		ReapLocked();
		m_Jobs.push_back(std::make_unique<Job>(std::move(fn)));
	}

	void JobPool::Reap()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		ReapLocked();
	}

	void JobPool::ReapLocked()
	{
		std::erase_if(m_Jobs, [](const std::unique_ptr<Job>& job)
		{
			if (!job->Done())
				return false;
			job->Join();
			return true;
		});
	}

	void JobPool::JoinAll()
	{
		std::vector<std::unique_ptr<Job>> jobs;
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			jobs.swap(m_Jobs);
		}
		for (const auto& job : jobs)
			job->Join();
	}

	void JobPool::Abandon()
	{
		std::vector<std::unique_ptr<Job>> jobs;
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			jobs.swap(m_Jobs);
		}
		for (const auto& job : jobs)
			job->Detach();
	}

	JobPool::~JobPool()
	{
		Abandon();
	}

}