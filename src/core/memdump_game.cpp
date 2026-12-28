// The memory dump as a mini game (terminals): MemDump's rules, the goals' meaning and the play area's picture.
#include "core/draw.h"
#include "core/memdump.h"
#include "core/minigame.h"

#include <algorithm>
#include <cstdio>

namespace Hack
{
	namespace
	{
		constexpr int kBuildMs = 1300;

		std::string ClockText(int a_ms)
		{
			const int s = (std::max(0, a_ms) + 999) / 1000;
			char      buf[16];
			std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
			return buf;
		}

		std::vector<GoalInfo> GoalsOf(const MemDump& d, bool de)
		{
			GoalInfo lock;
			lock.id = "lock";
			lock.label = de ? "PASSWORT FINDEN" : "FIND THE PASSWORD";
			lock.required = true;
			lock.state = d.Won() ? GoalInfo::kDone : (d.Over() ? GoalInfo::kFailed : GoalInfo::kOpen);
			lock.codes = { d.Won() || d.Over() ? d.Password() : std::string(std::size_t(d.WordLen()), '*') };
			lock.matched = d.Won() ? 1 : 0;

			GoalInfo pick;
			pick.id = "digipick";
			pick.label = de ? "DIGIPICK BEHALTEN" : "KEEP THE DIGIPICK";
			const bool lost = d.Wrong() > MemDump::kMaxWrong || (d.Over() && !d.Won());
			pick.state = d.Won() && !lost ? GoalInfo::kDone : (lost ? GoalInfo::kFailed : GoalInfo::kOpen);
			char buf[48];
			std::snprintf(buf, sizeof(buf), de ? "MAX. %d FEHLER" : "MAX %d MISSES", MemDump::kMaxWrong);
			pick.codes = { buf };
			pick.matched = pick.state == GoalInfo::kDone ? 1 : 0;
			return { lock, pick };
		}

		struct Moments
		{
			int enterAgo = -100000;   // ms since the last Enter
			int selAgo = 100000;      // ms since the cursor came to what it shows (typed into the input line)
			int logMark = 0;          // log entries ever written before it (the new ones type in)
			int removed = -1;         // the word a bracket pair removed then
			MemDump::Result result = MemDump::Result::kNone;
		};

		constexpr Rgb kHint{ 92, 214, 140 };       // the letters in the right place
		constexpr Rgb kNoise{ 132, 84, 156 };      // the dump's symbols
		constexpr Rgb kWordInk{ 214, 160, 228 };   // the candidates

		Rgb LogColor(MemDump::LogKind k)
		{
			switch (k) {
			case MemDump::LogKind::kBad: return kAlarm;
			case MemDump::LogKind::kGood: return kMainLight;
			case MemDump::LogKind::kInput: return kWordInk;
			case MemDump::LogKind::kHint: return kHint;
			case MemDump::LogKind::kMiss: return kAlarm;
			default: return Rgb{ 160, 118, 184 };
			}
		}

