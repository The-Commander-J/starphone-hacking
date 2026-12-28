// The code grid as a mini game: CodeGrid's rules, the goals' meaning and the play area's picture.
#include "core/codegrid.h"
#include "core/draw.h"
#include "core/minigame.h"

#include <algorithm>
#include <cstdio>

namespace Hack
{
	namespace
	{
		constexpr int kBuildMs = 1250;

		std::string Clock(int a_ms)
		{
			const int s = (std::max(0, a_ms) + 999) / 1000;
			char      buf[16];
			std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
			return buf;
		}

		std::vector<GoalInfo> GoalsOf(const CodeGrid& g, bool de)
		{
			std::vector<GoalInfo> out;
			const auto&           buf = g.Buffer();
			for (std::size_t i = 0; i < g.Goals().size(); ++i) {
				const auto& src = g.Goals()[i];
				GoalInfo    gi;
				gi.id = i == 0 ? "lock" : (i == 1 ? "digipick" : "bonus" + std::to_string(i));
				gi.label = i == 0 ? (de ? "SCHLOSS ÖFFNEN" : "OPEN THE LOCK") : (i == 1 ? (de ? "DIGIPICK BEHALTEN" : "KEEP THE DIGIPICK") : "BONUS");
				gi.required = i == 0;
				gi.state = src.state == CodeGrid::GoalState::kDone ? GoalInfo::kDone :
				           (src.state == CodeGrid::GoalState::kFailed ? GoalInfo::kFailed : GoalInfo::kOpen);
				for (int c : src.codes) gi.codes.push_back(CodeGrid::CodeName(c));
				if (gi.state == GoalInfo::kDone) gi.matched = int(src.codes.size());
				else if (gi.state == GoalInfo::kOpen) {
					const int l = int(src.codes.size());
					for (int k = std::min(l - 1, int(buf.size())); k > 0; --k)
						if (std::equal(src.codes.begin(), src.codes.begin() + k, buf.end() - k)) {
							gi.matched = k;
							break;
						}
				}
				out.push_back(std::move(gi));
			}
			return out;
		}

