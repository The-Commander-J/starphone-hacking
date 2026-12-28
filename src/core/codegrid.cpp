#include "core/codegrid.h"

#include <algorithm>
#include <random>

namespace Hack
{
	const char* CodeGrid::CodeName(int a_code)
	{
		static const char* const kNames[kCodes] = { "1E", "4F", "9D", "A2", "C7", "E5", "BD", "7A" };
		return a_code >= 0 && a_code < kCodes ? kNames[a_code] : "??";
	}

	CodeGridParams CodeGridFor(int a_level, bool a_timeLimit)
	{
		CodeGridParams p;
		switch (std::clamp(a_level, 0, 3)) {
		case 0: p.size = 5, p.buffer = 6, p.goals = { 3, 3 }, p.symbols = 5, p.timeMs = 75000; break;
		case 1: p.size = 5, p.buffer = 7, p.goals = { 3, 4 }, p.symbols = 6, p.timeMs = 65000; break;
		case 2: p.size = 6, p.buffer = 8, p.goals = { 4, 4, 3 }, p.symbols = 7, p.timeMs = 55000; break;
		default: p.size = 6, p.buffer = 8, p.goals = { 4, 5, 4 }, p.symbols = 8, p.timeMs = 50000; break;
		}
		if (!a_timeLimit) p.timeMs = 0;
		return p;
	}

	void CodeGrid::Generate(const CodeGridParams& a_p, uint64_t a_seed)
	{
		std::mt19937_64 rng(a_seed);
		auto            rnd = [&](int n) { return int(rng() % uint64_t(std::max(1, n))); };
		m_size = std::clamp(a_p.size, 4, 7);
		m_bufferMax = std::clamp(a_p.buffer, 2, 10);
		const int symbols = std::clamp(a_p.symbols, 3, kCodes);
		const int n = m_size * m_size;

		// a path of buffer length that keeps the rules (top row first, then column, row, ...)
		std::vector<Cell> path;
		for (int attempt = 0; attempt < 500 && int(path.size()) < m_bufferMax; ++attempt) {
			path.clear();
			std::vector<char> taken(std::size_t(n), 0);
			bool              row = true;
			int               line = 0;
			while (int(path.size()) < m_bufferMax) {
				std::vector<int> free;
				for (int i = 0; i < m_size; ++i) {
					const int r = row ? line : i, c = row ? i : line;
					if (!taken[std::size_t(r * m_size + c)]) free.push_back(i);
				}
				if (free.empty()) break;
				const int i = free[std::size_t(rnd(int(free.size())))];
				const int r = row ? line : i, c = row ? i : line;
				taken[std::size_t(r * m_size + c)] = 1;
				path.push_back({ r, c });
				line = row ? c : r;
				row = !row;
			}
		}

		// the grid: no code twice in a row next to itself, so runs like 1E 1E 1E do not come up
		m_grid.assign(std::size_t(n), 0);
		auto pick = [&](int r, int c, int a_avoid) {
			for (int t = 0; t < 40; ++t) {
				const int v = rnd(symbols);
				if (v == a_avoid) continue;
				if (c > 0 && At(r, c - 1) == v) continue;
				if (r > 0 && At(r - 1, c) == v) continue;
				if (t < 20 && c + 1 < m_size && At(r, c + 1) == v) continue;
				if (t < 20 && r + 1 < m_size && At(r + 1, c) == v) continue;
				return v;
			}
			return (a_avoid + 1 + rnd(symbols - 1)) % symbols;
		};
		for (int r = 0; r < m_size; ++r)
			for (int c = 0; c < m_size; ++c) m_grid[std::size_t(r * m_size + c)] = pick(r, c, -1);
		// along the path: never the same code twice in a row, and every code at most twice
		std::vector<int> count(std::size_t(symbols), 0);
		int              prev = -1;
		for (const auto& cell : path) {
			int v = At(cell.r, cell.c);
			if (v == prev || count[std::size_t(v)] >= 2) {
				for (int t = 0; t < 40; ++t) {
					const int w = rnd(symbols);
					if (w != prev && count[std::size_t(w)] < 2) {
						v = w;
						break;
					}
				}
				m_grid[std::size_t(cell.r * m_size + cell.c)] = v;
			}
			++count[std::size_t(v)];
			prev = v;
		}
		m_solution.clear();
		for (const auto& cell : path) m_solution.push_back(At(cell.r, cell.c));
		m_path = path;

		// goal 0 and goal 1 lie on the path (they may overlap); further goals are random
		m_goals.clear();
		const int len = int(m_solution.size());
		for (std::size_t g = 0; g < a_p.goals.size(); ++g) {
			const int l = std::clamp(a_p.goals[g], 1, std::max(1, len));
			Goal      goal;
			if (g < 2 && len >= l) {
				const int start = rnd(len - l + 1);
				goal.codes.assign(m_solution.begin() + start, m_solution.begin() + start + l);
			} else {
				for (int i = 0; i < l; ++i) {
					int v = rnd(symbols);
					while (i > 0 && v == goal.codes.back()) v = rnd(symbols);
					goal.codes.push_back(v);
				}
			}
			m_goals.push_back(std::move(goal));
		}
		// the bonus should not be the same as the lock's sequence
		if (m_goals.size() > 1 && m_goals[1].codes == m_goals[0].codes && len >= int(m_goals[1].codes.size())) {
			const int l = int(m_goals[1].codes.size());
			for (int s = 0; s + l <= len; ++s) {
				std::vector<int> v(m_solution.begin() + s, m_solution.begin() + s + l);
				if (v != m_goals[0].codes) {
					m_goals[1].codes = v;
					break;
				}
			}
		}

		m_used.assign(std::size_t(n), 0);
		m_buffer.clear();
		m_picks.clear();
		m_rowMode = true;
		m_line = 0;
		m_pos = 0;
		m_time = m_timeLeft = std::max(0, a_p.timeMs);
		m_over = false;
	}