		void PaintDump(Canvas& c, const Layout& L, int tMs, const MemDump& d, bool de, const Moments& m)
		{
			// ---- the strip: time and attempts ----
			Draw::Chamfer(c, L, 24, 60, 250, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 34, 69, de ? "ZUGRIFFSFENSTER" : "ACCESS WINDOW", 9.5f, 2, kMainLight);
			const std::string clock = d.TimeMs() > 0 ? ClockText(d.TimeLeftMs()) : "--:--";
			const float       cw = Draw::TextW(c, L, clock, 16) + 14;
			c.Frame(L.X(262 - cw), L.Y(65), L.S(cw), L.S(22), 1, kEdge);
			const bool low = d.TimeMs() > 0 && d.TimeLeftMs() < 10000;
			Draw::Text(c, L, 262 - cw + 7, 67, clock, 16, low && (tMs / 400) % 2 ? kAlarm : kInk);
			Draw::Bar(c, L, 34, 94, 228, 5, d.TimeMs() > 0 ? float(d.TimeLeftMs()) / float(d.TimeMs()) : 1.0f, low ? kAlarm : kEdge);
			char addr[64];
			std::snprintf(addr, sizeof(addr), de ? "SPEICHER 0x%04X · SCHICHT 2" : "MEMORY 0x%04X · LAYER 2", d.Address(0));
			Draw::Spaced(c, L, 34, 106, addr, 7, 0.6f, kMicro);

			const bool hit = m.enterAgo >= 0 && m.enterAgo < 450;
			const bool wrongFlash = hit && (m.result == MemDump::Result::kWrong || m.result == MemDump::Result::kLockout);
			Draw::Chamfer(c, L, 288, 60, 324, 64, 10, kPanelFill, wrongFlash && (m.enterAgo / 90) % 2 == 0 ? kAlarm : kMain, 0.7f);
			Draw::Spaced(c, L, 298, 69, de ? "VERSUCHE" : "ATTEMPTS", 9.5f, 2, kMainLight);
			const std::string left = std::to_string(d.AttemptsLeft()) + " / " + std::to_string(d.AttemptsMax()) + (de ? " ÜBRIG" : " LEFT");
			Draw::Spaced(c, L, 600 - Draw::SpacedWidth(c, L, left, 7, 0.6f), 70, left, 7, 0.6f, d.AttemptsLeft() == 1 ? kAlarm : kMicro);
			for (int i = 0; i < d.AttemptsMax(); ++i) {
				const float x = 298 + float(i) * 50;
				const bool  full = i < d.AttemptsLeft();
				const bool  justLost = wrongFlash && i == d.AttemptsLeft();
				const bool  refilled = hit && m.result == MemDump::Result::kRefilled;
				Rgb         fill = full ? kMain : kPanelFill;
				if (justLost) fill = (m.enterAgo / 90) % 2 == 0 ? kAlarm : kPanelFill;
				Draw::Chamfer(c, L, x, 86, 42, 26, 7, fill, full ? (refilled ? kWhite : kEdge) : kEdgeDim);
				if (full) c.Fill(L.X(x + 6), L.Y(97), L.S(30), L.S(4), refilled ? kWhite : kMainLight, 0.8f);
			}
			// the last results as small tags
			float gx = 298 + float(d.AttemptsMax()) * 50 + 4;
			for (std::size_t i = d.Guesses().size() > 3 ? d.Guesses().size() - 3 : 0; i < d.Guesses().size(); ++i) {
				const float tw = Draw::TextW(c, L, d.Guesses()[i], 10) + 10;
				if (gx + tw > 604) break;
				c.Frame(L.X(gx), L.Y(90), L.S(tw), L.S(18), 1, d.Guesses()[i][0] == '0' ? Rgb{ 120, 40, 70 } : Rgb{ 50, 110, 76 });
				const bool none = d.Guesses()[i][0] == '0';
				Draw::Text(c, L, gx + 5, 92, d.Guesses()[i], 10, none ? kAlarm : kHint);
				gx += tw + 4;
			}

			// ---- the dump ----
			const auto sel = d.Selection();
			Draw::Panel(c, L, 24, 132, 410, 358, de ? "SPEICHER-DUMP" : "MEMORY DUMP",
				std::to_string(d.Words().size()) + (de ? " KANDIDATEN · " : " CANDIDATES · ") + std::to_string(d.WordLen()) + (de ? " ZEICHEN" : " CHARS"));
			const float rowH = 19.0f, cell = 10.5f, top = 166;
			const float colX[2] = { 32, 230 };
			const float charsX = 50;  // after the address
			const bool  blink = (tMs / 500) % 2 == 0;
			for (int line = 0; line < MemDump::kLines; ++line) {
				const int   col = line / MemDump::kRows, row = line % MemDump::kRows;
				const float y = top + float(row) * rowH;
				const float x0 = colX[col];
				const bool  curLine = !d.Over() && line == sel.line;
				if (curLine) c.Fill(L.X(x0 - 2), L.Y(y), L.S(196), L.S(rowH - 1), kMain, 0.16f);
				char a[16];
				std::snprintf(a, sizeof(a), "0x%04X", d.Address(line));
				Draw::Text(c, L, x0, y + 4, a, 8.5f, curLine ? kMainLight : kMicro);
				// the selection
				if (curLine) {
					const float sx = x0 + charsX + cell * float(sel.x0) - 1, sw = cell * float(sel.x1 - sel.x0 + 1) + 2;
					if (sel.word >= 0 || sel.bracket) Draw::Chamfer(c, L, sx, y, sw, rowH - 1, 4, kMain, blink ? kWhite : kMainLight);
					else c.Fill(L.X(sx), L.Y(y), L.S(sw), L.S(rowH - 1), kMain);
				}
				for (int x = 0; x < MemDump::kWidth; ++x) {
					char        ch = d.At(line, x);
					if (!d.Over()) Draw::Target(c, L, kMiniTarget + line * MemDump::kWidth + x, x0 + charsX + cell * float(x), y, cell, rowH);
					const int   w = d.WordAt(line, x);
					const bool  inSel = curLine && x >= sel.x0 && x <= sel.x1;
					Rgb         col2 = kNoise;
					float       alpha = 1.0f;
					if (w >= 0) col2 = d.Words()[std::size_t(w)].tried ? kUsed : kWordInk;
					else if (d.BracketUsed(line, x)) col2 = kUsed;
					if (ch == '.') col2 = kUsed, alpha = 0.8f;
					// a removed word dissolves
					if (m.removed >= 0 && m.enterAgo < 520) {
						const auto& rw = d.Words()[std::size_t(m.removed)];
						if (line == rw.line && x >= rw.x && x < rw.x + int(rw.text.size())) {
							const int step = m.enterAgo / 60 + x * 7;
							const bool still = m.enterAgo < 520 - (x - rw.x) * 40;
							if (still) {
								static const char kScramble[] = "#%&@$*?!/\\";
								ch = (m.enterAgo < 80) ? rw.text[std::size_t(x - rw.x)] : kScramble[std::size_t(step) % (sizeof(kScramble) - 1)];
								col2 = kAlarm;
							}
						}
					}
					if (inSel) col2 = kWhite;
					const std::string t(1, ch);
					const float       tw = Draw::TextW(c, L, t, 12.5f);
					Draw::Text(c, L, x0 + charsX + cell * float(x) + (cell - tw) / 2, y + 2, t, 12.5f, col2, alpha);
				}
			}
			// the divider between the columns
			for (float yy = top; yy < top + rowH * MemDump::kRows; yy += 6) c.Fill(L.X(226), L.Y(yy), 1, L.S(3), kEdgeDim);
			Draw::SignalBars(c, L, 424, 482, tMs);

			// ---- the log ----
			Draw::Panel(c, L, 444, 132, 168, 358, de ? "PROTOKOLL" : "LOG", "");
			const float lh = 16, bottom = 462;
			// the input line with a block cursor
			std::string typed = d.Over() ? std::string() : d.SelectedText();
			typed = typed.substr(0, std::min(typed.size(), std::size_t(std::max(0, m.selAgo) / 45 + 1)));  // typed in
			const std::string in = "> " + typed;
			const float       iw = Draw::TextW(c, L, in, 10.5f);
			Draw::Text(c, L, 452, bottom, c.Fit(in, L.F(10.5f), L.S(140)), 10.5f, kWordInk);
			if (blink && !d.Over()) c.Fill(L.X(452 + std::min(iw, 140.0f) + 3), L.Y(bottom + 1), L.S(6), L.S(12), kMainLight);
			c.Fill(L.X(452), L.Y(bottom - 6), L.S(152), 1, kEdgeDim);
			const auto& log = d.Log();
			const int   maxLines = 17;
			const int   first = std::max(0, int(log.size()) - maxLines);
			float       y = bottom - 10 - lh * float(int(log.size()) - first);
			for (int i = first; i < int(log.size()); ++i) {
				std::string t = log[std::size_t(i)].text;
				// new lines type in, one after the other
				const int total = d.LogTotal() - int(log.size()) + i;
				if (total >= m.logMark && m.enterAgo >= 0) {
					const int age = m.enterAgo - (total - m.logMark) * 140;
					if (age < 0) t.clear();
					else t = t.substr(0, std::min(t.size(), std::size_t(age / 14 + 1)));
				}
				Draw::Text(c, L, 452, y, c.Fit(t, L.F(10.5f), L.S(152)), 10.5f, LogColor(log[std::size_t(i)].kind));
				y += lh;
			}

			// ---- the build-up: boxes unfold, the dump comes in line by line, then the log ----
			const Build b{ tMs };
			if (!b.Done(kBuildMs)) {
				for (int row = 0; row < MemDump::kRows; ++row)
					for (int col = 0; col < 2; ++col)
						Draw::Reveal(c, L, colX[col] - 2, top + float(row) * rowH, 196, rowH, b.P(420 + row * 38 + col * 70, 180), false, true);
				Draw::Reveal(c, L, 446, 168, 164, 320, b.P(1000, 240), true, true);
				Draw::Reveal(c, L, 444, 132, 170, 360, b.P(260, 300), true);
				Draw::Reveal(c, L, 24, 132, 412, 360, b.P(120, 300), true);
				Draw::Reveal(c, L, 24, 60, 250, 66, b.P(0, 280), false);
				Draw::Reveal(c, L, 288, 60, 326, 66, b.P(100, 300), false);
			}
		}
	}

