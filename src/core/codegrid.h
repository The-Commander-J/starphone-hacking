// The code grid: the first mini game. A square of hex codes; the player takes codes into a short buffer, in turn from
// the active row and the active column (the first pick from the top row). Sequences of codes in the buffer reach
// goals: the first opens the lock, the others are bonuses. Plain logic without drawing, so the tests can play it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Hack
{
	struct CodeGridParams
	{
		int              size = 5;            // cells per row and column (4 .. 7)
		int              buffer = 6;          // codes the buffer holds
		std::vector<int> goals = { 3, 3 };    // length of each goal's sequence; the first is the lock
		int              timeMs = 60000;      // 0 = no time limit
		int              symbols = 5;         // different codes in the grid (up to CodeGrid::kCodes)
	};

	class CodeGrid
	{
	public:
		enum class GoalState { kOpen, kDone, kFailed };
		struct Goal
		{
			std::vector<int> codes;
			GoalState        state = GoalState::kOpen;
		};
		struct Cell
		{
			int r = 0, c = 0;
		};

		static constexpr int kCodes = 8;
		static const char*   CodeName(int a_code);  // "1E", "4F", ...

		// a new grid; the lock's sequence and the first bonus can always be reached together
		void Generate(const CodeGridParams& a_params, uint64_t a_seed);

		int  Size() const { return m_size; }
		int  At(int r, int c) const { return m_grid[std::size_t(r * m_size + c)]; }
		bool Used(int r, int c) const { return m_used[std::size_t(r * m_size + c)] != 0; }

		// the active line: a row (index = row) or a column (index = column)
		bool RowMode() const { return m_rowMode; }
		int  Line() const { return m_line; }
		Cell Cursor() const;  // the selected cell

		// moves the selection along the active line to the next free cell (-1 / +1); false if there is none
		bool Move(int a_dir);
		// selects a cell of the active line; false if it is not on it or used
		bool MoveTo(int r, int c);
		// takes the selected code; false if the game is over or the cell is used
		bool Pick();

		const std::vector<int>&  Buffer() const { return m_buffer; }
		int                      BufferMax() const { return m_bufferMax; }
		const std::vector<Goal>& Goals() const { return m_goals; }
		const std::vector<Cell>& Picks() const { return m_picks; }
		const std::vector<int>&  Solution() const { return m_solution; }  // codes of a path that reaches goals 0 and 1
		const std::vector<Cell>& SolutionPath() const { return m_path; }

		// time: Elapse counts down; at 0 the game ends
		void Elapse(int a_ms);
		int  TimeLeftMs() const { return m_timeLeft; }
		int  TimeMs() const { return m_time; }

		bool Over() const { return m_over; }
		bool Won() const { return !m_goals.empty() && m_goals[0].state == GoalState::kDone; }
		// ends the game now (Back: disconnect); what the buffer holds counts
		void Stop();

	private:
		bool FreeIn(int a_line, bool a_row) const;
		void UpdateGoals();
		void CheckOver();

		int                m_size = 5;
		std::vector<int>   m_grid;
		std::vector<char>  m_used;
		bool               m_rowMode = true;
		int                m_line = 0;
		int                m_pos = 0;  // position along the line
		std::vector<int>   m_buffer;
		int                m_bufferMax = 6;
		std::vector<Goal>  m_goals;
		std::vector<Cell>  m_picks;
		std::vector<int>   m_solution;
		std::vector<Cell>  m_path;
		int                m_time = 0, m_timeLeft = 0;
		bool               m_over = false;
	};

	// the parameters for a lock level (0 novice .. 3 master)
	CodeGridParams CodeGridFor(int a_level, bool a_timeLimit);
}
