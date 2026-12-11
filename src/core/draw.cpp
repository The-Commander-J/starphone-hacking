#include "core/draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

		Image Finish(Canvas& c, const Layout& L, const Prompts& prompts, const Effects& fx, bool glitch)
		{
			Draw::Scanlines(c, L, fx.tMs, fx.strength);
			if (glitch) Draw::Glitch(c, L, fx.tMs, fx.strength);
			// the prompts stay clear of the effects
			c.Fill(0, L.promptTop - L.S(4), c.W(), c.H() - L.promptTop + L.S(4), kBg);
			Draw::PromptBar(c, L, prompts);
			return c.Take();
		}
	}

	Image DrawMenu(const MenuScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		Draw::Panel(c, L, 24, 62, 588, 428, s.panelTitle, s.panelRight);
		const bool blink = (s.fx.tMs / 500) % 2 == 0;
		for (std::size_t i = 0; i < s.items.size(); ++i) {
			const float y = 102 + float(i) * 70;
			const bool  sel = int(i) == s.selected;
			Draw::Chamfer(c, L, 40, y, 556, 58, 10, sel ? kMain : kRowFill, sel ? (blink ? kWhite : kMainLight) : kEdgeDim, sel ? 0.9f : 0.95f);
			c.Fill(L.X(40), L.Y(y), L.S(3), L.S(58), sel ? kWhite : kEdge);
			char num[16];
			std::snprintf(num, sizeof(num), "%02d", int(i) + 1);
			Draw::Text(c, L, 56, y + 18, num, 15, sel ? kHeadInk : kDim);
			Draw::Text(c, L, 96, y + 9, c.Fit(s.items[i].first, L.F(17), L.S(470)), 17, sel ? kWhite : kInk);
			Draw::Spaced(c, L, 96, y + 35, s.items[i].second, 8, 1, sel ? kHeadInk : kDim);
			if (sel) Draw::Text(c, L, 570, y + 17, ">", 17, kWhite);
		}
		const float ly = 102 + float(s.items.size()) * 70 + 18;
		Draw::Spaced(c, L, 44, ly, s.levelLabel, 9.5f, 2, kMainLight);
		float x = 44;
		for (std::size_t i = 0; i < s.levels.size(); ++i) {
			const float bw = Draw::SpacedWidth(c, L, s.levels[i], 9, 1.2f) + 24;
			const bool  sel = int(i) == s.level;
			const Rgb   col = i < s.levelCols.size() ? s.levelCols[i] : kMain;
			Draw::Chamfer(c, L, x, ly + 20, bw, 30, 7, sel ? col : kPanelFill, sel ? kWhite : kEdgeDim);
			Draw::Spaced(c, L, x + 12, ly + 30, s.levels[i], 9, 1.2f, sel ? kBg : kDim);
			x += bw + 8;
		}
		Draw::Text(c, L, 44, ly + 66, c.Fit(s.note, L.F(13), L.S(548)), 13, kDim);
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, true);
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
		Draw::Text(c, L, 104, 113, c.Fit(s.name, L.F(17), L.S(470)), 17, kInk);
		Draw::Spaced(c, L, 104, 137, s.sub, 8, 1, kDim);
		LockOn(c, L, 40, 102, 556, 58, s.lockAge);
		float y = 182;
		for (const auto& [k, v] : s.rows) {
			Draw::Spaced(c, L, 44, y + 3, k, 8.5f, 1.6f, kDim);
			Draw::Text(c, L, 210, y, c.Fit(v, L.F(15), L.S(380)), 15, kInk);
			c.Fill(L.X(44), L.Y(y + 25), L.S(548), 1, kEdgeDim, 0.6f);
			y += 34;
		}
		if (!s.warn.empty()) Draw::Text(c, L, 44, y + 4, c.Fit(s.warn, L.F(13), L.S(548)), 13, kAlarm);
		if (!s.button.empty()) {
			const float bw = Draw::SpacedWidth(c, L, s.button, 12, 1.5f) + 32;
			Draw::Chamfer(c, L, 44, 428, bw, 36, 8, kMain, kWhite);
			Draw::Spaced(c, L, 60, 438, s.button, 12, 1.5f, kWhite);
		}
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, true);
	}

	Image DrawMessage(const MessageScene& s, int w, int h)
	{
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
		Draw::Text(c, L, 112, 110, c.Fit(s.title, L.F(20), L.S(480)), 20, kInk);
		float y = 140;
		for (const auto& line : c.Wrap(s.text, L.F(13), L.S(480), 4)) {
			Draw::Text(c, L, 112, y, line, 13, kDim);
			y += 19;
		}
		y = std::max(y + 18, 200.0f);
		for (const auto& line : s.lines) {
			c.Fill(L.X(48), L.Y(y + 7), L.S(5), L.S(5), kEdge);
			Draw::Text(c, L, 62, y, c.Fit(line, L.F(13), L.S(530)), 13, kInk);
			y += 24;
		}
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, true);
	}

	Image DrawPlay(const PlayScene& s, int w, int h)
	{
		Layout L;
		Canvas c = Begin(w, h, s.head, s.fx, L);
		if (s.paint) s.paint(c, L, s.fx.tMs);
		if (s.fx.strength > 0) {
			Draw::Burst(c, L, s.burstAge);
			if (s.intro) Draw::Intro(c, L, s.fx.tMs, s.introTitle, s.introSub);
		}
		return Finish(c, L, s.prompts, s.fx, true);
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
		Draw::Spaced(c, L, 44, 166, s.bufferLabel, 9.5f, 2, kMainLight);
		const int   n = std::max(1, s.bufferMax);
		const float gap = 5, sw = std::min(42.0f, (360.0f - gap * float(n - 1)) / float(n));
		for (int i = 0; i < n; ++i) {
			const bool full = i < int(s.buffer.size());
			Draw::Slot(c, L, 44 + float(i) * (sw + gap), 182, sw, 26, full ? s.buffer[std::size_t(i)] : "", full, false);
		}
		for (std::size_t i = 0; i < s.goals.size(); ++i) {
			const std::string st = i < s.goalStates.size() ? s.goalStates[i] : std::string();
			Draw::GoalRow(c, L, 40, 222 + float(i) * 64, 556, int(i) + 1, s.goals[i], st, false);
		}
		Draw::SignalBars(c, L, 600, 480, s.fx.tMs);
		return Finish(c, L, s.prompts, s.fx, true);
	}
}