	class MemDumpGame : public MiniGame
	{
	public:
		std::string Id() const override { return "memdump"; }
		std::string Name(bool a_de) const override { return a_de ? "Speicher-Dump" : "Memory dump"; }
		int         IntroMs() const override { return kBuildMs; }
		void        SetLanguage(bool a_de) override { m_de = a_de; }

		void Start(int a_level, bool a_timeLimit, uint64_t a_seed) override
		{
			m_dump.Generate(MemDumpFor(a_level, a_timeLimit), a_seed, m_de);
			m_enterAt = -100000;
			m_logMark = m_dump.LogTotal();
		}

		bool Key(int a_key, int a_nowMs) override
		{
			if (m_dump.Over()) return false;
			switch (a_key) {
			case kLeft: m_dump.MoveH(-1); m_selAt = a_nowMs; return true;
			case kRight: m_dump.MoveH(1); m_selAt = a_nowMs; return true;
			case kUp: m_dump.MoveV(-1); m_selAt = a_nowMs; return true;
			case kDown: m_dump.MoveV(1); m_selAt = a_nowMs; return true;
			case kEnter:
				m_logMark = m_dump.LogTotal();
				m_result = m_dump.Enter();
				m_enterAt = a_nowMs;
				return true;
			default: return false;
			}
		}

