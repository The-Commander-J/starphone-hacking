#include "core/pipes.h"

#include <algorithm>
#include <bit>
#include <deque>

namespace Hack
{
	namespace
	{
		constexpr int     kDr[4] = { -1, 0, 1, 0 };
		constexpr int     kDc[4] = { 0, 1, 0, -1 };
		constexpr uint8_t kBit[4] = { Pipes::kN, Pipes::kE, Pipes::kS, Pipes::kW };
		constexpr uint8_t kOpp[4] = { Pipes::kS, Pipes::kW, Pipes::kN, Pipes::kE };
	}

	PipesConfig PipesFor(int a_level, bool a_timeLimit)
	{
		static const PipesConfig k[4] = { { 5, 5, 1, 12, 8, 90000, 18 }, { 6, 6, 2, 22, 7, 85000, 26 }, { 7, 6, 2, 30, 6, 80000, 34 },
			{ 8, 6, 3, 38, 6, 80000, 42 } };
		PipesConfig c = k[std::clamp(a_level, 0, 3)];
		if (!a_timeLimit) c.timeMs = 0;
		return c;
	}

	bool Pipes::Lay(int r0, int c0, int r1, int c1, std::vector<uint8_t>& a_grid, bool a_avoid)
	{
		const int R = m_cfg.rows, C = m_cfg.cols;
		const int start = r0 * C + c0, goal = r1 * C + c1;
		struct Frame
		{
			int cell;
			int order[4];
			int k;
		};
		std::vector<int> seen(std::size_t(R * C), 0);
		auto             frame = [&](int cell) {
			Frame f{ cell, { 0, 1, 2, 3 }, 0 };
			int   score[4];
			for (int d = 0; d < 4; ++d) {
				const int nr = cell / C + kDr[d], nc = cell % C + kDc[d];
				score[d] = (std::abs(nr - r1) + std::abs(nc - c1)) * 10 + int(m_rng() % uint64_t(std::max(1, m_cfg.wind)));
			}
			std::sort(f.order, f.order + 4, [&](int a, int b) { return score[a] < score[b]; });
			return f;
		};
		std::vector<Frame> st;
		seen[std::size_t(start)] = 1;
		st.push_back(frame(start));
		for (int steps = 0; !st.empty() && st.back().cell != goal && steps < 6000; ++steps) {
			Frame& f = st.back();
			if (f.k >= 4) {
				st.pop_back();
				continue;
			}
			const int d = f.order[f.k++];
			const int nr = f.cell / C + kDr[d], nc = f.cell % C + kDc[d];
			if (nr < 0 || nc < 0 || nr >= R || nc >= C) continue;
			const int n = nr * C + nc;
			if (seen[std::size_t(n)] || (a_avoid && a_grid[std::size_t(n)] != 0 && n != goal)) continue;
			seen[std::size_t(n)] = 1;
			st.push_back(frame(n));
		}
		if (st.empty() || st.back().cell != goal) return false;
		for (std::size_t i = 0; i + 1 < st.size(); ++i) {
			const int a = st[i].cell, b = st[i + 1].cell;
			for (int d = 0; d < 4; ++d)
				if (a / C + kDr[d] == b / C && a % C + kDc[d] == b % C) {
					a_grid[std::size_t(a)] |= kBit[d];
					a_grid[std::size_t(b)] |= kOpp[d];
				}
		}
		return true;
	}

