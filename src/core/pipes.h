// The conduit grid: rotate pipe tiles until power flows from the source on the left to every node on the right
// (and at higher levels also to one below). The doors' game. No drawing here (see pipes_game.cpp).
#pragma once

#include <cstdint>
#include <random>
#include <vector>

namespace Hack
{
	struct PipesConfig
	{
		int cols = 5, rows = 5;
		int sinks = 1;       // 1: a node on the right; 2: also one below; 3: and a second one on the right
		int tees = 10;       // percent of filler tiles that are T pieces
		int slack = 6;       // rotations above the shortest way that still keep the digipick
		int timeMs = 0;      // 0 = no limit
		int wind = 15;       // how far the lines may wander from the shortest way (more: longer, winding lines)
	};

	// lock level 0 (novice) .. 3 (master)
	PipesConfig PipesFor(int a_level, bool a_timeLimit);

	class Pipes
	{
	public:
		// the sides of a tile, as bits
		enum Side : uint8_t { kN = 1, kE = 2, kS = 4, kW = 8 };
		struct Port
		{
			int r = 0, c = 0;   // the tile it touches
			uint8_t side = kW;  // the side of that tile
		};

		static uint8_t Rotate(uint8_t a_mask) { return uint8_t(((a_mask << 1) | (a_mask >> 3)) & 15); }  // clockwise

		void Generate(const PipesConfig& a_cfg, uint64_t a_seed);

		void Move(int a_dr, int a_dc);
		bool MoveTo(int r, int c);
		bool Turn();  // rotates the tile under the cursor; false when over
		void Elapse(int a_ms);
		void Stop();

		bool Over() const { return m_over; }
		bool Won() const { return m_won; }
		int  TimeMs() const { return m_cfg.timeMs; }
		int  TimeLeftMs() const { return m_left; }
		int  Rows() const { return m_cfg.rows; }
		int  Cols() const { return m_cfg.cols; }
		int  Turns() const { return m_turns; }
		int  Par() const { return m_par; }  // turns that still keep the digipick
		int  CursorR() const { return m_r; }
		int  CursorC() const { return m_c; }
		uint8_t At(int r, int c) const { return m_tiles[std::size_t(r * m_cfg.cols + c)]; }
		bool OnPath(int r, int c) const { return m_solution[std::size_t(r * m_cfg.cols + c)] != 0; }

		const Port&              Source() const { return m_source; }
		const std::vector<Port>& Sinks() const { return m_sinks; }
		// steps from the source per tile with power, -1 without
		std::vector<int> Power() const;
		bool             SinkPowered(std::size_t a_i, const std::vector<int>& a_power) const;
		// turns per tile that lay the generated solution (0..3)
		std::vector<int> SolutionTurns() const;

	private:
		bool Lay(int r0, int c0, int r1, int c1, std::vector<uint8_t>& a_grid, bool a_avoid);
		void Check();

		PipesConfig          m_cfg;
		std::mt19937_64      m_rng;
		std::vector<uint8_t> m_tiles, m_solution;
		Port                 m_source;
		std::vector<Port>    m_sinks;
		int                  m_r = 0, m_c = 0, m_turns = 0, m_par = 0, m_left = 0;
		bool                 m_over = false, m_won = false;
	};
}