		bool PointAt(int a_id, bool, int a_nowMs) override
		{
			const int  i = a_id - kMiniTarget;
			const auto was = m_dump.Selection();
			if (i < 0 || !m_dump.MoveTo(i / MemDump::kWidth, i % MemDump::kWidth)) return false;
			const auto now = m_dump.Selection();
			if (now.line != was.line || now.x0 != was.x0) m_selAt = a_nowMs;  // the input line types it in
			return true;
		}

		void Elapse(int a_ms) override { m_dump.Elapse(a_ms); }
		bool Over() const override { return m_dump.Over(); }
		bool Won() const override { return m_dump.Won(); }
		void Stop() override { m_dump.Stop(); }
		int  TimeLeftMs() const override { return m_dump.TimeLeftMs(); }
		int  TimeMs() const override { return m_dump.TimeMs(); }
		std::vector<GoalInfo>    Goals(bool a_de) const override { return GoalsOf(m_dump, a_de); }
		std::vector<std::string> Buffer() const override { return m_dump.Guesses(); }
		int                      BufferMax() const override { return std::max<int>(m_dump.AttemptsMax(), int(m_dump.Guesses().size())); }
		std::string              BufferLabel(bool a_de) const override { return a_de ? "EINGABEN" : "ENTRIES"; }
		std::string              Summary(bool a_de) const override
		{
			char buf[96];
			std::snprintf(buf, sizeof(buf), a_de ? "%d EINGABEN · %d FEHLER · PASSWORT %s" : "%d ENTRIES · %d MISSES · PASSWORD %s",
				int(m_dump.Guesses().size()), m_dump.Wrong(), m_dump.Password().c_str());
			return buf;
		}
		std::string Feedback() const override
		{
			switch (m_result) {
			case MemDump::Result::kWrong: return "wrong";
			case MemDump::Result::kDudRemoved:
			case MemDump::Result::kRefilled: return "bonus";
			default: return "";
			}
		}

		Painter Paint(bool a_de, int a_nowMs) const override
		{
			Moments m;
			m.enterAgo = a_nowMs - m_enterAt;
			m.selAgo = a_nowMs - m_selAt;
			m.logMark = m_logMark;
			m.result = m_result;
			m.removed = m_dump.LastRemoved();
			return [d = m_dump, a_de, m](Canvas& c, const Layout& L, int tMs) { PaintDump(c, L, tMs, d, a_de, m); };
		}

		Prompts Keys(bool a_de, const std::string& a_backKey) const override
		{
			return { { "↑↓←→", a_de ? "Wählen" : "Select" }, { "Enter", a_de ? "Eingeben" : "Enter" }, { a_backKey, a_de ? "Trennen" : "Disconnect" } };
		}

		std::vector<int> WinningKeys() const override
		{
			std::vector<int> keys;
			MemDump          d = m_dump;
			const auto&      pw = d.Words()[std::size_t(d.PasswordIndex())];
			const int        row = pw.line % MemDump::kRows;
			while (d.CursorLine() % MemDump::kRows != row) {
				keys.push_back(kDown);
				d.MoveV(1);
			}
			for (int i = 0; i < 64 && d.Selection().word != d.PasswordIndex(); ++i) {
				keys.push_back(kRight);
				d.MoveH(1);
			}
			keys.push_back(kEnter);
			return keys;
		}

		const MemDump& Dump() const { return m_dump; }

	private:
		MemDump         m_dump;
		bool            m_de = true;
		int             m_enterAt = -100000;
		int             m_selAt = -100000;
		int             m_logMark = 0;
		MemDump::Result m_result = MemDump::Result::kNone;
	};

	std::unique_ptr<MiniGame> MakeMemDumpGame() { return std::make_unique<MemDumpGame>(); }
}