	void Pipes::Generate(const PipesConfig& a_cfg, uint64_t a_seed)
	{
		*this = Pipes();
		m_cfg = a_cfg;
		m_rng.seed(a_seed);
		auto      rnd = [&](int n) { return int(m_rng() % uint64_t(std::max(1, n))); };
		const int R = m_cfg.rows, C = m_cfg.cols;
		std::vector<uint8_t> grid;
		for (int attempt = 0; attempt < 200; ++attempt) {
			grid.assign(std::size_t(R * C), 0);
			m_sinks.clear();
			m_source = { rnd(R), 0, kW };
			m_sinks.push_back({ rnd(R), C - 1, kE });
			if (!Lay(m_source.r, 0, m_sinks[0].r, C - 1, grid, true)) continue;
			if (m_cfg.sinks >= 2) m_sinks.push_back({ R - 1, C / 2 + rnd(std::max(1, C / 2 - 1)), kS });
			if (m_cfg.sinks >= 3) {
				// a second node on the right, two rows or more away from the first
				int r2 = rnd(R);
				for (int t = 0; t < 20 && std::abs(r2 - m_sinks[0].r) < 2; ++t) r2 = rnd(R);
				if (std::abs(r2 - m_sinks[0].r) < 2) r2 = m_sinks[0].r < R / 2 ? R - 1 : 0;
				m_sinks.push_back({ r2, C - 1, kE });
			}
			bool ok = true;
			for (std::size_t si = 1; si < m_sinks.size() && ok; ++si) {
				const auto& sk = m_sinks[si];
				const int   goal = sk.r * C + sk.c;
				if (grid[std::size_t(goal)] != 0) continue;
				// branch off the lines laid so far
				std::vector<int> from;
				for (int i = 0; i < R * C; ++i)
					if (grid[std::size_t(i)] && std::popcount(unsigned(grid[std::size_t(i)])) == 2) from.push_back(i);
				std::shuffle(from.begin(), from.end(), m_rng);
				ok = false;
				for (std::size_t k = 0; k < from.size() && k < 12 && !ok; ++k) {
					auto g2 = grid;
					if (Lay(from[k] / C, from[k] % C, sk.r, sk.c, g2, true)) {
						grid = g2;
						ok = true;
					}
				}
			}
			if (!ok) continue;
			grid[std::size_t(m_source.r * C)] |= kW;
			for (const auto& p : m_sinks) grid[std::size_t(p.r * C + p.c)] |= p.side;
			break;
		}
		m_solution = grid;

		// the tiles: the solution turned at random, the rest filled with pieces
		for (int tries = 0; tries < 20; ++tries) {
			m_tiles.assign(grid.size(), 0);
			for (std::size_t i = 0; i < grid.size(); ++i) {
				uint8_t t = grid[i];
				if (!t) t = rnd(100) < m_cfg.tees ? uint8_t(kN | kE | kS) : (rnd(2) ? uint8_t(kN | kS) : uint8_t(kN | kE));
				for (int k = rnd(4); k > 0; --k) t = Rotate(t);
				m_tiles[i] = t;
			}
			bool solved = true;
			const auto pw = Power();
			for (std::size_t s = 0; s < m_sinks.size(); ++s) solved = solved && SinkPowered(s, pw);
			if (!solved) break;
		}
		int turns = 0;
		for (int k : SolutionTurns()) turns += k;
		m_par = turns + m_cfg.slack;
		m_left = m_cfg.timeMs;
		m_r = m_source.r, m_c = 0;
	}

	std::vector<int> Pipes::SolutionTurns() const
	{
		std::vector<int> out(m_tiles.size(), 0);
		for (std::size_t i = 0; i < m_tiles.size(); ++i) {
			if (!m_solution[i]) continue;
			uint8_t t = m_tiles[i];
			for (int k = 0; k < 4; ++k, t = Rotate(t))
				if (t == m_solution[i]) {
					out[i] = k;
					break;
				}
		}
		return out;
	}

	std::vector<int> Pipes::Power() const
	{
		const int        C = m_cfg.cols;
		std::vector<int> dist(m_tiles.size(), -1);
		const int        s = m_source.r * C + m_source.c;
		if (!(m_tiles[std::size_t(s)] & m_source.side)) return dist;
		std::deque<int> q{ s };
		dist[std::size_t(s)] = 0;
		while (!q.empty()) {
			const int a = q.front();
			q.pop_front();
			for (int d = 0; d < 4; ++d) {
				if (!(m_tiles[std::size_t(a)] & kBit[d])) continue;
				const int nr = a / C + kDr[d], nc = a % C + kDc[d];
				if (nr < 0 || nc < 0 || nr >= m_cfg.rows || nc >= C) continue;
				const int b = nr * C + nc;
				if (dist[std::size_t(b)] >= 0 || !(m_tiles[std::size_t(b)] & kOpp[d])) continue;
				dist[std::size_t(b)] = dist[std::size_t(a)] + 1;
				q.push_back(b);
			}
		}
		return dist;
	}

	bool Pipes::SinkPowered(std::size_t a_i, const std::vector<int>& a_power) const
	{
		const auto& p = m_sinks[a_i];
		const int   cell = p.r * m_cfg.cols + p.c;
		return a_power[std::size_t(cell)] >= 0 && (m_tiles[std::size_t(cell)] & p.side);
	}

	void Pipes::Move(int a_dr, int a_dc)
	{
		if (m_over) return;
		m_r = (m_r + a_dr + m_cfg.rows) % m_cfg.rows;
		m_c = (m_c + a_dc + m_cfg.cols) % m_cfg.cols;
	}

	bool Pipes::MoveTo(int r, int c)
	{
		if (m_over || r < 0 || c < 0 || r >= m_cfg.rows || c >= m_cfg.cols) return false;
		m_r = r, m_c = c;
		return true;
	}

	bool Pipes::Turn()
	{
		if (m_over) return false;
		auto& t = m_tiles[std::size_t(m_r * m_cfg.cols + m_c)];
		t = Rotate(t);
		++m_turns;
		Check();
		return true;
	}

	void Pipes::Check()
	{
		const auto pw = Power();
		for (std::size_t s = 0; s < m_sinks.size(); ++s)
			if (!SinkPowered(s, pw)) return;
		m_won = m_over = true;
	}

	void Pipes::Elapse(int a_ms)
	{
		if (m_over || m_cfg.timeMs <= 0) return;
		m_left = std::max(0, m_left - a_ms);
		if (m_left == 0) m_over = true;
	}

	void Pipes::Stop() { m_over = true; }
}
