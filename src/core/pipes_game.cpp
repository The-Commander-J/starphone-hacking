// The conduit grid as a mini game (doors): Pipes' rules, the goals' meaning and the play area's picture.
#include "core/draw.h"
#include "core/minigame.h"
#include "core/pipes.h"
#include "core/wire.h"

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
				std::to_string(p.Cols()) + "×" + std::to_string(p.Rows()) + (de ? " · KACHELN DREHEN" : " · TURN THE TILES"));
			const int   R = p.Rows(), C = p.Cols();
			const bool  below = p.Sinks().size() > 1;
			const float T = std::min(470.0f / (float(C) + 2.4f), 316.0f / (float(R) + (below ? 1.0f : 0.2f)));
			const float gx = 318 - T * float(C) / 2, gy = 166;
			auto flow = [&](int dist) {  // a pulse that runs from the source
				return 0.5f + 0.5f * std::sin(float(tMs) / 140.0f - float(dist) * 0.9f);
			};
			// how far the energy has come into a tile (0..1): new tiles fill one after the other from the source
			auto filled = [&](int dist) {
				if (dist < 0) return 0.0f;
				if (m.fillFrom < 0 || dist < m.fillFrom) return 1.0f;
				return std::clamp(float(m.turnAgo - (dist - m.fillFrom) * kFlowStep) / float(kFlowStep), 0.0f, 1.0f);
			};
			// the look: every tile a quiet socket board with its four ports on the rim (the used ones lit), a small chip
			// in the middle and a two-wire bus to each used port; where power flows, data packets run away from IN
			const float k = T / 44.0f;
			auto dirv = [](float deg, float& dx, float& dy) {
				const float rad = deg * 0.0174533f;
				dx = std::sin(rad), dy = -std::cos(rad);
			};
			// the side the power comes in by, per tile with power (bit of Pipes::Side)
			auto entry = [&](int r, int col) -> int {
				const int d = power[std::size_t(r * C + col)];
				if (d < 0) return -1;
				if (d == 0 && r == p.Source().r && col == p.Source().c) return p.Source().side;
				const uint8_t t = p.At(r, col);
				static const int kDr[4] = { -1, 0, 1, 0 }, kDc[4] = { 0, 1, 0, -1 };
				for (int s = 0; s < 4; ++s) {
					if (!(t & (1 << s))) continue;
					const int rr = r + kDr[s], cc = col + kDc[s];
					if (rr < 0 || rr >= R || cc < 0 || cc >= C) continue;
					if ((p.At(rr, cc) & (1 << ((s + 2) % 4))) && power[std::size_t(rr * C + cc)] == d - 1) return 1 << s;
				}
				return -1;
			};
			const float flowAt = float(tMs) / 2400.0f;  // the packets: one tile in 2.4 s, two per tile
			for (int r = 0; r < R; ++r)
				for (int col = 0; col < C; ++col) {
					const float x = gx + T * float(col), y = gy + T * float(r);
					const bool  cur = !p.Over() && r == p.CursorR() && col == p.CursorC();
					if (!p.Over()) Draw::Target(c, L, kMiniTarget + r * C + col, x, y, T, T);
					const int   dist = power[std::size_t(r * C + col)];
					const float fill = filled(dist);
					const bool  on = fill > 0;
					Draw::Chamfer(c, L, x + 3 * k, y + 3 * k, T - 6 * k, T - 6 * k, 5 * k, on ? Rgb{ 30, 18, 46 } : kRowFill, kEdgeDim, 0.9f);
					const float cx = x + T / 2, cy = y + T / 2;
					float       turn = 0;
					if (r == m.turnR && col == m.turnC && m.turnAgo >= 0 && m.turnAgo < 160) {
						const float q = float(m.turnAgo) / 160.0f;
						turn = -90.0f * (1.0f - q) * (1.0f - q);
					}
					const uint8_t t = p.At(r, col);
					const float   rim = T / 2 - 3 * k;
					// the ports on the rim
					for (int d = 0; d < 4; ++d) {
						float dx, dy;
						dirv(float(d) * 90.0f + turn, dx, dy);
						const bool  used = t & (1 << d);
						const Rgb   col2 = used ? (on ? kMainLight : kEdge) : kEdgeDim;
						const float px = cx + dx * rim, py = cy + dy * rim, hx = -dy * 5 * k, hy = dx * 5 * k;
						SmoothLine(c, L, px - hx, py - hy, px + hx, py + hy, 3 * k, col2, used ? 1.0f : 0.6f);
					}
					// the bus: dim, and bright as far as the energy has come
					for (int d = 0; d < 4; ++d) {
						if (!(t & (1 << d))) continue;
						float dx, dy;
						dirv(float(d) * 90.0f + turn, dx, dy);
						const float ox = -dy * 1.8f * k, oy = dx * 1.8f * k, ex = cx + dx * T / 2, ey = cy + dy * T / 2;
						for (float sgn : { -1.0f, 1.0f }) {
							SmoothLine(c, L, cx + ox * sgn, cy + oy * sgn, ex + ox * sgn, ey + oy * sgn, 1.0f * k, kEdge, 0.45f);
							if (on) {
								const float fx = cx + dx * T / 2 * fill, fy = cy + dy * T / 2 * fill;
								SmoothLine(c, L, cx + ox * sgn, cy + oy * sgn, fx + ox * sgn, fy + oy * sgn, 1.0f * k, fill < 1 ? kWhite : kMainLight, 0.95f);
							}
						}
					}
					// the chip
					Draw::Chamfer(c, L, cx - 6 * k, cy - 6 * k, 12 * k, 12 * k, 1, on ? kMain : kBg, on ? kMainLight : kEdgeDim, on ? 0.75f : 1.0f);
					if (fill > 0 && fill < 1) c.Fill(L.X(x + 3 * k), L.Y(y + 3 * k), L.S(T - 6 * k), L.S(T - 6 * k), kWhite, 0.10f * (1.0f - fill));
					// the packets: in along the side the power comes from, out along all the others
					const int src = fill >= 1 && turn == 0 ? entry(r, col) : -1;
					if (src > 0) {
						const float ps = 3.2f * k;
						for (int n = int(std::floor((float(dist) - flowAt) / 0.5f)) - 1;; ++n) {
							const float f = flowAt + float(n) * 0.5f;
							if (f < float(dist)) continue;
							if (f >= float(dist) + 1) break;
							const float u = f - float(dist);
							for (int d = 0; d < 4; ++d) {
								if (!(t & (1 << d))) continue;
								const bool in = (1 << d) == src;
								if (in != (u < 0.5f)) continue;
								float dx, dy;
								dirv(float(d) * 90.0f, dx, dy);
								const float a = in ? 1.0f - u / 0.5f : (u - 0.5f) / 0.5f;  // 0 centre .. 1 rim
								const float px = cx + dx * T / 2 * a, py = cy + dy * T / 2 * a;
								c.Fill(L.X(px - ps / 2), L.Y(py - ps / 2), L.S(ps), L.S(ps), kWhite);
							}
						}
					}
					if (cur) {
						Draw::Chamfer(c, L, x + 1, y + 1, T - 2, T - 2, 6 * k, kMain, kWhite, 0.25f);
						// brackets that breathe
						const float o = 3.0f + 2.0f * std::sin(float(tMs) / 140.0f);
						const float kk = 9;
						const int   th = std::max(2, L.S(2.5f));
						auto        corner = [&](float px, float py, float dx, float dy) {
                            c.Fill(L.X(std::min(px, px + dx * kk)), L.Y(py) - (dy < 0 ? th : 0), L.S(kk), th, kWhite);
                            c.Fill(L.X(px) - (dx < 0 ? th : 0), L.Y(std::min(py, py + dy * kk)), th, L.S(kk), kWhite);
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
				const bool  h = std::abs(x1 - x0) > std::abs(y1 - y0);
				const float ox = h ? 0 : 1.8f * k, oy = h ? 1.8f * k : 0;
				for (float sgn : { -1.0f, 1.0f })
					SmoothLine(c, L, x0 + ox * sgn, y0 + oy * sgn, x1 + ox * sgn, y1 + oy * sgn, 1.0f * k, a_on ? kMainLight : kEdge, a_on ? 0.95f : 0.45f);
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

		bool PointAt(int a_id, bool, int) override
		{
			const int i = a_id - kMiniTarget;
			return i >= 0 && m_pipes.MoveTo(i / m_pipes.Cols(), i % m_pipes.Cols());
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
			return { { "↑↓←→", a_de ? "Feld" : "Tile" }, { "Enter", a_de ? "Drehen" : "Turn" }, { a_backKey, a_de ? "Trennen" : "Disconnect" } };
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