		void PaintGrid(Canvas& c, const Layout& L, int tMs, const CodeGrid& g, bool de, int pickAgo)
		{
			// ---- the strip: time and buffer ----
			Draw::Chamfer(c, L, 24, 60, 250, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 34, 69, de ? "ZUGRIFFSFENSTER" : "ACCESS WINDOW", 9.5f, 2, kMainLight);
			const std::string clock = g.TimeMs() > 0 ? Clock(g.TimeLeftMs()) : "--:--";
			const float       cw = Draw::TextW(c, L, clock, 16) + 14;
			c.Frame(L.X(262 - cw), L.Y(65), L.S(cw), L.S(22), 1, kEdge);
			const bool low = g.TimeMs() > 0 && g.TimeLeftMs() < 10000;
			Draw::Text(c, L, 262 - cw + 7, 67, clock, 16, low && (tMs / 400) % 2 ? kAlarm : kInk);
			Draw::Bar(c, L, 34, 94, 228, 5, g.TimeMs() > 0 ? float(g.TimeLeftMs()) / float(g.TimeMs()) : 1.0f, low ? kAlarm : kEdge);
			Draw::Spaced(c, L, 34, 106, de ? "PROTOKOLL 7-A · SCHICHT 1" : "PROTOCOL 7-A · LAYER 1", 7, 0.6f, kMicro);

			Draw::Chamfer(c, L, 288, 60, 324, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 298, 69, de ? "PUFFER" : "BUFFER", 9.5f, 2, kMainLight);
			const std::string used = std::to_string(g.Buffer().size()) + " / " + std::to_string(g.BufferMax()) + (de ? " BELEGT" : " USED");
			Draw::Spaced(c, L, 600 - Draw::SpacedWidth(c, L, used, 7, 0.6f), 70, used, 7, 0.6f, kMicro);
			const int   n = g.BufferMax();
			const float gap = 5, sw = std::min(38.0f, (300.0f - gap * float(n - 1)) / float(n));
			for (int i = 0; i < n; ++i) {
				const bool full = i < int(g.Buffer().size());
				const bool fresh = full && i == int(g.Buffer().size()) - 1 && pickAgo >= 0 && pickAgo < 160;
				const bool next = !full && i == int(g.Buffer().size()) && !g.Over() && (tMs / 450) % 2 == 0;
				Draw::Slot(c, L, 298 + float(i) * (sw + gap), 86, sw, 26, full ? CodeGrid::CodeName(g.Buffer()[std::size_t(i)]) : "", full || next,
					fresh);
			}

			// ---- the grid ----
			const int   size = g.Size();
			const std::string line = g.RowMode() ? (de ? "ZEILE " : "ROW ") + std::to_string(g.Line() + 1) :
			                                       (de ? "SPALTE " : "COLUMN ") + std::to_string(g.Line() + 1);
			Draw::Panel(c, L, 24, 132, 300, 358, de ? "CODE-RASTER" : "CODE GRID",
				std::to_string(size) + "×" + std::to_string(size) + " · " + line);
			const float cell = std::min(280.0f / float(size), 290.0f / float(size));
			const float gx = 24 + (300 - cell * float(size)) / 2, gy = 168;
			// the active line
			if (!g.Over()) {
				if (g.RowMode()) {
					c.Fill(L.X(gx), L.Y(gy + cell * float(g.Line())), L.S(cell * float(size)), L.S(cell), kMain, 0.45f);
					c.Fill(L.X(gx), L.Y(gy + cell * float(g.Line())), L.S(cell * float(size)), 1, kEdge);
					c.Fill(L.X(gx), L.Y(gy + cell * float(g.Line() + 1)) - 1, L.S(cell * float(size)), 1, kEdge);
				} else {
					c.Fill(L.X(gx + cell * float(g.Line())), L.Y(gy), L.S(cell), L.S(cell * float(size)), kMain, 0.45f);
					c.Fill(L.X(gx + cell * float(g.Line())), L.Y(gy), 1, L.S(cell * float(size)), kEdge);
					c.Fill(L.X(gx + cell * float(g.Line() + 1)) - 1, L.Y(gy), 1, L.S(cell * float(size)), kEdge);
				}
			}
			const auto  cur = g.Cursor();
			const float fs = size >= 6 ? 16.0f : 18.0f;
			for (int r = 0; r < size; ++r)
				for (int col = 0; col < size; ++col) {
					const float x = gx + cell * float(col), y = gy + cell * float(r);
					const bool  sel = !g.Over() && r == cur.r && col == cur.c;
					if (!g.Over() && (g.RowMode() ? r : col) == g.Line() && !g.Used(r, col)) Draw::Target(c, L, kMiniTarget + r * size + col, x, y, cell, cell);
					if (sel) {
						const bool blink = (tMs / 500) % 2 == 0;
						Draw::Chamfer(c, L, x + 3, y + 3, cell - 6, cell - 6, 7, kMain, blink ? kWhite : kMainLight);
						c.Frame(L.X(x + 3), L.Y(y + 3) + 1, 1, L.S(cell - 8), 1, kWhite);
					}
					const bool        used = g.Used(r, col);
					const std::string t = used ? "[ ]" : CodeGrid::CodeName(g.At(r, col));
					const float       tw = Draw::TextW(c, L, t, fs);
					Draw::Text(c, L, x + (cell - tw) / 2, y + (cell - fs * 1.2f) / 2, t, fs, used ? kUsed : (sel ? kWhite : Rgb{ 217, 207, 238 }));
				}
			Draw::SignalBars(c, L, 314, 482, tMs);

			// ---- the goals ----
			const auto goals = GoalsOf(g, de);
			Draw::Panel(c, L, 338, 132, 274, 358, de ? "SEQUENZEN" : "SEQUENCES",
				std::to_string(goals.size()) + (de ? " ZIELE" : " GOALS"));
			for (std::size_t i = 0; i < goals.size(); ++i) {
				const auto& gi = goals[i];
				std::string st = gi.required ? (de ? "PFLICHT" : "REQUIRED") : "BONUS";
				if (gi.state == GoalInfo::kDone) st = de ? "GESCHAFFT" : "DONE";
				else if (gi.state == GoalInfo::kFailed) st = de ? "VERPASST" : "MISSED";
				Draw::GoalRow(c, L, 348, 168 + float(i) * 64, 254, int(i) + 1, gi, st, !g.Over());
			}

			// ---- the build-up: boxes unfold, the grid comes in row by row, then the sequences ----
			const Build b{ tMs };
			if (!b.Done(kBuildMs)) {
				for (int r = 0; r < size; ++r) Draw::Reveal(c, L, gx, gy + cell * float(r), cell * float(size), cell, b.P(380 + r * 70, 170), false, true);
				for (std::size_t i = 0; i < goals.size(); ++i) Draw::Reveal(c, L, 348, 168 + float(i) * 64, 254, 58, b.P(620 + int(i) * 120, 220), false, true);
				Draw::Reveal(c, L, 338, 132, 276, 360, b.P(230, 300), true);
				Draw::Reveal(c, L, 24, 132, 302, 360, b.P(120, 300), true);
				Draw::Reveal(c, L, 24, 60, 250, 66, b.P(0, 280), false);
				Draw::Reveal(c, L, 288, 60, 326, 66, b.P(100, 300), false);
			}
		}
	}