	CodeGrid::Cell CodeGrid::Cursor() const { return m_rowMode ? Cell{ m_line, m_pos } : Cell{ m_pos, m_line }; }

	bool CodeGrid::FreeIn(int a_line, bool a_row) const
	{
		for (int i = 0; i < m_size; ++i)
			if (!(a_row ? Used(a_line, i) : Used(i, a_line))) return true;
		return false;
	}

	bool CodeGrid::Move(int a_dir)
	{
		if (m_over || a_dir == 0) return false;
		for (int step = 1; step < m_size; ++step) {
			const int p = ((m_pos + a_dir * step) % m_size + m_size) % m_size;
			const int r = m_rowMode ? m_line : p, c = m_rowMode ? p : m_line;
			if (!Used(r, c)) {
				m_pos = p;
				return true;
			}
		}
		return false;
	}

	bool CodeGrid::MoveTo(int r, int c)
	{
		if (m_over || r < 0 || c < 0 || r >= m_size || c >= m_size || (m_rowMode ? r : c) != m_line || Used(r, c)) return false;
		m_pos = m_rowMode ? c : r;
		return true;
	}

	bool CodeGrid::Pick()
	{
		if (m_over) return false;
		const Cell cell = Cursor();
		if (Used(cell.r, cell.c)) return false;
		m_used[std::size_t(cell.r * m_size + cell.c)] = 1;
		m_buffer.push_back(At(cell.r, cell.c));
		m_picks.push_back(cell);
		// the next line crosses the picked cell
		m_line = m_rowMode ? cell.c : cell.r;
		m_pos = m_rowMode ? cell.r : cell.c;
		m_rowMode = !m_rowMode;
		UpdateGoals();
		CheckOver();
		// the cursor stays on the picked cell; the next arrow moves along the new line
		return true;
	}

	void CodeGrid::UpdateGoals()
	{
		const int free = m_bufferMax - int(m_buffer.size());
		for (auto& g : m_goals) {
			if (g.state != GoalState::kOpen) continue;
			const int l = int(g.codes.size());
			const bool found = int(m_buffer.size()) >= l &&
			                   std::search(m_buffer.begin(), m_buffer.end(), g.codes.begin(), g.codes.end()) != m_buffer.end();
			if (found) {
				g.state = GoalState::kDone;
				continue;
			}
			// the longest end of the buffer that starts the sequence: what is still missing must fit
			int overlap = 0;
			for (int k = std::min(l - 1, int(m_buffer.size())); k > 0; --k) {
				if (std::equal(g.codes.begin(), g.codes.begin() + k, m_buffer.end() - k)) {
					overlap = k;
					break;
				}
			}
			if (l - overlap > free) g.state = GoalState::kFailed;
		}
	}

	void CodeGrid::CheckOver()
	{
		const bool full = int(m_buffer.size()) >= m_bufferMax;
		const bool open = std::any_of(m_goals.begin(), m_goals.end(), [](const Goal& g) { return g.state == GoalState::kOpen; });
		if (full || !open || !FreeIn(m_line, m_rowMode)) Stop();
	}

	void CodeGrid::Stop()
	{
		if (m_over) return;
		m_over = true;
		for (auto& g : m_goals)
			if (g.state == GoalState::kOpen) g.state = GoalState::kFailed;
	}

	void CodeGrid::Elapse(int a_ms)
	{
		if (m_over || m_time <= 0 || a_ms <= 0) return;
		m_timeLeft = std::max(0, m_timeLeft - a_ms);
		if (m_timeLeft == 0) Stop();
	}
}
