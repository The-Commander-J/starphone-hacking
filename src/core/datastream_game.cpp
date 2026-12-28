// The data stream as a mini game (the manual way, without a digipick): DataStream's rules, the goals' meaning and the
// play area's picture for both stages and the change between them.
#include "core/datastream.h"
#include "core/draw.h"
#include "core/minigame.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace Hack
{
	namespace
	{
		constexpr int kBuildMs = 1200;
		constexpr int kNoteStep = 110;  // ms between two lines of a test run

		const Rgb kKw{ 214, 132, 230 }, kName{ 196, 186, 222 }, kConst{ 110, 200, 205 }, kSym{ 150, 126, 180 }, kCom{ 110, 98, 136 };
		const Rgb kOk{ 92, 214, 140 }, kWarn{ 243, 198, 62 }, kBad{ 255, 95, 120 }, kIceRed{ 255, 70, 100 };

		std::string ClockText(int a_ms)
		{
			const int s = (std::max(0, a_ms) + 999) / 1000;
			char      buf[16];
			std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
			return buf;
		}

		float Lerp(float a, float b, float t) { return a + (b - a) * t; }
		float Ease(float t)
		{
			t = std::clamp(t, 0.0f, 1.0f);
			return t < 0.5f ? 2 * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) / 2;
		}
		float Part(int a_age, int a_from, int a_dur) { return std::clamp(float(a_age - a_from) / float(std::max(1, a_dur)), 0.0f, 1.0f); }

		Rgb NoteCol(int k) { return k == DataStream::kGood ? kOk : k == DataStream::kWarn ? kWarn : k == DataStream::kBad ? kBad : kDim; }

		bool WordCh(char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || (ch & 0x80); }

		// draws code with its colours; returns where it ends
		float Code(Canvas& c, const Layout& L, float x, float y, float maxX, const std::string& s, float fs, float alpha = 1, const Rgb* a_tint = nullptr)
		{
			const float sp = fs * 0.34f;
			if (s.rfind("//", 0) == 0) {
				Draw::Text(c, L, x, y, c.Fit(s, L.F(fs), L.S(maxX - x)), fs, a_tint ? *a_tint : kCom, alpha);
				return x + Draw::TextW(c, L, s, fs);
			}
			std::size_t i = 0;
			float       cx = x;
			while (i < s.size()) {
				if (s[i] == ' ') {
					cx += sp;
					++i;
					continue;
				}
				std::size_t j = i + 1;
				Rgb         col = kSym;
				if (WordCh(s[i])) {
					while (j < s.size() && WordCh(s[j])) ++j;
					const std::string w = s.substr(i, j - i);
					bool              caps = true;
					for (char ch : w)
						if (std::islower(static_cast<unsigned char>(ch))) caps = false;
					col = (w == "if" || w == "for" || w == "in" || w == "let" || w == "ret") ? kKw : (caps ? kConst : kName);
				} else if (j < s.size() && s[j] == '=' && (s[i] == '!' || s[i] == '=' || s[i] == '<' || s[i] == '>')) ++j;
				const std::string t = s.substr(i, j - i);
				const float       tw = Draw::TextW(c, L, t, fs);
				if (cx + tw > maxX) break;
				Draw::Text(c, L, cx, y, t, fs, a_tint ? *a_tint : col, alpha);
				cx += tw;
				i = j;
			}
			return cx;
		}

		// code that is still being decrypted: letters not yet clear are random signs
		void Scrambled(Canvas& c, const Layout& L, float x, float y, float maxX, const std::string& s, float fs, float a_clear, int a_tMs, int a_salt)
		{
			std::string out;
			for (std::size_t i = 0; i < s.size(); ++i) {
				const char     ch = s[i];
				const uint32_t h = uint32_t(i * 2654435761u) ^ uint32_t(a_salt * 40503);
				if (ch == ' ' || (ch & 0x80) || float(h % 1000) / 1000.0f < a_clear) out += ch;
				else out += "0123456789ABCDEF#%&"[(h >> 4 ^ uint32_t(a_tMs / 60)) % 19];
			}
			Draw::Text(c, L, x, y, c.Fit(out, L.F(fs), L.S(maxX - x)), fs, Rgb{ 150, 120, 175 }, 0.9f);
		}

		// red bars over the code of an ICE card
		void IceBars(Canvas& c, const Layout& L, float x, float y, float maxX, const std::vector<std::string>& a_lines, float fs, float lh, int tMs)
		{
			for (std::size_t l = 0; l < a_lines.size(); ++l) {
				const float w = std::min(Draw::TextW(c, L, a_lines[l], fs) + 4, maxX - x);
				const float ly = y + float(l) * lh - 1;
				const float jit = ((tMs / 90 + int(l) * 7) % 11 == 0) ? 3.0f : 0.0f;  // now and then a bar jumps
				c.Fill(L.X(x - 2 + jit), L.Y(ly), L.S(w), L.S(fs + 2), Rgb{ 150, 24, 52 }, 0.95f);
				c.Fill(L.X(x - 2 + jit), L.Y(ly), L.S(w), L.S(1.2f), kIceRed, 0.9f);
				// a gap here and there, where the red code shows through
				const float gx = x + std::fmod(float(l * 37 + 11), std::max(10.0f, w - 20));
				c.Fill(L.X(gx), L.Y(ly + 2), L.S(6), L.S(fs - 2), Rgb{ 255, 120, 140 }, 0.5f);
			}
		}

		struct CardLook
		{
			float       x, y, w, h;
			float       lay = 0;   // 0 the small card of the stream, 1 the large one of the program
			std::string tag, name;
			bool        ice = false, chosen = false, dim = false;
			float       textAlpha = 1;
			float       clear = 1;  // decryption 0..1
		};

		// a fragment card at any size between the stream and the program
		void FragCard(Canvas& c, const Layout& L, const CardLook& k, const std::vector<std::string>& a_lines, int tMs, int a_salt)
		{
			const Rgb edge = k.ice ? (k.chosen ? Rgb{ 255, 140, 160 } : Rgb{ 200, 50, 80 }) : (k.chosen || k.lay > 0 ? kEdge : kEdgeDim);
			Draw::Chamfer(c, L, k.x, k.y, k.w, k.h, Lerp(8, 10, k.lay), k.ice ? Rgb{ 40, 10, 20 } : kRowFill, edge, 0.95f);
			if (k.lay > 0) c.Fill(L.X(k.x), L.Y(k.y + 8), L.S(3), L.S(std::max(1.0f, k.h - 16)), kEdge, k.lay);
			const float tagSize = Lerp(13, 15, k.lay);
			Draw::Text(c, L, k.x + Lerp(9, 12, k.lay), k.y + Lerp(5, 7, k.lay), k.tag, tagSize, k.ice ? Rgb{ 255, 90, 120 } : kMainLight);
			if (k.lay > 0.5f) Draw::Spaced(c, L, k.x + 12, k.y + 30, k.name, 7, 1, kMicro, (k.lay - 0.5f) * 2);
			if (k.lay < 0.5f && k.w > 120 && !k.name.empty())
				Draw::Spaced(c, L, k.x + k.w - 50, k.y + 8, k.name, 6.5f, 0.6f, kMicro, 1 - k.lay * 2);
			const float fs = Lerp(8.8f, 12, k.lay), lh = Lerp(12.5f, 18.5f, k.lay);
			const float ox = k.x + Lerp(9, 120, k.lay), oy = k.y + Lerp(25, 8, k.lay), maxX = k.x + k.w - 6;
			if (k.textAlpha > 0.02f && oy + 3 * lh + fs <= k.y + k.h + 2)
				for (std::size_t l = 0; l < a_lines.size(); ++l) {
					const float ly = oy + float(l) * lh;
					const float lineClear = std::clamp(k.clear * 1.5f - float(l) * 0.15f, 0.0f, 1.0f);
					if (lineClear < 1) Scrambled(c, L, ox, ly, maxX, a_lines[l], fs, lineClear, tMs, a_salt * 7 + int(l));
					else Code(c, L, ox, ly, maxX, a_lines[l], fs, 0.95f * k.textAlpha, k.ice ? &kIceRed : nullptr);
				}
			if (k.ice) IceBars(c, L, ox, oy, maxX, a_lines, fs, lh, tMs);
			if (k.chosen) {
				Draw::Chamfer(c, L, k.x + 2, k.y + 2, k.w - 4, k.h - 4, 7, kRowFill, k.ice ? Rgb{ 255, 140, 160 } : kEdge, 0.0f);
				c.Fill(L.X(k.x), L.Y(k.y + 6), L.S(3), L.S(k.h - 12), k.ice ? Rgb{ 255, 140, 160 } : kEdge);
			}
			if (k.dim) {  // a fragment taken correctly: green
				c.Fill(L.X(k.x + 1), L.Y(k.y + 1), L.S(k.w - 2), L.S(k.h - 2), kBg, 0.45f);
				c.Fill(L.X(k.x + 1), L.Y(k.y + 1), L.S(k.w - 2), L.S(k.h - 2), kOk, 0.16f);
				Draw::Chamfer(c, L, k.x, k.y, k.w, k.h, 8, kRowFill, kOk, 0.0f);
				c.Fill(L.X(k.x), L.Y(k.y + 6), L.S(3), L.S(k.h - 12), kOk);
				Draw::Text(c, L, k.x + 9, k.y + 5, k.tag, 13, kOk);
				Draw::Spaced(c, L, k.x + k.w - 62, k.y + k.h - 14, "✓ OK", 7, 1, kOk);
			}
		}

		// the window around the chosen card: white brackets, a soft fill
		void Window(Canvas& c, const Layout& L, float sx, float sy, float sw, float sh, float top)
		{
			const int th = std::max(2, L.S(3));
			const float vis = sh - std::max(0.0f, top - sy);
			if (vis > 0) c.Fill(L.X(sx - 2), L.Y(std::max(top, sy)), L.S(sw + 4), L.S(vis), kMain, 0.14f);
			for (int side = 0; side < 2; ++side) {
				const float bx = side == 0 ? sx - 6 : sx + sw + 3;
				const float y0 = std::max(top, sy);
				if (sy + sh <= top) break;
				c.Fill(L.X(bx), L.Y(y0), th, L.S(sy + sh - y0), kWhite);
				if (sy >= top) c.Fill(L.X(side == 0 ? bx : bx - 10), L.Y(sy), L.S(13), th, kWhite);
				c.Fill(L.X(side == 0 ? bx : bx - 10), L.Y(sy + sh) - th, L.S(13), th, kWhite);
			}
		}

		struct Moment
		{
			int nowMs = 0;  // the app's clock when the picture was asked for (the painter's tMs runs on from there)
		};

		// the layout under the strip: the alarm band, then the stream or program panel
		constexpr float kBandY = 129, kBandH = 32, kPanelY = 166, kPanelH = 324, kCardY = 198, kCardStep = 86, kProgH = 80;

		// the mouse targets: the cards of the stream (row * 3 + column), the words, the run button, the words of the choice
		constexpr int kWordTarget = kMiniTarget, kRunTarget = kMiniTarget + 100, kOptTarget = kMiniTarget + 200, kCardTarget = kMiniTarget + 1000;

		// ---------------- stage 1 ----------------
		void PaintStream(Canvas& c, const Layout& L, int tMs, const DataStream& d, bool de, float a_fade)
		{
			using DS = DataStream;
			const int found = d.Found();

			// the strip: the wanted fragment, the segments, attempts and time
			Draw::Chamfer(c, L, 24, 60, 330, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 34, 69, de ? "ZIELFRAGMENT" : "TARGET FRAGMENT", 9.5f, 2, kMainLight);
			const int want = std::min(found, 2);
			Draw::Chamfer(c, L, 34, 84, 92, 32, 6, kSlotFill, kWhite);
			Draw::Text(c, L, 44, 89, d.TargetTag(want), 17, kWhite);
			DS::Card wc;
			wc.target = want;
			const auto wl = d.CardLines(wc);
			for (std::size_t l = 0; l < wl.size(); ++l) Code(c, L, 136, 64 + float(l) * 14.5f, 348, wl[l], 9.5f);

			Draw::Chamfer(c, L, 362, 60, 250, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 372, 69, de ? "SEGMENTE" : "SEGMENTS", 9.5f, 2, kMainLight);
			const std::string clock = d.TimeMs() > 0 ? ClockText(d.TimeLeftMs()) : "--:--";
			const bool        low = d.TimeMs() > 0 && d.TimeLeftMs() < 10000;
			Draw::Text(c, L, 600 - Draw::TextW(c, L, clock, 13), 65, clock, 13, low && (tMs / 400) % 2 ? kAlarm : kInk);
			for (int i = 0; i < 3; ++i) {
				const bool next = i == found && (tMs / 450) % 2 == 0;
				const bool fresh = i == found - 1 && d.LastGrab() == DS::kHit && d.LastGrabAge() < 300;
				Draw::Slot(c, L, 372 + float(i) * 46, 86, 42, 26, i < found ? d.TargetTag(i) : "", i < found || next, fresh);
			}
			Draw::Spaced(c, L, 516, 88, de ? "VERSUCHE" : "ATTEMPTS", 7, 0.6f, kMicro);
			const int   n = d.Attempts();
			const float pw = std::min(24.0f, (84.0f - float(n - 1) * 4) / float(n));
			const bool  hurt = (d.LastGrab() == DS::kWrong || d.LastGrab() == DS::kIce) && d.LastGrabAge() < 450;
			for (int i = 0; i < n; ++i) {
				const bool lost = i >= d.AttemptsLeft();
				const bool blink = hurt && i == d.AttemptsLeft() && (d.LastGrabAge() / 80) % 2 == 0;
				Draw::Chamfer(c, L, 516 + float(i) * (pw + 4), 100, pw, 12, 4, lost ? kPanelFill : kMain, blink ? kAlarm : kEdge);
			}
			Draw::Bar(c, L, 372, 117, 228, 3, d.TimeMs() > 0 ? float(d.TimeLeftMs()) / float(d.TimeMs()) : 1.0f, low ? kAlarm : kEdge);

			// the stream
			Draw::Panel(c, L, 24, kPanelY, 588, kPanelH, de ? "DATENSTROM" : "DATA STREAM", de ? "3 SPALTEN · LAUF NACH OBEN" : "3 COLUMNS · RUNNING UP");
			c.Clip(L.Y(DS::kTop), L.Y(DS::kBottom));
			const long first = d.FirstRow();
			float      selY = d.RowY(d.SelRow());
			for (long r = first; r < first + 7; ++r) {
				const float y = d.RowY(r);
				if (y > DS::kBottom || y + DS::kCardH < DS::kTop) continue;
				for (int col = 0; col < 3; ++col) {
					const auto card = d.CardAt(r, col);
					CardLook   k;
					k.x = DS::ColX(col), k.y = y, k.w = DS::kColW, k.h = DS::kCardH;
					k.tag = card.tag;
					k.ice = card.ice;
					k.name = card.ice ? (de ? "SPERRE" : "BARRIER") : "0x" + std::to_string(1000 + int((uint32_t(r * 7919 + col * 131) * 2654435761u >> 8) % 9000));
					k.chosen = a_fade <= 0 && col == d.SelCol() && r == d.SelRow();
					k.dim = card.taken;
					if (a_fade <= 0 && d.Stage() == DS::kStream && d.CanChoose(r))
						Draw::Target(c, L, kCardTarget + int(r) * 3 + col, k.x, y, k.w, std::min(k.h, DS::kBottom - y));
					FragCard(c, L, k, d.CardLines(card), tMs, int(r * 3 + col));
					// a grab: green for a hit, red for ICE or a wrong one
					if (r == d.LastGrabRow() && col == d.LastGrabCol() && d.LastGrabAge() < 400) {
						const float f = 1.0f - float(d.LastGrabAge()) / 400.0f;
						c.Fill(L.X(k.x), L.Y(k.y), L.S(k.w), L.S(k.h), d.LastGrab() == DS::kHit ? kOk : Rgb{ 255, 40, 70 }, 0.6f * f);
					}
				}
			}
			c.NoClip();
			if (a_fade <= 0 && d.Stage() == DS::kStream) Window(c, L, DS::ColX(d.SelCol()), selY - 2, DS::kColW, DS::kCardH + 4, DS::kTop);
			if (a_fade > 0) c.Fill(L.X(26), L.Y(DS::kTop), L.S(584), L.S(DS::kBottom - DS::kTop), kBg, std::min(0.88f, a_fade));
		}

		// ---------------- the alarm band (manual way) ----------------
		// between the strip and the stream: a red edge, the label, 24 leaning segments, the level in per cent
		constexpr int   kSegments = 24;

		// a parallelogram leaning right, drawn line by line
		void Lean(Canvas& c, const Layout& L, float x, float y, float w, float h, float a_lean, Rgb a_col, float a_alpha, bool a_outline)
		{
			const int y0 = L.Y(y), y1 = L.Y(y + h);
			const int px = std::max(1, L.S(1));
			for (int py = y0; py < y1; ++py) {
				const float t = y1 > y0 ? float(y1 - 1 - py) / float(y1 - y0) : 0;  // 0 at the bottom, 1 at the top
				const int   lx = L.X(x + a_lean * t), rx = L.X(x + w + a_lean * t);
				if (!a_outline || py < y0 + px || py >= y1 - px) c.Fill(lx, py, rx - lx, 1, a_col, a_alpha);
				else c.Fill(lx, py, px, 1, a_col, a_alpha), c.Fill(rx - px, py, px, 1, a_col, a_alpha);
			}
		}

		void AlarmBand(Canvas& c, const Layout& L, int tMs, const AlarmInfo& a)
		{
			const float lvl = std::clamp(a.raised ? 1.0f : std::max(0.0f, a.level), 0.0f, 1.0f);
			const bool  blink = a.raised && (tMs / 300) % 2 == 0;
			const bool  hot = a.raised || lvl >= 0.66f;
			Draw::Chamfer(c, L, 24, kBandY, 588, kBandH, 6, kPanelFill, hot ? Rgb{ 150, 40, 90 } : kEdgeDim, 0.96f);
			c.Fill(L.X(25), L.Y(kBandY + 3), std::max(2, L.S(4)), L.S(kBandH - 6), kAlarm, blink ? 0.45f : 1.0f);
			Draw::Spaced(c, L, 38, kBandY + 6, a.raised ? (a.de ? "ALARM AUSGELÖST" : "ALARM RAISED") : "ALARM", 9, 1.6f, kAlarm, blink ? 0.55f : 1.0f);
			Draw::Spaced(c, L, 38, kBandY + 19, a.de ? "SICHERHEITSPEGEL" : "SECURITY LEVEL", 6, 1.0f, kMicro);
			// the segments: lit up to the level
			const float x0 = 176, x1 = 520, gap = 3, sh = 14, sy = kBandY + 9, lean = 4;
			const float sw = (x1 - x0 - lean - gap * float(kSegments - 1)) / float(kSegments);
			const int   lit = int(lvl * float(kSegments) + 0.5f);
			for (int i = 0; i < kSegments; ++i) {
				const float x = x0 + float(i) * (sw + gap);
				if (i < lit) Lean(c, L, x, sy, sw, sh, lean, kAlarm, blink ? 0.5f : 0.95f, false);
				else Lean(c, L, x, sy, sw, sh, lean, Rgb{ 74, 24, 52 }, 0.9f, false);
			}
			// ticks at a quarter, half and three quarters
			for (int q = 1; q < 4; ++q) {
				const float x = x0 + (x1 - x0 - lean) * float(q) / 4.0f - gap / 2;
				c.Fill(L.X(x), L.Y(sy + sh + 3), std::max(1, L.S(1)), L.S(4), kMicro);
			}
			char pct[16];
			std::snprintf(pct, sizeof(pct), "%d %%", int(lvl * 100 + 0.5f));
			const float pw = Draw::SpacedWidth(c, L, pct, 11, 1.0f);
			Draw::Spaced(c, L, 600 - pw, kBandY + 10, pct, 11, 1.0f, hot ? kAlarm : Rgb{ 214, 120, 160 }, blink ? 0.55f : 1.0f);
		}

		// ---------------- stage 2 ----------------
		struct Box
		{
			float x = 0, y = 0, w = 0;
		};

		void ProgramCard(Canvas& c, const Layout& L, int tMs, const DataStream& d, int f, float x, float y, float w, float h, float a_slotAlpha,
			Box* a_popupAt)
		{
			const auto& fr = d.Fragment(f);
			Draw::Chamfer(c, L, x, y, w, h, 10, kRowFill, kEdge, 0.95f);
			c.Fill(L.X(x), L.Y(y + 8), L.S(3), L.S(h - 16), kEdge);
			Draw::Text(c, L, x + 12, y + 7, d.TargetTag(f), 15, kMainLight);
			Draw::Spaced(c, L, x + 12, y + 30, fr.name, 7, 1, kMicro);
			const float fs = 12;
			const bool  running = d.Ran();
			const int   age = d.RunAge();
			for (int l = 0; l < 4; ++l) {
				const float ly = y + 8 + float(l) * 18.5f;
				// a test run: a coloured bar and a word per line, one line after the other
				if (running)
					for (const auto& n : d.Notes())
						if (n.frag == f && n.line == l && age >= n.order * kNoteStep) {
							const Rgb   col = NoteCol(n.kind);
							const float fresh = 1.0f - Part(age, n.order * kNoteStep, 250);
							c.Fill(L.X(x + 112), L.Y(ly - 1), L.S(w - 122), L.S(16), col, 0.10f + 0.25f * fresh);
							c.Fill(L.X(x + 108), L.Y(ly - 1), L.S(3), L.S(16), col);
							Draw::Text(c, L, x + w - 10 - Draw::TextW(c, L, n.text, 9.5f), ly + 2, n.text, 9.5f, col);
						}
				std::string pre, word, post;
				const int   si = d.LineParts(f, l, pre, word, post);
				float       cx = Code(c, L, x + 120, ly, x + w - 10, pre, fs);
				if (si < 0) continue;
				const auto& sl = d.Slots()[std::size_t(si)];
				const bool  cur = d.Stage() == DataStream::kRewrite && d.Cursor() == si;
				const bool  changed = sl.cur != sl.orig;
				const float ww = Draw::TextW(c, L, word, fs);
				if (d.Stage() == DataStream::kRewrite) Draw::Target(c, L, kWordTarget + si, cx - 5, ly - 2, ww + 10, 18);
				if (cur) {
					const float pulse = 0.45f + 0.15f * std::sin(float(tMs) / 160.0f);
					Draw::Chamfer(c, L, cx - 3, ly - 2, ww + 6, fs + 6, 3, kMain, kWhite, pulse);
					Draw::Text(c, L, cx, ly, word, fs, kWhite);
					if (a_popupAt) *a_popupAt = { cx, ly, ww };
				} else if (changed) {
					c.Fill(L.X(cx - 2), L.Y(ly - 1), L.S(ww + 4), L.S(fs + 4), kEdge, 0.30f);
					Draw::Text(c, L, cx, ly, word, fs, kWhite);
					c.Fill(L.X(cx - 2), L.Y(ly + fs + 3), L.S(ww + 4), L.S(1.5f), kEdge);
				} else {
					Code(c, L, cx, ly, x + w - 10, word, fs);
					for (float dd = 0; dd < ww; dd += 4) c.Fill(L.X(cx + dd), L.Y(ly + fs + 3), L.S(2), L.S(1.5f), kEdge, a_slotAlpha);
				}
				Code(c, L, cx + ww, ly, x + w - 10, post, fs);
			}
		}

		void PaintStrip2(Canvas& c, const Layout& L, int tMs, const DataStream& d, bool de)
		{
			Draw::Chamfer(c, L, 24, 60, 380, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 34, 69, de ? "AUFTRAG" : "TASK", 9.5f, 2, kMainLight);
			const char* goals[3] = { de ? "SCHLOSS OFFEN" : "LOCK OPEN", de ? "KEIN ALARM" : "NO ALARM", de ? "KEINE SPUR" : "NO TRACE" };
			const bool  shown = d.Ran() && d.RunAge() >= int(d.Notes().size()) * kNoteStep;
			for (int i = 0; i < 3; ++i) {
				const float gx = 34 + float(i) * 122;
				const int   st = shown ? d.GoalState(i) : 0;
				const Rgb   col = st == 1 ? kOk : st == 2 ? kBad : kEdgeDim;
				Draw::Chamfer(c, L, gx, 86, 114, 28, 6, kSlotFill, col);
				Draw::Text(c, L, gx + 9, 92, st == 1 ? "✓" : st == 2 ? "✗" : "·", 12, st ? col : kMicro);
				Draw::Spaced(c, L, gx + 24, 95, goals[i], 7, 0.6f, st ? col : kInk);
			}
			Draw::Chamfer(c, L, 412, 60, 200, 64, 10, kPanelFill, kMain, 0.7f);
			Draw::Spaced(c, L, 422, 69, de ? "SCHREIBRECHTE" : "WRITE RIGHTS", 8, 1.2f, kMainLight);
			const int   r = d.Rights();
			const float pw = std::min(18.0f, (112.0f - float(r - 1) * 4) / float(r));
			for (int i = 0; i < r; ++i) Draw::Chamfer(c, L, 422 + float(i) * (pw + 4), 84, pw, 10, 3, i < r - d.Changed() ? kMain : kPanelFill, kEdge);
			Draw::Spaced(c, L, 422, 101, de ? "PROBELÄUFE" : "TEST RUNS", 8, 1.2f, kMainLight);
			for (int i = 0; i < d.Runs(); ++i) Draw::Chamfer(c, L, 422 + float(i) * 22, 113, 18, 6, 2, i < d.RunsLeft() ? kOk : kPanelFill, kEdge);
			const std::string clock = d.TimeMs() > 0 ? ClockText(d.TimeLeftMs()) : "--:--";
			const bool        low = d.TimeMs() > 0 && d.TimeLeftMs() < 10000;
			Draw::Text(c, L, 600 - Draw::TextW(c, L, clock, 15), 96, clock, 15, low && (tMs / 400) % 2 ? kAlarm : kInk);
		}

		void PaintRewrite(Canvas& c, const Layout& L, int tMs, const DataStream& d, bool de, float a_slotAlpha, bool a_controls)
		{
			Draw::Panel(c, L, 24, kPanelY, 588, kPanelH, de ? "PROGRAMM" : "PROGRAM", de ? "FRAGMENTE · CODE UMSCHREIBEN" : "FRAGMENTS · REWRITE THE CODE");
			Box  pop;
			bool popAt = false;
			for (int f = 0; f < 3; ++f) {
				Box b;
				ProgramCard(c, L, tMs, d, f, 34, kCardY + float(f) * kCardStep, 568, kProgH, a_slotAlpha, &b);
				if (b.w > 0) pop = b, popAt = true;
			}
			if (!a_controls) return;
			// the run button and a line of help or the outcome
			const bool onRun = d.Stage() == DataStream::kRewrite && d.Cursor() == int(d.Slots().size());
			Draw::Chamfer(c, L, 470, 456, 132, 24, 6, onRun ? kMain : kSlotFill, onRun ? kWhite : kEdge);
			if (d.Stage() == DataStream::kRewrite) Draw::Target(c, L, kRunTarget, 470, 456, 132, 24);
			Draw::Spaced(c, L, 484, 463, de ? "▶ PROBELAUF" : "▶ TEST RUN", 8, 1.2f, onRun ? kWhite : kMainLight);
			std::string msg;
			Rgb         col = kDim;
			const bool  shown = d.Ran() && d.RunAge() >= int(d.Notes().size()) * kNoteStep;
			if (shown) {
				const bool all = d.GoalState(0) == 1 && d.GoalState(1) == 1 && d.GoalState(2) == 1;
				if (all) msg = de ? "Alle Bedingungen erfüllt. Zugriff wird freigegeben." : "Every condition met. Access is being granted.", col = kOk;
				else if (d.RunsLeft() == 0) msg = de ? "Keine Probeläufe mehr. Das System schlägt zurück." : "No test runs left. The system strikes back.", col = kBad;
				else {
					for (const auto& n : d.Notes())
						if (n.kind == DataStream::kBad) {
							msg = (de ? "Fragment " : "Fragment ") + d.TargetTag(n.frag) + ": " + n.text;
							break;
						}
					if (msg.empty()) msg = de ? "Noch bleibt eine Spur. Lies den Code genau." : "A trace is left. Read the code closely.";
					col = kBad;
				}
			} else if (d.Changed() >= d.Rights() && !d.Ran())
				msg = de ? "Keine Schreibrechte frei: erst ein Wort zurücksetzen." : "No write rights left: set a word back first.", col = kWarn;
			else
				msg = de ? "Gepunktet: änderbar · lila: geändert" : "Dotted: can change · violet: changed";
			Draw::Text(c, L, 34, 461, c.Fit(msg, L.F(10), L.S(426)), 10, col);

			if (d.PopupOpen() && popAt) {
				const auto& sl = d.Slots()[std::size_t(d.Cursor())];
				const float ph = 26 + float(sl.opts.size()) * 22;
				const float px = std::min(pop.x + pop.w + 14, 600.0f - 150), py = std::clamp(pop.y - 22, kPanelY + 8, 486.0f - ph);
				Draw::Chamfer(c, L, px, py, 150, ph, 6, kPanelFill, kEdge, 0.98f);
				Draw::Target(c, L, PhoneMouse::Targets::kIdle, px, py, 150, ph);
				Draw::Spaced(c, L, px + 10, py + 7, de ? "ERSETZEN DURCH" : "REPLACE WITH", 6.5f, 0.8f, kMicro);
				for (std::size_t i = 0; i < sl.opts.size(); ++i) {
					const float oy = py + 22 + float(i) * 22;
					const bool  sel = int(i) == d.PopupSel();
					Draw::Target(c, L, kOptTarget + int(i), px + 4, oy - 2, 142, 22);
					if (sel) Draw::Chamfer(c, L, px + 4, oy - 2, 142, 20, 4, kMain, kWhite, 0.7f);
					Draw::Text(c, L, px + 12, oy, sl.opts[i], 12, sel ? kWhite : kConst);
					if (int(i) == sl.orig) Draw::Spaced(c, L, px + 112, oy + 4, "ORIG", 6, 0.6f, sel ? kWhite : kMicro);
				}
			}
		}

		// ---------------- the change: the three found fragments become the program ----------------
		void PaintMorph(Canvas& c, const Layout& L, int tMs, const DataStream& d, bool de)
		{
			using DS = DataStream;
			const int a = d.MorphAge();
			// 1: the stream fades, the segments flash; 2: the fragments come out of the segments as cards in a row;
			// 3: they grow into the program; 4: they decrypt, the words that can change show up, the strip turns
			const float fade = Part(a, 0, 500);
			const bool  late = a >= 1700;
			if (!late) PaintStream(c, L, tMs, d, de, fade);
			else {
				PaintStrip2(c, L, tMs, d, de);
				Draw::Panel(c, L, 24, kPanelY, 588, kPanelH, de ? "PROGRAMM" : "PROGRAM", de ? "FRAGMENTE WERDEN ENTSCHLÜSSELT" : "DECRYPTING FRAGMENTS");
			}
			if (a < 500)
				for (int i = 0; i < 3; ++i) {
					const float f = 1.0f - Part(a, i * 120, 260);
					if (f > 0 && a >= i * 120) c.Fill(L.X(372 + float(i) * 46), L.Y(86), L.S(42), L.S(26), kWhite, 0.7f * f);
				}
			if (!late && a >= 400) {
				const std::string t = de ? "SEGMENTE ZUSAMMENGEFÜHRT" : "SEGMENTS JOINED";
				const float       tw = Draw::SpacedWidth(c, L, t, 9, 2);
				Draw::Spaced(c, L, 318 - tw / 2, kPanelY + 18, t, 9, 2, kWhite, Part(a, 400, 300));
			}
			for (int i = 0; i < 3; ++i) {
				const int   from = 380 + i * 130;
				const float p1 = Ease(Part(a, from, 520));            // slot -> small card in a row
				const float p2 = Ease(Part(a, 1050 + i * 110, 650));  // small -> large
				if (a < from) continue;
				const float sx = 372 + float(i) * 46, sy = 86, sw = 42, sh = 26;
				const float mx = DS::ColX(i), my = 296, mw = DS::kColW, mh = DS::kCardH;
				const float bx = 34, by = kCardY + float(i) * kCardStep, bw = 568, bh = kProgH;
				CardLook    k;
				k.x = Lerp(Lerp(sx, mx, p1), bx, p2), k.y = Lerp(Lerp(sy, my, p1), by, p2);
				k.w = Lerp(Lerp(sw, mw, p1), bw, p2), k.h = Lerp(Lerp(sh, mh, p1), bh, p2);
				k.lay = p2;
				k.tag = d.TargetTag(i);
				k.name = d.Fragment(i).name;
				k.textAlpha = p1;
				k.clear = Part(a, 1750 + i * 120, 600);
				k.chosen = p2 < 1 && p1 >= 1;
				DS::Card card;
				card.target = i;
				if (!late || k.clear < 1) FragCard(c, L, k, d.CardLines(card), tMs, 900 + i);
				else ProgramCard(c, L, tMs, d, i, bx, by, bw, bh, Part(a, 2300, 300), nullptr);
				if (p1 > 0 && p1 < 1) c.Fill(L.X(k.x), L.Y(k.y), L.S(k.w), L.S(k.h), kWhite, 0.35f * (1 - p1));
			}
			if (late) Draw::Reveal(c, L, 24, 60, 590, 66, Part(a, 1700, 500), false);
		}

		void PaintStage(Canvas& c, const Layout& L, int tMs, const DataStream& d, bool de, const AlarmInfo& a_alarm)
		{
			const Build b{ tMs };
			switch (d.Stage()) {
			case DataStream::kMorph: PaintMorph(c, L, tMs, d, de); break;
			case DataStream::kRewrite:
			case DataStream::kEnding:
			case DataStream::kDone:
				if (d.Found() < 3) PaintStream(c, L, tMs, d, de, 0);
				else {
					PaintStrip2(c, L, tMs, d, de);
					PaintRewrite(c, L, tMs, d, de, 1, true);
				}
				break;
			default: PaintStream(c, L, tMs, d, de, 0); break;
			}
			AlarmBand(c, L, tMs, a_alarm);
			// the build-up: the boxes unfold, the columns run in one after the other
			if (!b.Done(kBuildMs)) {
				for (int col = 0; col < 3; ++col)
					Draw::Reveal(c, L, DataStream::ColX(col) - 3, DataStream::kTop, DataStream::kColW + 6, DataStream::kBottom - DataStream::kTop,
						b.P(420 + col * 160, 420), true, true);
				Draw::Reveal(c, L, 24, kPanelY, 588, kPanelH + 2, b.P(120, 320), true);
				Draw::Reveal(c, L, 24, kBandY, 588, kBandH + 2, b.P(60, 300), false);
				Draw::Reveal(c, L, 24, 60, 330, 66, b.P(0, 280), false);
				Draw::Reveal(c, L, 362, 60, 252, 66, b.P(100, 300), false);
			}
		}

		std::vector<GoalInfo> GoalsOf(const DataStream& d, bool de)
		{
			GoalInfo s1;
			s1.id = "lock";
			s1.label = de ? "DATENSTROM ABGREIFEN" : "TAP THE DATA STREAM";
			s1.required = true;
			for (int i = 0; i < 3; ++i) s1.codes.push_back(d.TargetTag(i));
			s1.matched = d.Found();
			s1.state = d.Found() == 3 ? GoalInfo::kDone : (d.Over() || d.Stage() == DataStream::kEnding ? GoalInfo::kFailed : GoalInfo::kOpen);
			GoalInfo s2;
			s2.id = "rewrite";
			s2.label = de ? "CODE UMSCHREIBEN" : "REWRITE THE CODE";
			s2.required = true;
			s2.codes = { de ? "SCHLOSS OFFEN" : "LOCK OPEN", de ? "KEIN ALARM" : "NO ALARM", de ? "KEINE SPUR" : "NO TRACE" };
			for (int i = 0; i < 3 && d.GoalState(i) == 1; ++i) ++s2.matched;
			const bool ended = d.Over() || d.Stage() == DataStream::kEnding;
			s2.state = d.Won() ? GoalInfo::kDone : (ended ? GoalInfo::kFailed : GoalInfo::kOpen);
			return { s1, s2 };
		}
	}

	class DataStreamGame : public MiniGame
	{
	public:
		std::string Id() const override { return "datastream"; }
		std::string Name(bool a_de) const override { return a_de ? "Datenstrom" : "Data stream"; }
		void        SetLanguage(bool a_de) override { m_ds.SetLanguage(a_de); }
		int         IntroMs() const override { return kBuildMs; }
		bool        Animating() const override { return m_ds.Animated() || (m_ds.Ran() && m_ds.RunAge() < 2500); }

		void Start(int a_level, bool a_timeLimit, uint64_t a_seed) override { m_ds.Start(StreamFor(a_level, a_timeLimit), a_seed); }

		bool Key(int a_key, int) override
		{
			m_feedback.clear();
			switch (m_ds.Stage()) {
			case DataStream::kStream:
				switch (a_key) {
				case kLeft: m_ds.MoveWindow(0, -1); return true;
				case kRight: m_ds.MoveWindow(0, 1); return true;
				case kUp: m_ds.MoveWindow(-1, 0); return true;
				case kDown: m_ds.MoveWindow(1, 0); return true;
				case kEnter: {
					const auto g = m_ds.TakeCard();
					m_feedback = g == DataStream::kHit ? "bonus" : (g == DataStream::kNothing ? "" : "wrong");
					return true;
				}
				default: return false;
				}
			case DataStream::kRewrite:
				if (m_ds.PopupOpen()) {
					switch (a_key) {
					case kUp: m_ds.PopupStep(-1); return true;
					case kDown: m_ds.PopupStep(1); return true;
					case kLeft: m_ds.ClosePopup(); return true;
					case kEnter:
						if (!m_ds.Enter()) m_feedback = "wrong";
						return true;
					default: return false;
					}
				}
				switch (a_key) {
				case kLeft:
				case kUp: m_ds.Step(-1); return true;
				case kRight:
				case kDown: m_ds.Step(1); return true;
				case kEnter:
					if (!m_ds.Enter()) m_feedback = "wrong";
					else if (m_ds.Ran() && m_ds.RunAge() == 0) m_feedback = m_ds.Won() ? "bonus" : "wrong";
					return true;
				default: return false;
				}
			default: return a_key != kBack;  // the change and the end: keys wait
			}
		}

		bool PointAt(int a_id, bool a_click, int) override
		{
			if (a_id >= kCardTarget) return m_ds.SetWindow((a_id - kCardTarget) / 3, (a_id - kCardTarget) % 3);
			if (a_id >= kOptTarget) return m_ds.SetPopup(a_id - kOptTarget);
			const int i = a_id == kRunTarget ? int(m_ds.Slots().size()) : a_id - kWordTarget;
			if (i < 0 || i > int(m_ds.Slots().size())) return false;
			if (m_ds.PopupOpen()) {
				// the choice stays open under the cursor; a click on its own word closes it, on another one opens that
				if (!a_click) return false;
				if (i == m_ds.Cursor()) return m_ds.ClosePopup(), false;
			}
			return m_ds.SetCursor(i);
		}

		void Elapse(int a_ms) override { m_ds.Elapse(a_ms); }
		bool Over() const override { return m_ds.Over(); }
		bool Won() const override { return m_ds.Won(); }
		void Stop() override { m_ds.Stop(); }
		int  TimeLeftMs() const override { return m_ds.TimeLeftMs(); }
		int  TimeMs() const override { return m_ds.TimeMs(); }
		std::vector<GoalInfo>    Goals(bool a_de) const override { return GoalsOf(m_ds, a_de); }
		std::vector<std::string> Buffer() const override { return {}; }
		int                      BufferMax() const override { return 0; }
		std::string              Summary(bool a_de) const override
		{
			char buf[128];
			const int used = m_ds.Runs() - m_ds.RunsLeft();
			if (m_ds.Found() < 3)
				std::snprintf(buf, sizeof(buf), a_de ? "%d VON 3 FRAGMENTEN%s" : "%d OF 3 FRAGMENTS%s", m_ds.Found(),
					m_ds.TimeMs() > 0 && m_ds.TimeLeftMs() == 0 ? (a_de ? " · ZEIT ABGELAUFEN" : " · TIME IS UP") : "");
			else
				std::snprintf(buf, sizeof(buf), a_de ? "3 FRAGMENTE · %d GEÄNDERTE WÖRTER · %d PROBELÄUFE" : "3 FRAGMENTS · %d WORDS CHANGED · %d TEST RUNS",
					m_ds.Changed(), used);
			return buf;
		}
		std::string Feedback() const override { return m_feedback; }

		Painter Paint(bool a_de, int a_nowMs) const override
		{
			(void)a_nowMs;
			return [d = m_ds, a_de, al = m_alarm](Canvas& c, const Layout& L, int tMs) { PaintStage(c, L, tMs, d, a_de, al); };
		}

		Prompts Keys(bool a_de, const std::string& a_backKey) const override
		{
			if (m_ds.Stage() == DataStream::kRewrite && m_ds.PopupOpen())
				return { { "↑↓", a_de ? "Auswahl" : "Choose" }, { "Enter", a_de ? "Einsetzen" : "Insert" }, { "←", a_de ? "Abbrechen" : "Cancel" },
					{ a_backKey, a_de ? "Trennen" : "Disconnect" } };
			if (m_ds.Stage() >= DataStream::kMorph && m_ds.Found() == 3) {
				const bool run = m_ds.Cursor() == int(m_ds.Slots().size());
				return { { "↑↓←→", a_de ? "Wort" : "Word" }, { "Enter", run ? (a_de ? "Probelauf" : "Test run") : (a_de ? "Ersetzen" : "Replace") },
					{ a_backKey, a_de ? "Trennen" : "Disconnect" } };
			}
			return { { "↑↓←→", a_de ? "Fenster" : "Window" }, { "Enter", a_de ? "Abgreifen" : "Grab" }, { a_backKey, a_de ? "Trennen" : "Disconnect" } };
		}

		std::vector<int> WinningKeys() const override { return m_ds.WinKeys(); }

		const DataStream& Stream() const { return m_ds; }

	private:
		DataStream  m_ds;
		std::string m_feedback;
	};

	std::unique_ptr<MiniGame> MakeDataStreamGame() { return std::make_unique<DataStreamGame>(); }
}
