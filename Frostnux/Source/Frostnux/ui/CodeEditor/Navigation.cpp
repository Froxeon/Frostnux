#include "fxpch.h"
#include "Navigation.h"
#include "Tab.h"
#include <cmath>

namespace Frostnux {

	namespace {
		constexpr size_t kMaxHistorySize = 200;
		constexpr double kScrollEpsilon = 0.5;
	}

	bool NavigationHistory::same(const NavLocation& a, const NavLocation& b)
	{
		return a.tab == b.tab && a.pos == b.pos && std::abs(a.scrollX - b.scrollX) < kScrollEpsilon && std::abs(a.scrollY - b.scrollY) < kScrollEpsilon;
	}

	void NavigationHistory::push(const NavLocation& loc)
	{
		if (!loc.tab) return;

		if (m_Index + 1 < (int)m_Stack.size())
			m_Stack.erase(m_Stack.begin() + m_Index + 1, m_Stack.end());

		if (!m_Stack.empty() && same(m_Stack.back(), loc))
			return;

		m_Stack.push_back(loc);
		m_Index = (int)m_Stack.size() - 1;

		if (m_Stack.size() > kMaxHistorySize)
		{
			const size_t drop = m_Stack.size() - kMaxHistorySize;
			m_Stack.erase(m_Stack.begin(), m_Stack.begin() + (ptrdiff_t)drop);
			m_Index -= (int)drop;
			if (m_Index < 0) m_Index = 0;
		}
	}

	bool NavigationHistory::canBack() const { return m_Index > 0; }

	bool NavigationHistory::canForward() const
	{
		return m_Index >= 0 && m_Index + 1 < (int)m_Stack.size();
	}

	bool NavigationHistory::back(const NavLocation& current, NavLocation& out)
	{
		if (m_Stack.empty())
		{
			if (current.tab)
			{
				m_Stack.push_back(current);
				m_Index = 0;
			}
			return false;
		}

		if (!same(m_Stack[(size_t)m_Index], current))
		{
			if (m_Index + 1 < (int)m_Stack.size())
				m_Stack.erase(m_Stack.begin() + m_Index + 1, m_Stack.end());

			m_Stack.push_back(current);
			m_Index = (int)m_Stack.size() - 1;

			if (m_Stack.size() > kMaxHistorySize)
			{
				const size_t drop = m_Stack.size() - kMaxHistorySize;
				m_Stack.erase(m_Stack.begin(), m_Stack.begin() + (ptrdiff_t)drop);
				m_Index -= (int)drop;
				if (m_Index < 0) m_Index = 0;
			}
		}

		if (m_Index <= 0) return false;
		--m_Index;
		out = m_Stack[(size_t)m_Index];
		return true;
	}

	bool NavigationHistory::forward(const NavLocation& current, NavLocation& out)
	{
		if (m_Index < 0) return false;

		if (!m_Stack.empty() && !same(m_Stack[(size_t)m_Index], current))
		{
			if (m_Index + 1 < (int)m_Stack.size())
				m_Stack.erase(m_Stack.begin() + m_Index + 1, m_Stack.end());
			return false;
		}

		if (!canForward()) return false;
		++m_Index;
		out = m_Stack[(size_t)m_Index];
		return true;
	}

	void NavigationHistory::clear()
	{
		m_Stack.clear();
		m_Index = -1;
	}

}
