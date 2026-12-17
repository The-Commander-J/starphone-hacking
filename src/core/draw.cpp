#include "core/draw.h"
#include "core/wire.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace Hack
{
	namespace Draw
	{
		void GoalRow(Canvas& c, const Layout& L, float x, float y, float w, int a_number, const GoalInfo& g, const std::string& a_stateText, bool a_showNext)
		{
			const float h = 56;
			const float alpha = g.state == GoalInfo::kFailed ? 0.55f : 1.0f;
			c.Fill(L.X(x), L.Y(y), L.S(w), L.S(h), kRowFill, 0.95f);
			const Rgb strip = g.state == GoalInfo::kDone ? kMain : (g.state == GoalInfo::kFailed ? Rgb{ 90, 31, 58 } : Rgb{ 42, 27, 66 });
			c.Fill(L.X(x), L.Y(y), L.S(20), L.S(h), strip);
			char num[8];
			std::snprintf(num, sizeof(num), "%02d", a_number);
			const float nw = TextW(c, L, num, 9);
			Text(c, L, x + (20 - nw) / 2, y + h / 2 - 6, num, 9, g.state == GoalInfo::kDone ? kHeadInk : kDim);
			Spaced(c, L, x + 30, y + 8, g.label, 8.5f, 1.4f, kDim, alpha);
			const Rgb stc = g.state == GoalInfo::kFailed ? kAlarm : (g.state == GoalInfo::kDone || g.required ? kMainLight : kDim);
			const float sw = SpacedWidth(c, L, a_stateText, 8.5f, 1.4f);
			Spaced(c, L, x + w - 10 - sw, y + 8, a_stateText, 8.5f, 1.4f, stc, alpha);
			float cx = x + 30;
			for (std::size_t i = 0; i < g.codes.size(); ++i) {
				const bool  hit = int(i) < g.matched;
				const bool  next = a_showNext && g.state == GoalInfo::kOpen && int(i) == g.matched;
				const float tw = TextW(c, L, g.codes[i], 15);
				if (next) c.Frame(L.X(cx - 3), L.Y(y + 25), L.S(tw + 6), L.S(22), 1, kWhite);
				Text(c, L, cx, y + 27, g.codes[i], 15, hit ? kMainLight : kInk, alpha);
				cx += tw + 9;
			}
		}
	}

	namespace
	{
		// the target view builds up when a target is found: texts decode from random signs, rows come one by one
		float Ramp(int a_age, int a_from, int a_len) { return std::clamp(float(a_age - a_from) / float(a_len), 0.0f, 1.0f); }

		// the options button: a cog in a small chamfered box at the right end of the button row
		void GearButton(Canvas& c, const Layout& L, bool a_sel, float a_in = 1.0f)
		{
			if (a_in <= 0) return;
			const float x = 560, y = 428, w = 36, h = 36, cx = x + w / 2, cy = y + h / 2;
			Draw::Chamfer(c, L, x, y, w, h, 8, a_sel ? kMain : kSlotFill, a_sel ? kWhite : kEdge, a_in);
			const Rgb col = a_sel ? kWhite : kMainLight;
			for (int i = 0; i < 8; ++i) {  // the teeth
				const float an = float(i) * 0.7854f + 0.39f;
				SmoothLine(c, L, cx + 6.5f * std::cos(an), cy + 6.5f * std::sin(an), cx + 10.5f * std::cos(an), cy + 10.5f * std::sin(an), 3.2f, col, a_in);
			}
			float px = 0, py = 0;
			for (int q = 0; q <= 32; ++q) {  // the wheel and its hole
				const float an = float(q) / 32 * 6.2832f, X = cx + 7.5f * std::cos(an), Y = cy + 7.5f * std::sin(an);
				if (q > 0) SmoothLine(c, L, px, py, X, Y, 2.0f, col, a_in);
				px = X, py = Y;
			}
			for (int q = 0; q <= 20; ++q) {
				const float an = float(q) / 20 * 6.2832f, X = cx + 2.8f * std::cos(an), Y = cy + 2.8f * std::sin(an);
				if (q > 0) SmoothLine(c, L, px, py, X, Y, 1.4f, col, a_in);
				px = X, py = Y;
			}
		}

		// a_p 0..1: how much of the text has settled; a few random signs run ahead of it, the rest is not there yet
		std::string Decode(const std::string& a_text, float a_p, int a_age, int a_salt)
		{
			if (a_p >= 1.0f) return a_text;
			if (a_p <= 0.0f) return {};
			std::vector<std::string> cps;  // the text's characters (UTF-8)
			for (std::size_t i = 0; i < a_text.size();) {
				const unsigned char b = static_cast<unsigned char>(a_text[i]);
				const std::size_t   n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : 4;
				cps.push_back(a_text.substr(i, n));
				i += n;
			}
			static const char kSigns[] = "0123456789ABCDEF#%/<>*+=";
			const int n = int(cps.size()), shown = int(a_p * float(n));
			std::string out;
			for (int i = 0; i < n && i < shown + 3; ++i) {
				if (i < shown || cps[std::size_t(i)] == " ") {
					out += cps[std::size_t(i)];
					continue;
				}
				const uint32_t h = uint32_t((i + 1) * 2654435761u) ^ uint32_t((a_age / 45 + a_salt * 7) * 40503u);
				out += kSigns[(h >> 7) % (sizeof(kSigns) - 1)];
			}
			return out;
		}

		// corner brackets that close in on a box, a scan line over it and a flash: the lock-on
		void LockOn(Canvas& c, const Layout& L, float x, float y, float w, float h, int age)
		{
			if (age < 0) return;
			const float t = std::min(1.0f, float(age) / 450.0f);
			const float ease = 1.0f - (1.0f - t) * (1.0f - t);
			const float gap = 26.0f * (1.0f - ease) + 5.0f;
			const float arm = 16.0f;
			const float alpha = age < 800 ? 1.0f : 0.45f;
			const Rgb   col = age < 800 ? kWhite : kEdge;
			const int   th = std::max(1, L.S(2));
			const float x0 = x - gap, y0 = y - gap, x1 = x + w + gap, y1 = y + h + gap;
			auto corner = [&](float cx, float cy, float dx, float dy) {
				const float hx = dx < 0 ? cx - arm : cx;
				const float vy = dy < 0 ? cy - arm : cy;
				c.Fill(L.X(hx), L.Y(cy) - (dy < 0 ? th : 0), L.S(arm), th, col, alpha);
				c.Fill(L.X(cx) - (dx < 0 ? th : 0), L.Y(vy), th, L.S(arm), col, alpha);
			};
			corner(x0, y0, 1, 1);
			corner(x1, y0, -1, 1);
			corner(x0, y1, 1, -1);
			corner(x1, y1, -1, -1);
			if (age < 700) {
				// a scan line runs over the box twice
				const float p = std::fmod(float(age) / 350.0f, 1.0f);
				const float sy = y + p * h;
				c.Fill(L.X(x), L.Y(sy), L.S(w), std::max(1, L.S(2)), kMainLight, 0.85f);
				c.Fill(L.X(x), L.Y(sy - 8), L.S(w), L.S(8), kMain, 0.25f);
			}
			if (age < 160) c.Fill(L.X(x), L.Y(y), L.S(w), L.S(h), kWhite, 0.18f * (1.0f - float(age) / 160.0f));
		}


		void Ring(Canvas& c, int cx, int cy, int r, Rgb col, float alpha, int stepDeg)
		{
			for (int a = 0; a < 360; a += stepDeg) {
				const float rad = float(a) * 0.0174533f;
				c.Dot(cx + int(float(r) * std::cos(rad)), cy + int(float(r) * std::sin(rad)), col, alpha);
			}
		}

		// the live search: a radar with a sweep, rings, a pulse and blips that light up when the sweep passes
		void BigRadar(Canvas& c, const Layout& L, float x, float y, float rr, int tMs)
		{
			const int cx = L.X(x), cy = L.Y(y), r = L.S(rr);
			for (int dy = -r; dy <= r; ++dy) {
				const int half = int(std::sqrt(float(r * r - dy * dy)));
				c.Fill(cx - half, cy + dy, half * 2, 1, kPanelFill, 0.85f);
			}
			Ring(c, cx, cy, r, kEdge, 1.0f, 1);
			Ring(c, cx, cy, r * 2 / 3, kEdgeDim, 1.0f, 2);
			Ring(c, cx, cy, r / 3, kEdgeDim, 1.0f, 3);
			c.Fill(cx - r, cy, r * 2, 1, kEdgeDim, 0.6f);
			c.Fill(cx, cy - r, 1, r * 2, kEdgeDim, 0.6f);
			for (int a = 0; a < 360; a += 15) {
				const float rad = float(a) * 0.0174533f;
				const int   len = a % 45 == 0 ? L.S(8) : L.S(4);
				for (int k = 0; k < len; ++k)
					c.Dot(cx + int(float(r + 2 + k) * std::cos(rad)), cy + int(float(r + 2 + k) * std::sin(rad)), kEdge);
			}
			// the pulse
			const int   pt = tMs % 1700;
			const float pr = float(pt) / 1700.0f;
			Ring(c, cx, cy, int(float(r) * pr), kMainLight, 0.55f * (1.0f - pr), 2);
			// the sweep with its trail
			const float sweep = float(tMs % 2200) / 2200.0f * 6.28319f;
			for (int k = 0; k < 36; ++k) {
				const float a = sweep - float(k) * 0.022f;
				const float al = (k == 0 ? 1.0f : 0.42f) * (1.0f - float(k) / 36.0f);
				const Rgb   col = k == 0 ? kWhite : kMain;
				for (int d = 0; d <= r; d += (k == 0 ? 1 : 2))
					c.Dot(cx + int(float(d) * std::cos(a)), cy + int(float(d) * std::sin(a)), col, al);
			}
			// blips: they glow where the sweep just passed, a new set every few turns
			const int set = tMs / 6600;
			for (int i = 0; i < 6; ++i) {
				const uint32_t hsh = uint32_t(set * 7919 + i * 104729) * 2654435761u;
				const float    ba = float(hsh % 6283) / 1000.0f;
				const float    bd = 0.25f + float((hsh >> 13) % 70) / 100.0f;
				float          since = sweep - ba;
				while (since < 0) since += 6.28319f;
				const float glow = std::max(0.0f, 1.0f - since / 2.2f);
				if (glow <= 0) continue;
				const int bx = cx + int(std::cos(ba) * bd * float(r)), by = cy + int(std::sin(ba) * bd * float(r));
				const int bs = std::max(2, L.S(4));
				c.Fill(bx - bs / 2, by - bs / 2, bs, bs, i == 0 ? kMainLight : kEdge, glow);
			}
			c.Fill(cx - L.S(3), cy - L.S(3), L.S(6), L.S(6), kMainLight);
		}

		// a small "live" mark: the search keeps running
		void LiveMark(Canvas& c, const Layout& L, float x, float y, int tMs, const std::string& a_text)
		{
			const float pulse = 0.5f + 0.5f * std::sin(float(tMs) / 160.0f);
			c.Fill(L.X(x), L.Y(y + 1), L.S(7), L.S(7), kMainLight, 0.35f + 0.65f * pulse);
			c.Frame(L.X(x - 3), L.Y(y - 2), L.S(13), L.S(13), 1, kEdge);
			Draw::Spaced(c, L, x + 16, y, a_text, 7.5f, 1.4f, kMainLight);
		}

		// a rotating sweep with a fading trail inside a ring
		void Radar(Canvas& c, int cx, int cy, int r, int tMs, Rgb col)
		{
			const float a0 = float(tMs % 1600) / 1600.0f * 6.28319f;
			for (int k = 0; k < 10; ++k) {
				const float a = a0 - float(k) * 0.09f;
				const float al = 1.0f - float(k) / 10.0f;
				for (int d = 0; d <= r; ++d)
					c.Dot(cx + int(float(d) * std::cos(a)), cy + int(float(d) * std::sin(a)), col, al);
			}
		}

		Canvas Begin(int w, int h, const HeadInfo& head, const Effects& fx, Layout& L)
		{
			Canvas c(w, h);
			L = MakeLayout(w, h);
			Draw::Background(c, L);
			Draw::Rails(c, L, fx.strength > 0 ? fx.tMs : 0);
			Draw::Header(c, L, head.micro1, head.micro2, head.target, head.chip, head.chipCol);
			return c;
		}

		// a_hackFx: scanlines and glitches, only once a hack runs
		Image Finish(Canvas& c, const Layout& L, const Prompts& prompts, const Effects& fx, bool a_hackFx)
		{
			if (a_hackFx) {
				Draw::Scanlines(c, L, fx.tMs, fx.strength);
				Draw::Glitch(c, L, fx.tMs, fx.strength);
			} else {
				// the scan lines over everything on every screen (panels and animations cover the background's own)
				Draw::ScanRows(c, L, 0, L.promptTop);
			}
			// the prompts stay clear of the effects, but keep the phone's scan lines
			c.Fill(0, L.promptTop - L.S(4), c.W(), c.H() - L.promptTop + L.S(4), kBg);
			Draw::ScanRows(c, L, L.promptTop - L.S(4), c.H());
			Draw::PromptBar(c, L, prompts);
			return c.Take();
		}
	}

	Image DrawOptions(const OptionsScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		Draw::Panel(c, L, 24, 62, 588, 428, s.panelTitle, s.panelRight);
		const float x = 40, rw = 556, rh = 54, gap = 6;
		float       y = 100;
		for (int i = 0; i < int(s.rows.size()); ++i, y += rh + gap) {
			const OptionRow& r = s.rows[std::size_t(i)];
			const bool       sel = i == s.selected;
			Draw::Chamfer(c, L, x, y, rw, rh, 8, sel ? kSlotFill : kRowFill, sel ? kEdge : kEdgeDim);
			c.Fill(L.X(x), L.Y(y), L.S(sel ? 5 : 3), L.S(rh), sel ? kMainLight : kEdgeDim);
			// the number strip and the label
			char num[8];
			std::snprintf(num, sizeof(num), "%02d", i + 1);
			Draw::Spaced(c, L, x + 16, y + 10, num, 8, 1.5f, sel ? kMainLight : kMicro);
			Draw::Text(c, L, x + 42, y + 8, c.Fit(r.label, L.F(15), L.S(300)), 15, sel ? kHeadInk : kInk);
			Draw::Text(c, L, x + 42, y + 30, c.Fit(r.sub, L.F(11), L.S(300)), 11, kDim);
			const float xr = x + rw - 16;
			if (r.isSwitch) {
				// two segments: AN | AUS, the active one filled
				const float sw = 54, sh = 24, sy = y + (rh - sh) / 2;
				for (int k = 0; k < 2; ++k) {
					const float sx = xr - (2 - k) * sw;
					const bool  on = (k == 0) == (r.value == 0);
					const Rgb   fill = on ? (k == 0 ? kMain : kUsed) : kPanelFill;
					Draw::Chamfer(c, L, sx, sy, sw - 2, sh, 5, fill, on ? (sel ? kWhite : kEdge) : kEdgeDim);
					const std::string& t = r.values[std::size_t(k)];
					const float tw = Draw::SpacedWidth(c, L, t, 9, 1.5f);
					Draw::Spaced(c, L, sx + (sw - 2 - tw) / 2, sy + 7, t, 9, 1.5f, on ? kWhite : kMicro);
				}
			} else {
				// ‹ value ›, and under it one dot per option
				const std::string& t = r.values[std::size_t(r.value)];
				const float        tw = Draw::SpacedWidth(c, L, t, 10, 1.5f);
				const float        boxW = 170, bx = xr - boxW, by = y + 9;
				Draw::Chamfer(c, L, bx, by, boxW, 24, 5, sel ? kMain : kPanelFill, sel ? kWhite : kEdgeDim, sel ? 0.55f : 1.0f);
				Draw::Text(c, L, bx + 8, by + 3, "‹", 14, sel ? kWhite : kMicro);
				Draw::Right(c, L, xr - 8, by + 3, "›", 14, sel ? kWhite : kMicro);
				Draw::Spaced(c, L, bx + (boxW - tw) / 2, by + 7, t, 10, 1.5f, sel ? kWhite : kMainLight);
				const int   n = int(r.values.size());
				const float dw = 14, dx = bx + (boxW - float(n) * dw) / 2;
				for (int k = 0; k < n; ++k)
					c.Fill(L.X(dx + float(k) * dw + 3), L.Y(by + 31), L.S(8), L.S(3), k == r.value ? kMainLight : kEdgeDim);
			}
		}
		Draw::Spaced(c, L, 44, 452, s.footer, 7.5f, 1, kMicro);
		LiveMark(c, L, 44, 474, s.fx.tMs, s.live);
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, false);
	}

	Image DrawTarget(const TargetScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		Draw::Panel(c, L, 24, 62, 588, 428, s.panelTitle, s.panelRight);
		// the target card
		Draw::Chamfer(c, L, 40, 102, 556, 58, 10, kRowFill, kMain, 0.95f);
		c.Fill(L.X(40), L.Y(102), L.S(3), L.S(58), kEdge);
		Draw::Chamfer(c, L, 54, 113, 36, 36, 6, kPanelFill, kEdge);
		// a lock symbol: body and shackle
		c.Frame(L.X(63), L.Y(130), L.S(18), L.S(12), std::max(1, L.S(2)), kMainLight);
		c.Frame(L.X(66), L.Y(121), L.S(12), L.S(10), std::max(1, L.S(2)), kMainLight);
		c.Fill(L.X(70), L.Y(134), L.S(3), L.S(4), kMainLight);
		// the build-up after the lock-on (all at once when there is no fresh lock)
		const int a = s.lockAge < 0 ? 100000 : s.lockAge;
		Draw::Text(c, L, 104, 113, Decode(c.Fit(s.name, L.F(17), L.S(470)), Ramp(a, 80, 520), a, 1), 17, kInk);
		Draw::Spaced(c, L, 104, 137, Decode(s.sub, Ramp(a, 260, 380), a, 2), 8, 1, kDim);
		LockOn(c, L, 40, 102, 556, 58, s.lockAge);
		// left: the rows, one after the other; each lights up, its line runs out and the value decodes
		float y = 176;
		int   i = 0;
		for (const auto& [k, v] : s.rows) {
			const int start = 380 + i * 120;
			++i;
			if (a >= start) {
				const float lit = 1.0f - Ramp(a, start, 260);
				if (lit > 0) c.Fill(L.X(44), L.Y(y - 4), L.S(276 * Ramp(a, start, 160)), L.S(28), kMain, 0.35f * lit);
				Draw::Spaced(c, L, 44, y + 3, Decode(k, Ramp(a, start, 160), a, 10 + i), 7.5f, 1.4f, kDim);
				Draw::Text(c, L, 128, y, Decode(c.Fit(v, L.F(13.5f), L.S(192)), Ramp(a, start + 90, 380), a, 30 + i), 13.5f, kInk);
				c.Fill(L.X(44), L.Y(y + 24), L.S(276 * Ramp(a, start, 300)), 1, kEdgeDim, 0.6f);
			}
			y += 33;
		}
		// right: the object as a turning wireframe; the frame opens from its middle, then the model builds
		{
			const float bx = 334, by = 172, bw = 262, bh = 240;
			const float open = 1.0f, ease = 1.0f;  // the frame is already there from the scan screen: only the model builds
			if (open > 0) {
				const float fh = std::max(2.0f, bh * ease), fy = by + (bh - fh) / 2;
				Draw::Chamfer(c, L, bx, fy, bw, fh, std::min(10.0f, fh / 2), kPanelFill, open < 1 ? kMainLight : kEdgeDim, 0.9f);
			}
			const int th = std::max(1, L.S(1.5f));
			const float spread = 1.0f - ease;  // the corner marks fly out to the corners
			for (int cx = 0; cx < 2; ++cx)
				for (int cy = 0; cy < 2; ++cy) {
					const float px0 = cx ? bx + bw - 6 : bx + 6, py0 = cy ? by + bh - 6 : by + 6;
					const float px = px0 + (bx + bw / 2 - px0) * spread * 0.6f, py = py0 + (by + bh / 2 - py0) * spread;
					c.Fill(L.X(cx ? px - 12 : px), L.Y(py), L.S(12), th, open < 1 ? kWhite : kEdge);
					c.Fill(L.X(px), L.Y(cy ? py - 12 : py), th, L.S(12), open < 1 ? kWhite : kEdge);
				}
			if (open >= 1) {
				const float angle = 25.0f + float(s.fx.tMs) * 0.02f;
				Draw::Spaced(c, L, bx + 14, by + 12, Decode(s.modelTitle, Ramp(a, 100, 300), a, 3), 7, 1.4f, kMainLight);
				char deg[16];
				std::snprintf(deg, sizeof(deg), "%03d°", int(std::fmod(angle, 360.0f)));
				if (a >= 500) Draw::Spaced(c, L, bx + bw - 14 - Draw::SpacedWidth(c, L, deg, 7, 1), by + 12, deg, 7, 1, kMicro);
				float size[3] = { s.size[0], s.size[1], s.size[2] };
				if (size[0] <= 0 || size[1] <= 0 || size[2] <= 0) DefaultSize(s.kind, size);
				const int wa = a - 150;  // the model's own age
				DrawWire(c, L, s.kind, size, s.round, bx, by + 14, bw, bh - 40, angle, float(wa) / 1200.0f, wa < 1300 ? float(wa) / 1300.0f : -1.0f);
				const std::string st = Decode(s.sizeText, Ramp(a, 1400, 350), a, 4);
				Draw::Spaced(c, L, bx + bw / 2 - Draw::SpacedWidth(c, L, s.sizeText, 7.5f, 1.2f) / 2, by + bh - 20, st, 7.5f, 1.2f, kDim);
			}
		}
		if (!s.warn.empty() && a >= 380 + i * 120)
			Draw::Text(c, L, 44, y + 4, Decode(c.Fit(s.warn, L.F(13), L.S(548)), Ramp(a, 380 + i * 120, 300), a, 5), 13, kAlarm);
		// the buttons slide in last
		float bx = 44;
		for (int b = 0; b < 2; ++b) {
			const std::string& txt = b == 0 ? s.button : s.button2;
			if (txt.empty()) continue;
			const float in = Ramp(a, 1250 + b * 130, 220);
			if (in <= 0) continue;
			const float ease = 1.0f - (1.0f - in) * (1.0f - in);
			const bool  sel = s.selected == b;
			const bool  off = b == 0 && s.buttonOff;
			const float bw = Draw::SpacedWidth(c, L, txt, 12, 1.5f) + 32;
			const float x = bx - 24 * (1.0f - ease);
			Draw::Chamfer(c, L, x, 428, bw, 36, 8, sel ? kMain : kSlotFill, sel ? kWhite : kEdge, ease);
			Draw::Spaced(c, L, x + 16, 438, Decode(txt, Ramp(a, 1250 + b * 130, 260), a, 6 + b), 12, 1.5f, off ? kDim : (sel ? kWhite : kMainLight), ease);
			bx += bw + 14;
		}
		GearButton(c, L, s.selected == 2, Ramp(a, 1450, 220));  // slides in after the other buttons
		LiveMark(c, L, 44, 474, s.fx.tMs, s.live);
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, false);
	}

	namespace
	{
		// ---- the scanner's echo: the surroundings as a spectrum (never a find: that is the target view's job) ----
		float Noise(int a_bin, int a_seed)
		{
			const uint32_t h = uint32_t(a_bin * 2654435761u) ^ uint32_t(a_seed * 40503u + 0x9E37u);
			return float((h >> 9) % 1000) / 1000.0f;
		}

		// the spectrum at u (0..1 across 2..8 GHz): a noise floor and one peak per kind of object, never full.
		// a_excite 0: nothing aimed at, a calm and low picture; 1: an object in the line of sight (nothing to hack
		// there) rings loud in its band, pulses, jitters and throws an overtone
		float Spectrum(const Ambient& a, float u, int a_bin, int a_seed, float a_excite, int a_tMs)
		{
			const float e = std::clamp(a_excite, 0.0f, 1.0f);
			float       v = 0.03f + 0.04f * Noise(a_bin, a_seed) + e * 0.07f * Noise(a_bin + 77, a_seed);
			const float gain = 0.4f + 0.25f * e;  // the surroundings: soft while nothing is aimed at
			for (int b = 0; b < kBands; ++b) {
				if (a.strength[b] < 0.01f) continue;
				const float c = (float(b) + 0.5f) / float(kBands) + a.bearing[b] * 0.035f, w = 0.036f;
				const float flick = 0.85f + 0.15f * Noise(b * 31 + a_bin, a_seed / 2);
				v += a.strength[b] * gain * std::exp(-((u - c) / w) * ((u - c) / w)) * flick;
			}
			if (a.aimed >= 0 && e > 0.01f) {
				const float near = std::clamp(1.2f - a.aimedDist / 3.5f, 0.45f, 1.0f);
				const float pulse = 0.62f + 0.18f * std::sin(float(a_tMs) * 0.011f) + 0.14f * Noise(a_bin, a_seed * 3 + 5);
				const float c = (float(a.aimed) + 0.5f) / float(kBands) + 0.012f * std::sin(float(a_tMs) * 0.007f), w = 0.05f;
				v += e * near * pulse * std::exp(-((u - c) / w) * ((u - c) / w));
				const float c2 = std::fmod(c + 0.33f, 1.0f);  // an overtone
				v += e * near * pulse * 0.35f * std::exp(-((u - c2) / 0.03f) * ((u - c2) / 0.03f));
			}
			return std::min(v, 0.9f);
		}

		// the strongest echo: its band, or -1 if all is quiet
		int Strongest(const Ambient& a)
		{
			int   best = -1;
			float bv = 0.08f;
			for (int b = 0; b < kBands; ++b)
				if (a.strength[b] > bv) bv = a.strength[b], best = b;
			return best;
		}
		int Marked(const MessageScene& s) { return s.amb.aimed >= 0 && s.excite > 0.3f ? s.amb.aimed : Strongest(s.amb); }
		float BandU(const Ambient& a, int b) { return std::clamp((float(b) + 0.5f) / float(kBands) + a.bearing[b] * 0.035f, 0.0f, 1.0f); }

		void EchoLabel(Canvas& c, const Layout& L, const MessageScene& s, float bx, float by, float bw, float bh, int t)
		{
			const bool  aimed = s.amb.aimed >= 0 && s.amb.aimed < int(s.bandNames.size()) && s.excite > 0.3f;
			const int   b = aimed ? s.amb.aimed : Strongest(s.amb);
			std::string text = s.noEcho + " · " + s.noLock;
			if (b >= 0 && b < int(s.bandNames.size())) {
				char ghz[16];
				std::snprintf(ghz, sizeof(ghz), "%.1f GHZ", 2.0f + BandU(s.amb, b) * 6.0f);
				if (s.noLock.rfind("KEIN", 0) == 0) std::replace(ghz, ghz + std::strlen(ghz), '.', ',');  // German
				text = aimed ? s.bandNames[std::size_t(b)] + " · " + s.invalid : s.bandNames[std::size_t(b)] + " " + ghz + " · " + s.noLock;
			}
			const bool warn = (b == kBandLockedFar && !aimed && (t / 220) % 2 == 0) || (aimed && (t / 300) % 2 == 0);
			Draw::Spaced(c, L, bx + bw / 2 - Draw::SpacedWidth(c, L, text, 7.5f, 1.2f) / 2, by + bh - 20, text, 7.5f, 1.2f, warn ? kAlarm : (aimed ? kGold : kDim));
		}

		void EchoSpectrum(Canvas& c, const Layout& L, const MessageScene& s, float bx, float by, float bw, float bh, int t)
		{
			const float x0 = bx + 16, x1 = bx + bw - 16, y0 = by + 30, y1 = by + bh - 32;
			for (int g = 0; g <= 4; ++g) c.Fill(L.X(x0), L.Y(y0 + (y1 - y0) * float(g) / 4), L.S(x1 - x0), 1, kEdgeDim, 0.7f);
			for (int g = 0; g <= 8; ++g) c.Fill(L.X(x0 + (x1 - x0) * float(g) / 8), L.Y(y0), 1, L.S(y1 - y0), kEdgeDim, 0.4f);
			const int n = 36;
			for (int i = 0; i < n; ++i) {
				const float u = float(i) / float(n - 1), v = Spectrum(s.amb, u, i, t / 90, s.excite, t);
				const float x = x0 + (x1 - x0) * u, h = (y1 - y0) * 0.9f * v;
				c.Fill(L.X(x - 2), L.Y(y1 - h), L.S(4), L.S(h), kMain, 0.85f);
				c.Fill(L.X(x - 2), L.Y(y1 - h), L.S(4), L.S(1.2f), kMainLight);
			}
			// the oscilloscope: it swings where the spectrum is strong
			float px = 0, py = 0;
			for (int q = 0; q <= 120; ++q) {
				const float u = float(q) / 120, amp = Spectrum(s.amb, u, q / 3, t / 90, s.excite, t) - 0.05f;
				const float sp = 0.008f + 0.014f * s.excite;
				const float y = (y0 + y1) / 2 - (26 + 22 * s.excite) * amp * std::sin(u * 46 + float(t) * sp) - (1.5f + 3 * s.excite) * std::sin(u * 90 + float(t) * sp * 1.7f);
				const float x = x0 + (x1 - x0) * u;
				if (q > 0) SmoothLine(c, L, px, py, x, y, 1.2f, kWhite, 0.85f);
				px = x, py = y;
			}
			if (const int b = Marked(s); b >= 0) {
				const float x = x0 + (x1 - x0) * BandU(s.amb, b);
				c.Fill(L.X(x), L.Y(y0), 1, L.S(y1 - y0), kAlarm, 0.7f);
			}
			EchoLabel(c, L, s, bx, by, bw, bh, t);
		}

		void EchoWaterfall(Canvas& c, const Layout& L, const MessageScene& s, float bx, float by, float bw, float bh, int t)
		{
			const float x0 = bx + 16, x1 = bx + bw - 16, y0 = by + 30, y1 = by + bh - 32, rh = 3;
			const int   n = 44, rows = int((y1 - y0) / rh);
			const int   have = int(s.ambHist.size());
			for (int r = 0; r < rows && r < have; ++r) {
				const Ambient& a = s.ambHist[std::size_t(have - 1 - r)];  // the newest on top
				const int      seed = s.ambRows - r;
				const float    y = y0 + float(r) * rh;
				for (int i = 0; i < n; ++i) {
					const float u = float(i) / float(n - 1), v = Spectrum(a, u, i, seed, a.aimed >= 0 ? 1.0f : 0.0f, seed * 90);
					const float x = x0 + (x1 - x0) * float(i) / float(n);
					const Rgb   col = v > 0.7f ? kWhite : (v > 0.4f ? kMainLight : kMain);
					c.Fill(L.X(x), L.Y(y), L.S((x1 - x0) / float(n) - 0.5f), L.S(rh - 0.6f), col, std::clamp(0.15f + v, 0.0f, 1.0f));
				}
			}
			if (const int b = Marked(s); b >= 0) {
				const float x = x0 + (x1 - x0) * BandU(s.amb, b);
				c.Fill(L.X(x), L.Y(y0), 1, L.S(y1 - y0), kAlarm, 0.75f);
				c.Frame(L.X(x - 8), L.Y(y0 - 2), L.S(16), L.S(9), 1, kAlarm);
			}
			EchoLabel(c, L, s, bx, by, bw, bh, t);
		}

		void EchoRing(Canvas& c, const Layout& L, const MessageScene& s, float bx, float by, float bw, float bh, int t)
		{
			const float cx = bx + bw / 2, cy = by + bh / 2 - 4, R = 44;
			const float spin = float(t) * (0.0003f + 0.0009f * s.excite);
			const int   n = 64;
			for (int i = 0; i < n; ++i) {
				const float u = float(i) / float(n), a = u * 6.2832f + spin, v = Spectrum(s.amb, u, i, t / 90, s.excite, t);
				const float r1 = R + 5 + 46 * v;
				SmoothLine(c, L, cx + R * std::cos(a), cy + R * std::sin(a), cx + r1 * std::cos(a), cy + r1 * std::sin(a), 2.0f,
					v > 0.55f ? kMainLight : kEdge, 0.5f + 0.5f * std::min(1.0f, v * 1.4f));
			}
			// the inner wave: it shakes with all the echo together
			float total = 0;
			for (float v : s.amb.strength) total += v;
			total = std::min(1.0f, total / 3);
			float px = 0, py = 0;
			for (int q = 0; q <= 120; ++q) {
				const float a = float(q) / 120 * 6.2832f;
				const float r = R - 10 + (1.5f + 4 * total + 7 * s.excite) * std::sin(a * 7 + float(t) * (0.012f + 0.02f * s.excite)) + (1 + 3 * s.excite) * std::sin(a * 13 - float(t) * 0.018f);
				const float x = cx + r * std::cos(a), y = cy + r * std::sin(a);
				if (q > 0) SmoothLine(c, L, px, py, x, y, 1.1f, kWhite, 0.85f);
				px = x, py = y;
			}
			for (int q = 0; q < 48; ++q) {
				const float a = float(q) / 48 * 6.2832f;
				c.Fill(L.X(cx + (R - 24) * std::cos(a)), L.Y(cy + (R - 24) * std::sin(a)), L.S(1.2f), L.S(1.2f), kEdgeDim);
			}
			if (const int b = Marked(s); b >= 0) {
				const float a = BandU(s.amb, b) * 6.2832f + spin;
				SmoothLine(c, L, cx, cy, cx + (R + 54) * std::cos(a), cy + (R + 54) * std::sin(a), 1.0f, kAlarm, 0.75f);
			}
			c.Fill(L.X(cx - 2), L.Y(cy - 2), L.S(4), L.S(4), kWhite);
			EchoLabel(c, L, s, bx, by, bw, bh, t);
		}

		// the running search: the card on top and the model box on the right sit where the target view has them, so a
		// found target just builds into them. The screen opens with an animation (s.openAge).
		Image DrawScan(const MessageScene& s, int w, int h)
		{
			Layout     L;
			Canvas     c = Begin(w, h, s.head, s.fx, L);
			const bool lost = s.lostAge >= 0 && s.lostAge < kLostMs + 1200;  // a target was just lost: the frame stays
			const int  a = lost ? std::min(s.openAge < 0 ? 100000 : s.openAge, 420 + s.lostAge) : (s.openAge < 0 ? 100000 : s.openAge);
			const int  t = s.fx.tMs;
			// the panel unfolds downwards from its title bar, a bright edge in front
			const float unfold = Ramp(a, 0, 420), ue = 1.0f - (1.0f - unfold) * (1.0f - unfold);
			const float edge = 62 + 30 + (428 - 30) * ue;
			c.Clip(0, L.Y(edge));
			const bool lostNow = s.lostAge >= 0 && s.lostAge < kLostMs;
			Draw::Panel(c, L, 24, 62, 588, 428, lostNow ? s.lostTitle : s.panelTitle, lostNow ? s.lostLabel : Decode(s.panelRight, Ramp(a, 200, 300), a, 9));
			// the card: icon, title, one line of help
			const float card = lost ? 1.0f : Ramp(a, 250, 250);
			if (card > 0) {
				Draw::Chamfer(c, L, 40, 102, 556 * (0.3f + 0.7f * card), 58, 10, kRowFill, kMain, 0.95f);
				c.Fill(L.X(40), L.Y(102), L.S(3), L.S(58), kEdge);
			}
			if (card >= 1) {
				Draw::Chamfer(c, L, 54, 113, 36, 36, 6, kPanelFill, kEdge);
				const int cx = L.X(72), cy = L.Y(131), r = L.S(11);
				for (int d = 0; d < 360; d += 3) {
					const float rad = float(d) * 0.0174533f;
					c.Dot(cx + int(float(r) * std::cos(rad)), cy + int(float(r) * std::sin(rad)), kMainLight);
					c.Dot(cx + int(float(r) * 0.35f * std::cos(rad)), cy + int(float(r) * 0.35f * std::sin(rad)), kMainLight);
				}
				Radar(c, cx, cy, r, t, kWhite);
			}
			Draw::Text(c, L, 104, 113, Decode(c.Fit(s.title, L.F(17), L.S(470)), Ramp(a, 420, 420), a, 1), 17, kInk);
			Draw::Text(c, L, 104, 139, Decode(c.Fit(s.text, L.F(11), L.S(480)), Ramp(a, 560, 500), a, 2), 11, kDim);
			LockOn(c, L, 40, 102, 556, 58, s.lockAge);

			// left: the status, a readout that keeps changing, the notes
			float y = 182;
			if (a >= 650) {
				const int   dots = (t / 350) % 4;
				std::string label = Decode(s.scanLabel, Ramp(a, 650, 250), a, 3);
				if (a >= 900)
					for (int i = 0; i < dots; ++i) label += " .";
				Draw::Spaced(c, L, 48, y, label, 9.5f, 2, kMainLight);
				const float bw = 266 * Ramp(a, 700, 300);
				c.Fill(L.X(48), L.Y(y + 18), L.S(bw), L.S(4), kEdgeDim, 0.6f);
				if (a >= 1000) {
					const float ph = float(t % 1500) / 1500.0f;
					c.Fill(L.X(48 + (266 - 70) * (ph < 0.5f ? ph * 2 : 2 - ph * 2)), L.Y(y + 18), L.S(70), L.S(4), kMainLight);
				}
			}
			y += 40;
			for (int i = 0; i < 4; ++i) {
				const int start = 800 + i * 90;
				if (a >= start) {
					const uint32_t hsh = uint32_t((t / 260 + i * 31) * 2654435761u);
					char           buf[64];
					std::snprintf(buf, sizeof(buf), "0x%04X  %02u.%01u M  %s", unsigned(hsh >> 16), (hsh >> 8) % 5, (hsh >> 4) % 10,
						i == 0 ? "..." : (hsh % 7 == 0 ? "ECHO" : "---"));
					Draw::Text(c, L, 48, y, Decode(buf, Ramp(a, start, 200), a, 20 + i), 10.5f, i == 0 ? kInk : kMicro);
				}
				y += 17;
			}
			y += 10;
			int n = 0;
			for (const auto& line : s.lines) {
				const int start = 1100 + n * 120;
				++n;
				if (a >= start) {
					c.Fill(L.X(48), L.Y(y + 7), L.S(5), L.S(5), kEdge);
					Draw::Text(c, L, 62, y, Decode(c.Fit(line, L.F(13), L.S(256)), Ramp(a, start, 300), a, 30 + n), 13, kInk);
				}
				y += 24;
			}

			// right: the model box searches: ghosts of a door, a container and a terminal build, turn and fade in turn
			{
				const float bx = 334, by = 172, bw = 262, bh = 240;
				const float open = lost ? 1.0f : Ramp(a, 500, 300), ease = 1.0f - (1.0f - open) * (1.0f - open);
				if (open > 0) {
					const float fh = std::max(2.0f, bh * ease), fy = by + (bh - fh) / 2;
					Draw::Chamfer(c, L, bx, fy, bw, fh, std::min(10.0f, fh / 2), kPanelFill, open < 1 ? kMainLight : kEdgeDim, 0.9f);
				}
				const int   th = std::max(1, L.S(1.5f));
				const float spread = 1.0f - ease;
				for (int cx = 0; cx < 2 && open > 0; ++cx)
					for (int cy = 0; cy < 2; ++cy) {
						const float px0 = cx ? bx + bw - 6 : bx + 6, py0 = cy ? by + bh - 6 : by + 6;
						const float px = px0 + (bx + bw / 2 - px0) * spread * 0.6f, py = py0 + (by + bh / 2 - py0) * spread;
						c.Fill(L.X(cx ? px - 12 : px), L.Y(py), L.S(12), th, open < 1 ? kWhite : kEdge);
						c.Fill(L.X(px), L.Y(cy ? py - 12 : py), th, L.S(12), open < 1 ? kWhite : kEdge);
					}
				if (open >= 1) {
					const int   sa = lost ? s.lostAge - kLostMs : (a >= 100000 ? t : a - 800);  // the search's own clock
					const float angle = 25.0f + float(t) * 0.03f;
					if (lostNow) {
						// the lost target's model breaks up: its edges go, slices jump aside, red flicker
						const float k = float(s.lostAge) / float(kLostMs);
						float size[3] = { s.lostSize[0], s.lostSize[1], s.lostSize[2] };
						if (size[0] <= 0 || size[1] <= 0 || size[2] <= 0) DefaultSize(s.lostKind, size);
						DrawWire(c, L, s.lostKind, size, s.lostRound, bx, by + 14, bw, bh - 40, 25.0f + float(t) * 0.02f, 1.0f - k * 1.15f, -1.0f);
						const float ix = bx + 2, iy = by + 24, iw = bw - 4, ih = bh - 52;
						for (int i = 0; i < 7; ++i) {
							const uint32_t hh = uint32_t((t / 60 + i * 131) * 2654435761u);
							const float    sy = iy + float(hh % 1000) / 1000.0f * ih, sh = 2 + float((hh >> 10) % 9);
							c.Fill(L.X(ix), L.Y(sy), L.S(iw), L.S(sh), (hh >> 20) % 3 == 0 ? kAlarm : kPanelFill, (hh >> 20) % 3 == 0 ? 0.25f * (1 - k) + 0.1f : 0.8f);
						}
						c.Fill(L.X(ix), L.Y(iy), L.S(iw), L.S(ih), kPanelFill, std::min(0.9f, k * k));
						Draw::Spaced(c, L, bx + 14, by + 12, s.lostLabel, 7, 1.4f, kAlarm);
						const std::string& sl = s.lostSignal;
						Draw::Spaced(c, L, bx + bw / 2 - Draw::SpacedWidth(c, L, sl, 7.5f, 1.2f) / 2, by + bh - 20, sl, 7.5f, 1.2f, (t / 150) % 2 == 0 ? kAlarm : kDim);
					} else
					Draw::Spaced(c, L, bx + 14, by + 12, Decode(s.modelTitle, lost ? Ramp(s.lostAge, kLostMs, 300) : Ramp(a, 800, 300), lost ? s.lostAge : a, 4), 7, 1.4f, kMainLight);
					char deg[16];
					std::snprintf(deg, sizeof(deg), "%03d°", int(std::fmod(angle, 360.0f)));
					if (!lostNow) Draw::Spaced(c, L, bx + bw - 14 - Draw::SpacedWidth(c, L, deg, 7, 1), by + 12, deg, 7, 1, kMicro);
					if (lostNow) {
					} else if (sa >= 0 && s.scanStyle > 0) {
						if (s.scanStyle == 1) EchoSpectrum(c, L, s, bx, by, bw, bh, t);
						else if (s.scanStyle == 2) EchoWaterfall(c, L, s, bx, by, bw, bh, t);
						else EchoRing(c, L, s, bx, by, bw, bh, t);
					} else if (sa >= 0 && !s.patterns.empty()) {
						constexpr int kCycle = 2600;
						const int     k = (std::max(0, sa) / kCycle) % 3;
						const float   p = float(std::max(0, sa) % kCycle) / float(kCycle);
						static const Kind kKinds[3] = { Kind::kDoor, Kind::kContainer, Kind::kTerminal };
						float size[3];
						DefaultSize(kKinds[k], size);
						const float ix = bx + 2, iy = by + 24, iw = bw - 4, ih = bh - 52;
						DrawWire(c, L, kKinds[k], size, false, bx, by + 14, bw, bh - 40, angle, p / 0.45f, p < 0.6f ? p / 0.6f : -1.0f);
						// a ghost: dimmed, and it dissolves at the end of its turn
						const float fade = 0.5f + 0.5f * Ramp(int(p * 1000), 720, 280);
						c.Fill(L.X(ix), L.Y(iy), L.S(iw), L.S(ih), kPanelFill, std::min(0.92f, fade));
						// static: a few flickering points
						for (int i = 0; i < 26; ++i) {
							const uint32_t hh = uint32_t((t / 90 + i * 977) * 2654435761u);
							c.Fill(L.X(ix + float(hh % 1000) / 1000.0f * iw), L.Y(iy + float((hh >> 10) % 1000) / 1000.0f * ih), L.S(1.5f), L.S(1.5f),
								kMainLight, 0.25f + float((hh >> 20) % 50) / 100.0f);
						}
						// what is being tried, and that nothing matches
						const std::string& pat = s.patterns[std::size_t(k) % s.patterns.size()];
						const std::string  line = Decode(pat, Ramp(int(p * 1000), 0, 250), sa, 40 + k);
						Draw::Spaced(c, L, bx + bw / 2 - Draw::SpacedWidth(c, L, pat, 7.5f, 1.2f) / 2, by + bh - 20, line, 7.5f, 1.2f,
							p > 0.75f && (t / 160) % 2 == 0 ? kAlarm : kDim);
					}
				}
			}
			// a beam that runs down over the panel
			if (a >= 1200) {
				const float by = 100 + float(t % 2400) / 2400.0f * 380.0f;
				for (int k = 0; k < 10; ++k) c.Fill(L.X(26), L.Y(by - float(k) * 3), L.S(584), L.S(3), kMain, 0.10f * (1.0f - float(k) / 10.0f));
				c.Fill(L.X(26), L.Y(by), L.S(584), 1, kMainLight, 0.55f);
			}
			if (s.gear) GearButton(c, L, s.gearSel, lost ? 1.0f : Ramp(a, 1300, 250));
			if (a >= 1300 || lost) LiveMark(c, L, 44, 474, t, s.live);
			if (a >= 1300 || lost) Draw::SignalBars(c, L, 600, 480, t);
			c.NoClip();
			// the unfolding edge
			if (unfold < 1) {
				c.Fill(L.X(24), L.Y(edge) - 1, L.S(588), std::max(2, L.S(2)), kWhite, 0.9f);
				c.Fill(L.X(24), L.Y(edge - 14), L.S(588), L.S(14), kMain, 0.25f);
			}
			return Finish(c, L, s.prompts, s.fx, false);
		}
	}

	Image DrawMessage(const MessageScene& s, int w, int h)
	{
		if (s.scanning && !s.patterns.empty()) return DrawScan(s, w, h);
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		Draw::Panel(c, L, 24, 62, 588, 428, s.panelTitle, "");
		const Rgb accent = s.bad ? kAlarm : kMainLight;
		// a frame with a mark: an X (bad) or a ring (nothing found)
		Draw::Chamfer(c, L, 44, 108, 52, 52, 8, kPanelFill, s.bad ? Rgb{ 214, 66, 120 } : kEdge);
		const int cx = L.X(70), cy = L.Y(134), r = L.S(12);
		for (int d = -r; d <= r; ++d) {
			if (s.bad) {
				c.Fill(cx + d, cy + d, std::max(1, L.S(2)), std::max(1, L.S(2)), accent);
				c.Fill(cx + d, cy - d, std::max(1, L.S(2)), std::max(1, L.S(2)), accent);
			}
		}
		if (!s.bad) {
			for (int a = 0; a < 360; a += 3) {
				const float rad = float(a) * 0.0174533f;
				c.Dot(cx + int(float(r) * std::cos(rad)), cy + int(float(r) * std::sin(rad)), accent);
				c.Dot(cx + int(float(r) * 0.35f * std::cos(rad)), cy + int(float(r) * 0.35f * std::sin(rad)), accent);
			}
			if (s.scanning) Radar(c, cx, cy, r, s.fx.tMs, kWhite);
		}
		LockOn(c, L, 44, 108, 52, 52, s.lockAge);
		const float textW = s.scanning ? 300.0f : 480.0f;
		Draw::Text(c, L, 112, 110, c.Fit(s.title, L.F(20), L.S(textW)), 20, kInk);
		float y = 140;
		for (const auto& line : c.Wrap(s.text, L.F(13), L.S(textW), 5)) {
			Draw::Text(c, L, 112, y, line, 13, kDim);
			y += 19;
		}
		y = std::max(y + 18, 200.0f);
		if (s.scanning) {
			// the status: a label with running dots and a bar that keeps sweeping
			const int   dots = (s.fx.tMs / 350) % 4;
			std::string label = s.scanLabel;
			for (int i = 0; i < dots; ++i) label += " .";
			Draw::Spaced(c, L, 48, y, label, 9.5f, 2, kMainLight);
			c.Fill(L.X(48), L.Y(y + 18), L.S(360), L.S(4), kEdgeDim, 0.6f);
			const float ph = float(s.fx.tMs % 1500) / 1500.0f;
			const float bx = 48 + (360 - 90) * (ph < 0.5f ? ph * 2 : 2 - ph * 2);
			c.Fill(L.X(bx), L.Y(y + 18), L.S(90), L.S(4), kMainLight);
			y += 40;
			// a readout that keeps changing
			for (int i = 0; i < 4; ++i) {
				const uint32_t hsh = uint32_t((s.fx.tMs / 260 + i * 31) * 2654435761u);
				char           buf[64];
				std::snprintf(buf, sizeof(buf), "0x%04X  %02u.%01u M  %s", unsigned(hsh >> 16), (hsh >> 8) % 5, (hsh >> 4) % 10,
					i == 0 ? "..." : (hsh % 7 == 0 ? "ECHO" : "---"));
				Draw::Text(c, L, 48, y, buf, 10.5f, i == 0 ? kInk : kMicro);
				y += 17;
			}
			y += 8;
		}
		for (const auto& line : s.lines) {
			c.Fill(L.X(48), L.Y(y + 7), L.S(5), L.S(5), kEdge);
			Draw::Text(c, L, 62, y, c.Fit(line, L.F(13), L.S(s.scanning ? 340.0f : 530.0f)), 13, kInk);
			y += 24;
		}
		if (s.scanning) {
			BigRadar(c, L, 500, 300, 92, s.fx.tMs);
			// a beam that runs down over the panel
			const float by = 100 + float(s.fx.tMs % 2400) / 2400.0f * 380.0f;
			for (int k = 0; k < 10; ++k) c.Fill(L.X(26), L.Y(by - float(k) * 3), L.S(584), L.S(3), kMain, 0.10f * (1.0f - float(k) / 10.0f));
			c.Fill(L.X(26), L.Y(by), L.S(584), 1, kMainLight, 0.55f);
		}
		if (s.gear) GearButton(c, L, s.gearSel);
		LiveMark(c, L, 44, 474, s.fx.tMs, s.live);
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, false);
	}

	Image DrawPlay(const PlayScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		const bool connecting = s.intro && s.fx.tMs < Draw::kIntroMs;
		const int  buildT = s.fx.tMs - Draw::kIntroMs;
		if (s.paint && !connecting) {
			// while the screen builds, the parts not there yet show the background
			Image base;
			if (s.intro) {
				base = c.Mut();
				Draw::SetRevealBase(&base);
			}
			s.paint(c, L, s.breachAge >= 0 ? 100000 + s.fx.tMs : std::max(0, buildT));
			Draw::SetRevealBase(nullptr);
		}
		Draw::Burst(c, L, s.fx.strength > 0 ? s.burstAge : -1);
		if (connecting) Draw::Intro(c, L, s.fx.tMs, s.introTitle, s.introSub);
		if (s.breachAge >= 0 && s.breachWon) Draw::Breakthrough(c, L, s.breachAge, s.breachTitle, s.breachSub);
		else if (s.breachAge >= 0) Draw::Breach(c, L, s.breachAge, s.breachTitle, s.breachSub);
		return Finish(c, L, s.prompts, s.fx, s.breachAge < 0);
	}

	Image DrawResult(const ResultScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		Draw::Panel(c, L, 24, 62, 588, 428, s.panelTitle, s.panelRight);
		// a hexagon with a tick (won) or a cross (lost)
		const int   hx = L.X(68), hy = L.Y(124), hr = L.S(26);
		const Rgb   hc = s.won ? kMain : Rgb{ 120, 30, 70 };
		for (int y = -hr; y <= hr; ++y) {
			const float f = float(std::abs(y)) / float(hr);
			const int   half = int(float(hr) * (1.0f - 0.5f * f));
			c.Fill(hx - half, hy + y, half * 2, 1, hc);
		}
		const int t = std::max(1, L.S(3));
		if (s.won) {
			for (int i = 0; i < L.S(8); ++i) c.Fill(hx - L.S(10) + i, hy + i - L.S(1), t, t, kHeadInk);
			for (int i = 0; i < L.S(16); ++i) c.Fill(hx - L.S(3) + i, hy + L.S(7) - i, t, t, kHeadInk);
		} else {
			for (int i = -L.S(9); i <= L.S(9); ++i) {
				c.Fill(hx + i, hy + i, t, t, kHeadInk);
				c.Fill(hx + i, hy - i, t, t, kHeadInk);
			}
		}
		Draw::Text(c, L, 108, 103, c.Fit(s.title, L.F(22), L.S(480)), 22, kInk);
		Draw::Spaced(c, L, 108, 134, s.sub, 8, 1, kDim);
		float gy = 172;
		if (s.bufferMax > 0) {
			Draw::Spaced(c, L, 44, 166, s.bufferLabel, 9.5f, 2, kMainLight);
			const int   n = s.bufferMax;
			const float gap = 5, sw = std::min(42.0f, (360.0f - gap * float(n - 1)) / float(n));
			for (int i = 0; i < n; ++i) {
				const bool full = i < int(s.buffer.size());
				Draw::Slot(c, L, 44 + float(i) * (sw + gap), 182, sw, 26, full ? s.buffer[std::size_t(i)] : "", full, false);
			}
			gy = 222;
		}
		for (std::size_t i = 0; i < s.goals.size(); ++i) {
			const std::string st = i < s.goalStates.size() ? s.goalStates[i] : std::string();
			Draw::GoalRow(c, L, 40, gy + float(i) * 64, 556, int(i) + 1, s.goals[i], st, false);
		}
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		if (!s.won) Draw::RedShift(c, 1.0f, L.promptTop);  // a lost hack stays red
		return Finish(c, L, s.prompts, s.fx, true);
	}
}
