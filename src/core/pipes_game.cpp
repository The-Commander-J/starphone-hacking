// The conduit grid as a mini game (doors): Pipes' rules, the goals' meaning and the play area's picture.
#include "core/draw.h"
#include "core/minigame.h"
#include "core/pipes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Hack
{
	namespace
	{
		constexpr int kBuildMs = 1150;

		std::string ClockText(int a_ms)
		{
			const int s = (std::max(0, a_ms) + 999) / 1000;
			char      buf[16];
			std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
			return buf;
		}

		std::vector<GoalInfo> GoalsOf(const Pipes& p, bool de)
		{
			GoalInfo lock;
			lock.id = "lock";
			lock.label = de ? "STROMKREIS SCHLIESSEN" : "CLOSE THE CIRCUIT";
			lock.required = true;
			lock.state = p.Won() ? GoalInfo::kDone : (p.Over() ? GoalInfo::kFailed : GoalInfo::kOpen);
			const auto pw = p.Power();
			for (std::size_t i = 0; i < p.Sinks().size(); ++i) {
				char buf[24];
				std::snprintf(buf, sizeof(buf), de ? "KNOTEN %d" : "NODE %d", int(i) + 1);
				lock.codes.push_back(buf);
				if (p.SinkPowered(i, pw)) ++lock.matched;
			}
			GoalInfo pick;
			pick.id = "digipick";
			pick.label = de ? "DIGIPICK BEHALTEN" : "KEEP THE DIGIPICK";
			const bool lost = p.Turns() > p.Par() || (p.Over() && !p.Won());
			pick.state = p.Won() && !lost ? GoalInfo::kDone : (lost ? GoalInfo::kFailed : GoalInfo::kOpen);
			char buf[48];
			std::snprintf(buf, sizeof(buf), de ? "MAX. %d DREHUNGEN" : "MAX %d TURNS", p.Par());
			pick.codes = { buf };
			pick.matched = pick.state == GoalInfo::kDone ? 1 : 0;
			return { lock, pick };
		}

		Rgb Mix(Rgb a, Rgb b, float t)
		{
			t = std::clamp(t, 0.0f, 1.0f);
			return { uint8_t(float(a.r) + (float(b.r) - float(a.r)) * t), uint8_t(float(a.g) + (float(b.g) - float(a.g)) * t),
				uint8_t(float(a.b) + (float(b.b) - float(a.b)) * t) };
		}

		// a thick line from the centre outwards at an angle (0 = up, clockwise, degrees)
		void Arm(Canvas& c, const Layout& L, float cx, float cy, float deg, float len, float thick, Rgb col, float alpha = 1.0f)
		{
			const float rad = deg * 0.0174533f;
			const float dx = std::sin(rad), dy = -std::cos(rad);
			const int   t = std::max(1, L.S(thick));
			const int   n = std::max(1, L.S(len));
			for (int i = 0; i <= n; ++i) {
				const float d = float(i) / L.s;
				c.Fill(L.X(cx + dx * d) - t / 2, L.Y(cy + dy * d) - t / 2, t, t, col, alpha);
			}
		}

		struct Moments
		{
			int turnAgo = -100000;
			int turnR = -1, turnC = -1;
			int fillFrom = -1;  // the first step from the source that got power with the last turn (it flows in), -1 none
		};
		constexpr int kFlowStep = 70;  // ms the energy takes per tile

		void PaintPipes(Canvas& c, const Layout& L, int tMs, const Pipes& p, bool de, const Moments& m)
		{
			const Build b{ tMs };
			const auto  power = p.Power();
			int         lit = 0;
			for (std::size_t i = 0; i < p.Sinks().size(); ++i)
				if (p.SinkPowered(i, power)) ++lit;

			// ---- the strip: time and circuit ----
			Draw::Chamfer(c, L, 24, 60, 250, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 34, 69, de ? "ZUGRIFFSFENSTER" : "ACCESS WINDOW", 9.5f, 2, kMainLight);
			const std::string clock = p.TimeMs() > 0 ? ClockText(p.TimeLeftMs()) : "--:--";
			const float       cw = Draw::TextW(c, L, clock, 16) + 14;
			c.Frame(L.X(262 - cw), L.Y(65), L.S(cw), L.S(22), 1, kEdge);
			const bool low = p.TimeMs() > 0 && p.TimeLeftMs() < 10000;
			Draw::Text(c, L, 262 - cw + 7, 67, clock, 16, low && (tMs / 400) % 2 ? kAlarm : kInk);
			Draw::Bar(c, L, 34, 94, 228, 5, p.TimeMs() > 0 ? float(p.TimeLeftMs()) / float(p.TimeMs()) : 1.0f, low ? kAlarm : kEdge);
			Draw::Spaced(c, L, 34, 106, de ? "SCHLOSSKREIS · SCHICHT 3" : "LOCK CIRCUIT · LAYER 3", 7, 0.6f, kMicro);

			Draw::Chamfer(c, L, 288, 60, 324, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 298, 69, de ? "STROMKREIS" : "CIRCUIT", 9.5f, 2, kMainLight);
			const std::string act = std::to_string(lit) + " / " + std::to_string(p.Sinks().size()) + (de ? " KNOTEN AKTIV" : " NODES LIVE");
			Draw::Spaced(c, L, 600 - Draw::SpacedWidth(c, L, act, 7, 0.6f), 70, act, 7, 0.6f, kMicro);
			char turns[48];
			std::snprintf(turns, sizeof(turns), de ? "DREHUNGEN %02d" : "TURNS %02d", p.Turns());
			Draw::Text(c, L, 298, 86, turns, 13, p.Turns() > p.Par() ? kAlarm : kInk);
			std::snprintf(turns, sizeof(turns), de ? "BONUS BIS %d" : "BONUS UP TO %d", p.Par());
			Draw::Spaced(c, L, 600 - Draw::SpacedWidth(c, L, turns, 7, 0.6f), 90, turns, 7, 0.6f, kMicro);
			Draw::Bar(c, L, 298, 108, 302, 4, std::min(1.0f, float(p.Turns()) / float(std::max(1, p.Par()))), p.Turns() > p.Par() ? kAlarm : kEdge);

			// ---- the grid ----
			Draw::Panel(c, L, 24, 132, 588, 358, de ? "LEITUNGSNETZ" : "CONDUIT GRID",
				std::to_string(p.Cols()) + "×" + std::to_string(p.Rows()) + (de ? " · DREHEN MIT ENTER" : " · ENTER TURNS"));
			const int   R = p.Rows(), C = p.Cols();
			const bool  below = p.Sinks().size() > 1;
			const float T = std::min(470.0f / (float(C) + 2.4f), 316.0f / (float(R) + (below ? 1.0f : 0.2f)));
			const float gx = 318 - T * float(C) / 2, gy = 166;
			const float casing = T * 0.34f, core = T * 0.12f;
			auto flow = [&](int dist) {  // a pulse that runs from the source
				return 0.5f + 0.5f * std::sin(float(tMs) / 140.0f - float(dist) * 0.9f);
			};
			// how far the energy has come into a tile (0..1): new tiles fill one after the other from the source
			auto filled = [&](int dist) {
				if (dist < 0) return 0.0f;
				if (m.fillFrom < 0 || dist < m.fillFrom) return 1.0f;
				return std::clamp(float(m.turnAgo - (dist - m.fillFrom) * kFlowStep) / float(kFlowStep), 0.0f, 1.0f);
			};
			const Rgb kOffCase{ 52, 38, 68 }, kOffCore{ 96, 82, 118 };
			for (int r = 0; r < R; ++r)
				for (int col = 0; col < C; ++col) {
					const float x = gx + T * float(col), y = gy + T * float(r);
					const bool  cur = !p.Over() && r == p.CursorR() && col == p.CursorC();
					const int   dist = power[std::size_t(r * C + col)];
					const float fill = filled(dist);
					Draw::Chamfer(c, L, x + 2, y + 2, T - 4, T - 4, 6, cur ? kMain : (fill >= 1 ? Rgb{ 34, 20, 50 } : kRowFill), cur ? kWhite : kEdgeDim,
						cur ? 0.4f : 1.0f);
					const Rgb offCase = cur ? Rgb{ 96, 72, 120 } : kOffCase, offCore = cur ? Rgb{ 228, 218, 240 } : kOffCore;
					c.Fill(L.X(x + 6), L.Y(y + T - 8), L.S(2), L.S(2), kEdgeDim);
					const float cx = x + T / 2, cy = y + T / 2;
					float       turn = 0;
					if (r == m.turnR && col == m.turnC && m.turnAgo >= 0 && m.turnAgo < 160) {
						const float k = float(m.turnAgo) / 160.0f;
						turn = -90.0f * (1.0f - k) * (1.0f - k);
					}
					const uint8_t t = p.At(r, col);
					const Rgb     onCore = Mix(kMainLight, kWhite, flow(std::max(0, dist)));
					const float   arm = T / 2 - 1;
					// the pipe without power, then the energy over it (a glow under the lit path)
					for (int pass = 0; pass < 2; ++pass)
						for (int d = 0; d < 4; ++d)
							if (t & (1 << d)) Arm(c, L, cx, cy, float(d) * 90.0f + turn, arm, pass ? core : casing, pass ? offCore : offCase);
					c.Fill(L.X(cx - casing / 2), L.Y(cy - casing / 2), L.S(casing), L.S(casing), offCase);
					if (fill > 0) {
						const float len = arm * fill;
						for (int pass = 0; pass < 3; ++pass)
							for (int d = 0; d < 4; ++d) {
								if (!(t & (1 << d))) continue;
								const float deg = float(d) * 90.0f + turn;
								if (pass == 0) Arm(c, L, cx, cy, deg, len, casing * 1.7f, kMain, 0.22f);
								else if (pass == 1) Arm(c, L, cx, cy, deg, len, casing, kMain);
								else Arm(c, L, cx, cy, deg, len, core, fill < 1 ? kWhite : onCore);
							}
						c.Fill(L.X(cx - casing / 2), L.Y(cy - casing / 2), L.S(casing), L.S(casing), kMain);
						c.Fill(L.X(cx - core), L.Y(cy - core), L.S(core * 2), L.S(core * 2), fill < 1 ? kWhite : onCore);
						if (fill < 1) c.Fill(L.X(x + 2), L.Y(y + 2), L.S(T - 4), L.S(T - 4), kWhite, 0.12f * (1.0f - fill));
					} else c.Fill(L.X(cx - core), L.Y(cy - core), L.S(core * 2), L.S(core * 2), offCore);
					if (cur) {
						// the chosen tile: a bright frame and brackets that breathe
						const float o = 3.0f + 2.0f * std::sin(float(tMs) / 140.0f);
						const float k = 9;
						const int   th = std::max(2, L.S(2.5f));
						auto        corner = [&](float px, float py, float dx, float dy) {
                            c.Fill(L.X(std::min(px, px + dx * k)), L.Y(py) - (dy < 0 ? th : 0), L.S(k), th, kWhite);
                            c.Fill(L.X(px) - (dx < 0 ? th : 0), L.Y(std::min(py, py + dy * k)), th, L.S(k), kWhite);
						};
						corner(x - o, y - o, 1, 1);
						corner(x + T + o, y - o, -1, 1);
						corner(x - o, y + T + o, 1, -1);
						corner(x + T + o, y + T + o, -1, -1);
					}
				}

			// ---- the source and the nodes ----
			auto node = [&](float x, float y, bool a_on, const std::string& a_text, bool a_source) {
				const float s = T * 0.62f;
				const Rgb   fill = a_on ? (a_source ? kMain : Mix(kMain, kMainLight, flow(6) * 0.5f)) : Rgb{ 40, 16, 34 };
				Draw::Chamfer(c, L, x - s / 2, y - s / 2, s, s, 5, fill, a_on ? kWhite : Rgb{ 150, 50, 100 });
				const float tw = Draw::TextW(c, L, a_text, 9);
				Draw::Text(c, L, x - tw / 2, y - 6, a_text, 9, a_on ? kWhite : kAlarm);
			};
			auto stub = [&](float x0, float y0, float x1, float y1, bool a_on) {
				const float deg = std::abs(x1 - x0) > std::abs(y1 - y0) ? (x1 > x0 ? 90.0f : 270.0f) : (y1 > y0 ? 180.0f : 0.0f);
				const float len = std::abs(x1 - x0) + std::abs(y1 - y0);
				Arm(c, L, x0, y0, deg, len, casing, a_on ? kMain : Rgb{ 52, 38, 68 });
				Arm(c, L, x0, y0, deg, len, core, a_on ? kMainLight : Rgb{ 96, 82, 118 });
			};
			const float sy = gy + T * (float(p.Source().r) + 0.5f);
			stub(gx - T * 0.55f, sy, gx, sy, true);
			node(gx - T * 0.75f, sy, true, "IN", true);
			for (std::size_t i = 0; i < p.Sinks().size(); ++i) {
				const auto& s = p.Sinks()[i];
				const bool  on = p.SinkPowered(i, power) && filled(power[std::size_t(s.r * C + s.c)]) >= 1.0f;
				char        n[16];
				std::snprintf(n, sizeof(n), "K%d", int(i) + 1);
				if (s.side == Pipes::kE) {
					const float y = gy + T * (float(s.r) + 0.5f), x = gx + T * float(C);
					stub(x, y, x + T * 0.55f, y, on);
					node(x + T * 0.75f, y, on, n, false);
				} else {
					const float x = gx + T * (float(s.c) + 0.5f), y = gy + T * float(R);
					stub(x, y, x, y + T * 0.3f, on);
					node(x, y + T * 0.55f, on, n, false);
				}
			}

			// ---- the build-up: boxes unfold, the tiles come in as a wave ----
			if (!b.Done(kBuildMs)) {
				for (int r = 0; r < R; ++r)
					for (int col = 0; col < C; ++col)
						Draw::Reveal(c, L, gx + T * float(col), gy + T * float(r), T, T, b.P(380 + (r + col) * 45, 160), true, true);
				const float nodesP = b.P(380 + (R + C) * 45, 200);
				Draw::Reveal(c, L, 26, gy, gx - 28, T * float(R), nodesP, false, true);
				Draw::Reveal(c, L, gx + T * float(C), gy, 610 - gx - T * float(C), T * float(R), nodesP, false, true);
				if (below) Draw::Reveal(c, L, gx, gy + T * float(R), T * float(C), 486 - gy - T * float(R), nodesP, true, true);
				Draw::Reveal(c, L, 24, 132, 588, 360, b.P(120, 320), true);
				Draw::Reveal(c, L, 24, 60, 250, 66, b.P(0, 280), false);
				Draw::Reveal(c, L, 288, 60, 326, 66, b.P(100, 300), false);
			}
		}
	}

	class PipesGame : public MiniGame
	{
	public:
		std::string Id() const override { return "pipes"; }
		std::string Name(bool a_de) const override { return a_de ? "Leitungsnetz" : "Conduit grid"; }
		int         IntroMs() const override { return kBuildMs; }

		void Start(int a_level, bool a_timeLimit, uint64_t a_seed) override
		{
			m_pipes.Generate(PipesFor(a_level, a_timeLimit), a_seed);
			m_turnAt = -100000;
			m_fillFrom = -1;
		}

		bool Key(int a_key, int a_nowMs) override
		{
			if (m_pipes.Over()) return false;
			switch (a_key) {
			case kLeft: m_pipes.Move(0, -1); return true;
			case kRight: m_pipes.Move(0, 1); return true;
			case kUp: m_pipes.Move(-1, 0); return true;
			case kDown: m_pipes.Move(1, 0); return true;
			case kEnter: {
				const int  before = Lit();
				const auto was = m_pipes.Power();
				m_turnR = m_pipes.CursorR(), m_turnC = m_pipes.CursorC();
				m_pipes.Turn();
				m_turnAt = a_nowMs;
				m_feedback = Lit() > before ? "bonus" : "";
				// the energy flows into the tiles that got power now
				const auto now = m_pipes.Power();
				m_fillFrom = -1;
				for (std::size_t i = 0; i < now.size(); ++i)
					if (now[i] >= 0 && was[i] < 0 && (m_fillFrom < 0 || now[i] < m_fillFrom)) m_fillFrom = now[i];
				return true;
			}
			default: return false;
			}
		}

		void Elapse(int a_ms) override { m_pipes.Elapse(a_ms); }
		bool Over() const override { return m_pipes.Over(); }
		bool Won() const override { return m_pipes.Won(); }
		void Stop() override { m_pipes.Stop(); }
		int  TimeLeftMs() const override { return m_pipes.TimeLeftMs(); }
		int  TimeMs() const override { return m_pipes.TimeMs(); }
		std::vector<GoalInfo>    Goals(bool a_de) const override { return GoalsOf(m_pipes, a_de); }
		std::vector<std::string> Buffer() const override { return {}; }
		int                      BufferMax() const override { return 0; }
		std::string              Summary(bool a_de) const override
		{
			char buf[96];
			std::snprintf(buf, sizeof(buf), a_de ? "%d DREHUNGEN · BONUS BIS %d" : "%d TURNS · BONUS UP TO %d", m_pipes.Turns(), m_pipes.Par());
			return buf;
		}
		std::string Feedback() const override { return m_feedback; }

		Painter Paint(bool a_de, int a_nowMs) const override
		{
			Moments m;
			m.turnAgo = a_nowMs - m_turnAt;
			m.turnR = m_turnR, m.turnC = m_turnC;
			m.fillFrom = m_fillFrom;
			return [p = m_pipes, a_de, m](Canvas& c, const Layout& L, int tMs) { PaintPipes(c, L, tMs, p, a_de, m); };
		}

		Prompts Keys(bool a_de, const std::string& a_backKey) const override
		{
			return { { "← → ↑ ↓", a_de ? "Feld" : "Tile" }, { "Enter", a_de ? "Drehen" : "Turn" }, { a_backKey, a_de ? "Trennen" : "Disconnect" } };
		}

		std::vector<int> WinningKeys() const override
		{
			std::vector<int> keys;
			Pipes            g = m_pipes;
			const auto       turns = g.SolutionTurns();
			for (int r = 0; r < g.Rows() && !g.Over(); ++r)
				for (int c = 0; c < g.Cols() && !g.Over(); ++c) {
					const int k = turns[std::size_t(r * g.Cols() + c)];
					if (!k) continue;
					while (g.CursorR() != r) {
						keys.push_back(kDown);
						g.Move(1, 0);
					}
					while (g.CursorC() != c) {
						keys.push_back(kRight);
						g.Move(0, 1);
					}
					for (int i = 0; i < k && !g.Over(); ++i) {
						keys.push_back(kEnter);
						g.Turn();
					}
				}
			return keys;
		}

	private:
		int Lit() const
		{
			const auto pw = m_pipes.Power();
			int        n = 0;
			for (std::size_t i = 0; i < m_pipes.Sinks().size(); ++i)
				if (m_pipes.SinkPowered(i, pw)) ++n;
			return n;
		}

		Pipes       m_pipes;
		int         m_turnAt = -100000;
		int         m_turnR = -1, m_turnC = -1;
		int         m_fillFrom = -1;
		std::string m_feedback;
	};

	std::unique_ptr<MiniGame> MakePipesGame() { return std::make_unique<PipesGame>(); }
}