	class CodeGridGame : public MiniGame
	{
	public:
		std::string Id() const override { return "codegrid"; }
		std::string Name(bool a_de) const override { return a_de ? "Code-Raster" : "Code grid"; }
		int         IntroMs() const override { return kBuildMs; }

		void Start(int a_level, bool a_timeLimit, uint64_t a_seed) override
		{
			m_grid.Generate(CodeGridFor(a_level, a_timeLimit), a_seed);
			m_pickAt = -100000;
		}

		bool Key(int a_key, int a_nowMs) override
		{
			if (m_grid.Over()) return false;
			switch (a_key) {
			case kLeft: if (m_grid.RowMode()) m_grid.Move(-1); return true;
			case kRight: if (m_grid.RowMode()) m_grid.Move(1); return true;
			case kUp: if (!m_grid.RowMode()) m_grid.Move(-1); return true;
			case kDown: if (!m_grid.RowMode()) m_grid.Move(1); return true;
			case kEnter:
				if (m_grid.Pick()) m_pickAt = a_nowMs;
				return true;
			default: return false;
			}
		}

		bool PointAt(int a_id, bool, int) override
		{
			const int i = a_id - kMiniTarget;
			return i >= 0 && m_grid.MoveTo(i / m_grid.Size(), i % m_grid.Size());
		}

		void Elapse(int a_ms) override { m_grid.Elapse(a_ms); }
		bool Over() const override { return m_grid.Over(); }
		bool Won() const override { return m_grid.Won(); }
		void Stop() override { m_grid.Stop(); }
		int  TimeLeftMs() const override { return m_grid.TimeLeftMs(); }
		int  TimeMs() const override { return m_grid.TimeMs(); }
		std::vector<GoalInfo> Goals(bool a_de) const override { return GoalsOf(m_grid, a_de); }
		std::vector<std::string> Buffer() const override
		{
			std::vector<std::string> v;
			for (int c : m_grid.Buffer()) v.push_back(CodeGrid::CodeName(c));
			return v;
		}
		int BufferMax() const override { return m_grid.BufferMax(); }

		Painter Paint(bool a_de, int a_nowMs) const override
		{
			const int ago = a_nowMs - m_pickAt;
			return [g = m_grid, a_de, ago](Canvas& c, const Layout& L, int tMs) { PaintGrid(c, L, tMs, g, a_de, ago); };
		}

		Prompts Keys(bool a_de, const std::string& a_backKey) const override
		{
			return { { m_grid.RowMode() ? "←→" : "↑↓", "Code" }, { "Enter", a_de ? "Übernehmen" : "Take" }, { a_backKey, a_de ? "Trennen" : "Disconnect" } };
		}

		std::vector<int> WinningKeys() const override
		{
			std::vector<int> keys;
			CodeGrid         g = m_grid;
			for (const auto& cell : g.SolutionPath()) {
				for (int i = 0; i < g.Size() && (g.Cursor().r != cell.r || g.Cursor().c != cell.c); ++i) {
					keys.push_back(g.RowMode() ? kRight : kDown);
					g.Move(1);
				}
				keys.push_back(kEnter);
				g.Pick();
				if (g.Over()) break;
			}
			return keys;
		}

	private:
		CodeGrid m_grid;
		int      m_pickAt = -100000;
	};

	std::unique_ptr<MiniGame> MakeMemDumpGame();  // memdump_game.cpp
	std::unique_ptr<MiniGame> MakePipesGame();    // pipes_game.cpp
	std::unique_ptr<MiniGame> MakeDataStreamGame();  // datastream_game.cpp

	std::unique_ptr<MiniGame> MakeMiniGame(Kind a_kind)
	{
		// one game per kind of object
		switch (a_kind) {
		case Kind::kTerminal: return MakeMemDumpGame();
		case Kind::kDoor: return MakePipesGame();
		case Kind::kContainer:
		case Kind::kOther:
		default: return std::make_unique<CodeGridGame>();
		}
	}

	std::unique_ptr<MiniGame> MakeMiniGameById(const std::string& a_id)
	{
		if (a_id == "codegrid") return std::make_unique<CodeGridGame>();
		if (a_id == "memdump") return MakeMemDumpGame();
		if (a_id == "pipes") return MakePipesGame();
		if (a_id == "datastream") return MakeDataStreamGame();
		return nullptr;
	}
}
