#include "core/style.h"

#include <cmath>
#include <cstring>

namespace Hack
{
	Layout MakeLayout(int a_w, int a_h)
	{
		Layout L;
		L.W = a_w, L.H = a_h;
		// the key prompts as in the other StarPhone apps (8 % of the full screen, 1.5 % gap)
		const float full = float(a_h) / 0.9235f;
		L.promptH = int(full * 0.08f);
		L.promptTop = a_h - L.promptH - int(full * 0.015f);
		L.pf = std::max(12.0f, full * 0.034f);
		L.s = std::min(float(a_w) / 636.0f, float(L.promptTop) / 500.0f);
		L.ox = (a_w - int(636.0f * L.s)) / 2;
		L.pf = std::min(L.pf, 20.0f * std::max(L.s, 0.6f));
		// the phone's status bar over a canvas page (StarPhone Pro Max src/ui.cpp StatusBar, as in SquadLink): the canvas
		// gets the screen under it, so from our height the screen's height and with it the bar's are found
		auto bar = [](int a_screenH) {
			const float H = float(a_screenH);
			return int(H * 0.018f) + int(std::max(14.0f, H * 0.04f) * 1.45f) + 1;
		};
		for (int sh = a_h; sh < a_h * 2 + 64; ++sh)
			if (sh - bar(sh) >= a_h) {
				L.top = sh - a_h;
				break;
			}
		return L;
	}

	namespace Draw
	{
		void Background(Canvas& c, const Layout& L)
		{
			c.Fill(0, 0, c.W(), c.H(), kBg);
			// a violet glow from the top right
			const int cx = L.X(445), r = L.S(330);
			for (int y = 0; y < std::min(c.H(), r); y += 2) {
				for (int x = std::max(0, cx - r); x < std::min(c.W(), cx + r); x += 2) {
					const float dx = float(x - cx) / float(r), dy = float(y) / (float(r) * 0.6f);
					const float d = std::sqrt(dx * dx + dy * dy);
					if (d < 1.0f) c.Fill(x, y, 2, 2, kBgGlow, (1.0f - d) * 0.55f);
				}
			}
			// a faint grid
			for (float gx = 0; gx < 636; gx += 32) c.Fill(L.X(gx), 0, 1, c.H(), kWhite, 0.012f);
			for (float gy = 0; gy < 600; gy += 32) c.Fill(0, L.Y(gy), c.W(), 1, kWhite, 0.012f);
			// the phone's scan lines (src/os/gfx.cpp FillBackground): every fourth screen row a little lighter, taken at the
			// screen row, so they meet the phone's own lines under the status bar
			for (int y = 0; y < c.H(); ++y)
				if ((y + L.top) % 4 == 0) c.Fill(0, y, c.W(), 1, kInk, 0.025f);
		}

		void Chamfer(Canvas& c, const Layout& L, float x, float y, float w, float h, float cut, Rgb a_fill, Rgb a_edge, float a_fillAlpha)
		{
			const int x0 = L.X(x), x1 = L.X(x + w), y0 = L.Y(y), y1 = L.Y(y + h), k = std::max(1, L.S(cut));
			for (int yy = y0; yy < y1; ++yy) {
				int l = x0, r = x1 - 1;
				if (yy - y0 < k) r = x1 - 1 - (k - (yy - y0));
				if (y1 - 1 - yy < k) l = x0 + (k - (y1 - 1 - yy));
				if (r < l) continue;
				const bool topOrBottom = yy == y0 || yy == y1 - 1;
				if (topOrBottom) {
					c.Fill(l, yy, r - l + 1, 1, a_edge);
					continue;
				}
				if (r - l > 1) c.Fill(l + 1, yy, r - l - 1, 1, a_fill, a_fillAlpha);
				c.Dot(l, yy, a_edge);
				c.Dot(r, yy, a_edge);
				// close the steps of the diagonal
				if (yy - y0 < k) c.Dot(r + 1, yy, a_edge, 0.45f);
				if (y1 - 1 - yy < k) c.Dot(l - 1, yy, a_edge, 0.45f);
			}
		}

		void Panel(Canvas& c, const Layout& L, float x, float y, float w, float h, const std::string& a_title, const std::string& a_right)
		{
			Chamfer(c, L, x, y, w, h, 12, kPanelFill, kMain, 0.92f);
			// the header bar: the same cut at the top right, 1 unit inside the frame
			const float hh = 26;
			const int   x0 = L.X(x) + 1, x1 = L.X(x + w) - 1, y0 = L.Y(y) + 1, y1 = L.Y(y + hh), k = L.S(12);
			for (int yy = y0; yy < y1; ++yy) {
				const int r = (yy - L.Y(y) < k) ? x1 - (k - (yy - L.Y(y))) : x1;
				if (r > x0) c.Fill(x0, yy, r - x0, 1, kMain);
			}
			// a small hatched icon
			const float ix = x + 9, iy = y + 7, is = 12;
			c.Frame(L.X(ix), L.Y(iy), L.S(is), L.S(is), std::max(1, L.S(1.6f)), kHeadInk);
			for (int d = 0; d < L.S(is); d += std::max(2, L.S(3)))
				for (int t = 0; t < L.S(is) - 2; ++t) {
					const int px = L.X(ix) + 1 + t, py = L.Y(iy) + L.S(is) - 2 - t + d - L.S(is) / 2;
					if (py > L.Y(iy) + 1 && py < L.Y(iy) + L.S(is) - 1) c.Dot(px, py, kHeadInk, 0.8f);
				}
			Spaced(c, L, x + 28, y + 7, a_title, 11.5f, 2.2f, kHeadInk);
			if (!a_right.empty()) {
				const float rw = SpacedWidth(c, L, a_right, 8.5f, 1.0f);
				Spaced(c, L, x + w - 16 - rw, y + 9.5f, a_right, 8.5f, 1.0f, kHeadInk, 0.9f);
			}
		}

		float Spaced(Canvas& c, const Layout& L, float x, float y, const std::string& a_text, float a_size, float a_spacing, Rgb a_col, float a_alpha)
		{
			float pen = x;
			std::size_t i = 0;
			while (i < a_text.size()) {
				std::size_t n = 1;
				const auto  b = static_cast<unsigned char>(a_text[i]);
				if (b >= 0xF0) n = 4;
				else if (b >= 0xE0) n = 3;
				else if (b >= 0xC0) n = 2;
				const std::string ch = a_text.substr(i, n);
				c.Text(L.X(pen), L.Y(y), ch, L.F(a_size), a_col, a_alpha);
				pen += float(c.TextWidth(ch, L.F(a_size))) / L.s + a_spacing;
				i += n;
			}
			return pen - x - (a_text.empty() ? 0 : a_spacing);
		}

		float SpacedWidth(Canvas& c, const Layout& L, const std::string& a_text, float a_size, float a_spacing)
		{
			float w = 0;
			std::size_t i = 0, count = 0;
			while (i < a_text.size()) {
				std::size_t n = 1;
				const auto  b = static_cast<unsigned char>(a_text[i]);
				if (b >= 0xF0) n = 4;
				else if (b >= 0xE0) n = 3;
				else if (b >= 0xC0) n = 2;
				w += float(c.TextWidth(a_text.substr(i, n), L.F(a_size))) / L.s;
				i += n, ++count;
			}
			return w + a_spacing * float(count > 0 ? count - 1 : 0);
		}

		void Text(Canvas& c, const Layout& L, float x, float y, const std::string& a_text, float a_size, Rgb a_col, float a_alpha)
		{
			c.Text(L.X(x), L.Y(y), a_text, L.F(a_size), a_col, a_alpha);
		}

		float TextW(Canvas& c, const Layout& L, const std::string& a_text, float a_size) { return float(c.TextWidth(a_text, L.F(a_size))) / L.s; }

		void Right(Canvas& c, const Layout& L, float xr, float y, const std::string& a_text, float a_size, Rgb a_col)
		{
			Text(c, L, xr - TextW(c, L, a_text, a_size), y, a_text, a_size, a_col);
		}

		void Header(Canvas& c, const Layout& L, const std::string& a_micro1, const std::string& a_micro2, const std::string& a_target,
			const std::string& a_chip, Rgb a_chipCol)
		{
			const float w1 = Spaced(c, L, 24, 8, "OVER", 30, 4, kInk);
			Spaced(c, L, 24 + w1 + 4, 8, "RIDE", 30, 4, kMainLight);
			// right: two lines of small text, then the target and its level
			Spaced(c, L, 612 - SpacedWidth(c, L, a_micro1, 7, 0.6f), 8, a_micro1, 7, 0.6f, kMicro);
			Spaced(c, L, 612 - SpacedWidth(c, L, a_micro2, 7, 0.6f), 17, a_micro2, 7, 0.6f, kMicro);
			float right = 612;
			if (!a_chip.empty()) {
				const float cw = SpacedWidth(c, L, a_chip, 9.5f, 1.4f) + 20;
				// the chip: filled, top right corner cut
				const int x0 = L.X(right - cw), x1 = L.X(right), y0 = L.Y(28), y1 = L.Y(44), k = L.S(7);
				for (int yy = y0; yy < y1; ++yy) {
					const int r = (yy - y0 < k) ? x1 - (k - (yy - y0)) : x1;
					c.Fill(x0, yy, r - x0, 1, a_chipCol);
				}
				Spaced(c, L, right - cw + 8, 31, a_chip, 9.5f, 1.4f, Rgb{ 26, 18, 8 });
				right -= cw + 8;
			}
			const std::string t = c.Fit(a_target, L.F(14), std::max(10, L.S(right - 180)));
			Right(c, L, right, 27.5f, t, 14, kInk);
			// the line under the header: bright start, dim rest, a bright piece at the end
			c.Fill(L.X(24), L.Y(50), L.S(588), std::max(1, L.S(2)), kEdgeDim);
			c.Fill(L.X(24), L.Y(50), L.S(120), std::max(1, L.S(2)), kEdge);
			c.Fill(L.X(572), L.Y(47), L.S(40), std::max(1, L.S(2)), kEdge);
		}

		void Bar(Canvas& c, const Layout& L, float x, float y, float w, float h, float a_part, Rgb a_col)
		{
			c.Fill(L.X(x), L.Y(y), L.S(w), L.S(h), Rgb{ 42, 29, 64 });
			c.Fill(L.X(x), L.Y(y), L.S(w * std::clamp(a_part, 0.0f, 1.0f)), L.S(h), a_col);
		}

		void Slot(Canvas& c, const Layout& L, float x, float y, float w, float h, const std::string& a_code, bool a_full, bool a_bright)
		{
			const Rgb edge = a_bright ? kHeadInk : (a_full ? kEdge : kEdgeDim);
			const Rgb fill = a_bright ? kMain : (a_full ? kSlotFill : kBg);
			// top right corner cut only
			const int x0 = L.X(x), x1 = L.X(x + w), y0 = L.Y(y), y1 = L.Y(y + h), k = L.S(6);
			for (int yy = y0; yy < y1; ++yy) {
				const int r = (yy - y0 < k) ? x1 - 1 - (k - (yy - y0)) : x1 - 1;
				if (yy == y0 || yy == y1 - 1) {
					c.Fill(x0, yy, r - x0 + 1, 1, edge);
					continue;
				}
				c.Fill(x0 + 1, yy, std::max(0, r - x0 - 1), 1, fill);
				c.Dot(x0, yy, edge);
				c.Dot(r, yy, edge);
				if (yy - y0 < k) c.Dot(r + 1, yy, edge, 0.45f);
			}
			if (!a_code.empty()) {
				const float tw = TextW(c, L, a_code, 13);
				Text(c, L, x + (w - tw) / 2, y + (h - 15) / 2, a_code, 13, a_bright ? kWhite : Rgb{ 240, 220, 245 });
			}
		}

		void Target(Canvas& c, const Layout& L, int a_id, float x, float y, float w, float h) { c.Target(a_id, L.X(x), L.Y(y), L.S(w), L.S(h)); }

		void PromptBar(Canvas& c, const Layout& L, const Prompts& a_prompts)
		{
			float pf = L.pf;
			auto  width = [&](float f) {
				int w = 0;
				for (const auto& [key, label] : a_prompts)
					w += c.TextWidth(label, f) + c.TextWidth(key, f * 0.85f) + int(f * 0.8f) + int(f * 0.4f) + int(f * 1.1f);
				return w;
			};
			const int pad = L.X(24) - L.ox + L.ox;
			while (pf > 8.0f && width(pf) > c.W() - 2 * pad) pf *= 0.94f;
			c.Fill(pad, L.promptTop, c.W() - 2 * pad, 1, Rgb{ 46, 34, 69 });
			c.Fill(pad, L.promptTop - 1, std::max(4, L.S(60)), std::max(2, L.S(3)), kEdge);
			const int boxH = int(pf * 1.45f), by = L.promptTop + (L.promptH - boxH) / 2;
			int       x = c.W() - pad;
			for (auto it = a_prompts.rbegin(); it != a_prompts.rend(); ++it) {
				x -= c.TextWidth(it->second, pf);
				c.Text(x, by + int(pf * 0.2f), it->second, pf, kInk);
				const int kw = c.TextWidth(it->first, pf * 0.85f) + int(pf * 0.8f);
				x -= kw + int(pf * 0.4f);
				c.Frame(x, by, kw, boxH, 2, kInk);
				const int whole = kw + int(pf * 0.4f) + c.TextWidth(it->second, pf);
				if (it->first == "←") c.Target(PhoneMouse::Targets::kLeft, x, by, whole, boxH);
				else PhoneMouse::AddPrompt(c.Targets(), it->first, x, by, kw, whole, boxH);
				c.Text(x + int(pf * 0.4f), by + int(pf * 0.28f), it->first, pf * 0.85f, kInk);
				x -= int(pf * 1.1f);
			}
		}

		void Rails(Canvas& c, const Layout& L, int a_tMs)
		{
			const int top = L.Y(10), bottom = L.promptTop - L.S(14);
			for (float rx : { 11.0f, 624.0f }) {
				for (int y = top; y < bottom; ++y) {
					const float f = float(y - top) / float(std::max(1, bottom - top));
					const float a = 0.5f * std::min(1.0f, std::min(f, 1.0f - f) * 6.0f);
					c.Dot(L.X(rx), y, kEdgeDim, a);
				}
			}
			// two small bright marks that drift slowly
			const float p = float(a_tMs % 12000) / 12000.0f;
			c.Fill(L.X(10), L.Y(150 + 30 * std::sin(p * 6.283f)), std::max(2, L.S(3)), L.S(36), kEdge);
			c.Fill(L.X(623), L.Y(300 - 24 * std::sin(p * 6.283f)), std::max(2, L.S(3)), L.S(22), kEdge);
		}

		void SignalBars(Canvas& c, const Layout& L, float xr, float yb, int a_tMs)
		{
			for (int i = 0; i < 14; ++i) {
				const int   phase = (a_tMs / 180 + i * 7) % 13;
				const float h = 3.0f + float((i * 37 + phase * 5) % 12);
				const bool  hi = (i + a_tMs / 400) % 6 == 2;
				c.Fill(L.X(xr - 14 * 5 + i * 5), L.Y(yb - h), std::max(1, L.S(3)), L.S(h), hi ? kMainLight : kEdgeDim);
			}
		}

		// ---- effects ----

		namespace
		{
			// moves rows y0..y1 by dx pixels; with split, the red channel moves further than the rest
			void Shift(Image& im, int y0, int y1, int dx, int a_split)
			{
				if (im.Empty()) return;
				y0 = std::clamp(y0, 0, im.h), y1 = std::clamp(y1, 0, im.h);
				std::vector<uint8_t> row(std::size_t(im.w) * 4);
				for (int y = y0; y < y1; ++y) {
					uint8_t* p = &im.rgba[std::size_t(y) * std::size_t(im.w) * 4];
					std::memcpy(row.data(), p, row.size());
					for (int x = 0; x < im.w; ++x) {
						const int sx = std::clamp(x - dx, 0, im.w - 1), rx = std::clamp(x - dx - a_split, 0, im.w - 1);
						const int bx = std::clamp(x - dx + a_split, 0, im.w - 1);
						p[x * 4 + 0] = row[std::size_t(rx) * 4 + 0];
						p[x * 4 + 1] = row[std::size_t(sx) * 4 + 1];
						p[x * 4 + 2] = row[std::size_t(bx) * 4 + 2];
					}
				}
			}
		}

		void ScanRows(Canvas& c, const Layout& L, int a_y0, int a_y1)
		{
			for (int y = std::max(0, a_y0); y < std::min(c.H(), a_y1); ++y)
				if ((y + L.top) % 4 == 0) c.Fill(0, y, c.W(), 1, kInk, 0.025f);
		}

		void Scanlines(Canvas& c, const Layout& L, int a_tMs, float a_strength)
		{
			if (a_strength <= 0.0f) {
				ScanRows(c, L, 0, L.promptTop);
				return;
			}
			// the phone's rows again (every fourth screen row), a little stronger once a hack runs
			for (int y = 0; y < L.promptTop; ++y)
				if ((y + L.top) % 4 == 0) c.Fill(0, y, c.W(), 1, kInk, 0.02f * a_strength);
			// a light band that sweeps down every 2.6 s
			const float band = float(L.S(56));
			const float pos = float(a_tMs % 2600) / 2600.0f * (float(L.promptTop) + band * 1.5f) - band * 0.5f;
			for (int y = int(pos - band); y <= int(pos); ++y) {
				if (y < 0 || y >= L.promptTop) continue;
				const float f = 1.0f - (pos - float(y)) / band;  // 0 at the top of the band, 1 at its leading edge
				c.Fill(0, y, c.W(), 1, kMainLight, 0.07f * f * f * a_strength);
			}
			if (pos >= 0 && pos < float(L.promptTop)) c.Fill(0, int(pos), c.W(), 1, Rgb{ 240, 220, 245 }, 0.12f * a_strength);
		}

		void Glitch(Canvas& c, const Layout& L, int a_tMs, float a_strength)
		{
			if (a_strength <= 0.0f) return;
			struct Hit
			{
				int start, dur;
				float y, h;
				int dx;
			};
			// a few short slices every 5 seconds (design units)
			static constexpr Hit kHits[] = { { 120, 150, 90, 40, 9 }, { 160, 90, 260, 40, -12 }, { 1800, 60, 305, 20, 7 },
				{ 3850, 100, 130, 25, -8 }, { 3900, 60, 400, 30, 10 } };
			const int t = a_tMs % 5000;
			Image&    im = c.Mut();
			for (const auto& h : kHits) {
				if (a_strength < 0.6f && h.dur < 100) continue;
				if (t >= h.start && t < h.start + h.dur) Shift(im, L.Y(h.y), L.Y(h.y + h.h), int(float(h.dx) * L.s), std::max(1, L.S(2)));
			}
			// the title splits into colours at the same moments
			if ((t >= 100 && t < 250) || (t >= 1800 && t < 1850) || (t >= 3850 && t < 3950)) Shift(im, L.Y(6), L.Y(46), 0, std::max(2, L.S(3)));
		}

		void Burst(Canvas& c, const Layout& L, int a_age)
		{
			if (a_age < 0 || a_age >= 160) return;
			Image& im = c.Mut();
			if (a_age < 80) Shift(im, L.Y(70), L.Y(96), int(8 * L.s), L.S(2));
			else Shift(im, L.Y(330), L.Y(350), int(-10 * L.s), L.S(2));
		}

		void Intro(Canvas& c, const Layout& L, int a_tMs, const std::string& a_title, const std::string& a_sub)
		{
			if (a_tMs >= kIntroMs) return;
			// flicker: the screen comes up in steps
			static constexpr float kDark[] = { 0.85f, 0.4f, 0.8f, 0.15f, 0.55f, 0.1f, 0.3f, 0.0f, 0.12f, 0.0f };
			const int   step = std::clamp(a_tMs * 10 / kIntroMs, 0, 9);
			c.Fill(0, 0, c.W(), c.H(), kBg, kDark[step]);
			Shift(c.Mut(), L.Y(150 + step * 23 % 200), L.Y(170 + step * 23 % 200), int(float((step % 2) ? 9 : -11) * L.s), L.S(2));
			if (a_tMs > kIntroMs * 85 / 100) return;  // the box leaves a little before the end
			Chamfer(c, L, 118, 190, 400, 100, 12, kPanelFill, kEdge, 0.96f);
			Spaced(c, L, 136, 206, a_title, 10, 2, kMainLight);
			Spaced(c, L, 136, 222, a_sub, 7, 0.6f, kMicro);
			Bar(c, L, 136, 248, 364, 6, float(a_tMs) / float(kIntroMs * 80 / 100), kEdge);
		}
	
		namespace
		{
			thread_local const Image* g_revealBase = nullptr;
		}

		void SetRevealBase(const Image* a_base) { g_revealBase = a_base; }

		void Reveal(Canvas& c, const Layout& L, float x, float y, float w, float h, float a_part, bool a_vertical, bool a_inPanel)
		{
			if (a_part >= 1.0f) return;
			const int x0 = std::max(0, L.X(x)), y0 = std::max(0, L.Y(y));
			const int x1 = std::min(c.W(), L.X(x + w)), y1 = std::min(c.H(), L.Y(y + h));
			if (x1 <= x0 || y1 <= y0) return;
			const float p = std::max(0.0f, a_part);
			const int   hx = a_vertical ? x0 : x0 + int(float(x1 - x0) * p);
			const int   hy = a_vertical ? y0 + int(float(y1 - y0) * p) : y0;
			Image&      im = c.Mut();
			const Image* base = g_revealBase && g_revealBase->w == im.w && g_revealBase->h == im.h ? g_revealBase : nullptr;
			for (int yy = hy; yy < y1; ++yy) {
				auto* dst = &im.rgba[(std::size_t(yy) * std::size_t(im.w) + std::size_t(hx)) * 4];
				if (base) {
					const auto* src = &base->rgba[(std::size_t(yy) * std::size_t(im.w) + std::size_t(hx)) * 4];
					std::memcpy(dst, src, std::size_t(x1 - hx) * 4);
				} else c.Fill(hx, yy, x1 - hx, 1, kBg);
				if (a_inPanel) c.Fill(hx, yy, x1 - hx, 1, kPanelFill, 0.92f);
			}
			if (p <= 0.0f) return;
			// the growing edge
			if (a_vertical) {
				c.Fill(x0, hy - L.S(6), x1 - x0, L.S(6), kMainLight, 0.18f);
				c.Fill(x0, hy - L.S(2), x1 - x0, L.S(2), kWhite, 0.85f);
			} else {
				c.Fill(hx - L.S(6), y0, L.S(6), y1 - y0, kMainLight, 0.18f);
				c.Fill(hx - L.S(2), y0, L.S(2), y1 - y0, kWhite, 0.85f);
			}
		}
	
		void RedShift(Canvas& c, float a_amount, int a_y1)
		{
			if (a_amount <= 0.0f) return;
			Image&    im = c.Mut();
			const int y1 = a_y1 < 0 ? im.h : std::min(a_y1, im.h);
			for (int y = 0; y < y1; ++y) {
				uint8_t* p = &im.rgba[std::size_t(y) * std::size_t(im.w) * 4];
				for (int x = 0; x < im.w; ++x, p += 4) {
					const float r = p[0], g = p[1], b = p[2];
					const float k = std::clamp((std::min(r, b) - g) / 60.0f, 0.0f, 1.0f) * a_amount;
					if (k <= 0.0f) continue;
					const float g2 = g * (1.0f - 0.3f * k);
					const float b2 = b - (b - g2) * 0.9f * k;
					const float r2 = r + (std::max(r, b) - r) * 0.3f * k;
					p[0] = uint8_t(std::min(255.0f, r2)), p[1] = uint8_t(g2), p[2] = uint8_t(std::max(0.0f, b2));
				}
			}
		}

		void Breach(Canvas& c, const Layout& L, int a, const std::string& a_title, const std::string& a_sub)
		{
			if (a < 0) return;
			const Rgb red{ 255, 60, 90 };
			RedShift(c, std::min(1.0f, float(a) / 220.0f), L.promptTop);
			Image& im = c.Mut();
			// alarm flashes
			if ((a / 110) % 2 == 0 && a < 1300) c.Fill(0, 0, c.W(), L.promptTop, Rgb{ 200, 20, 50 }, a < 120 ? 0.35f : 0.12f);
			// slices that grow in number and width
			const int n = 2 + a / 120;
			for (int i = 0; i < n && a < 1500; ++i) {
				const uint32_t h = uint32_t((a / 70) * 7919 + i * 104729) * 2654435761u;
				const int      y0 = int(h % uint32_t(std::max(1, L.promptTop)));
				const int      hh = L.S(4 + float((h >> 9) % 30));
				const int      dx = int(float(int((h >> 17) % 41) - 20) * L.s * (0.5f + float(a) / 900.0f));
				Shift(im, y0, std::min(L.promptTop, y0 + hh), dx, std::max(1, L.S(3)));
			}
			// the warning
			if (a >= 150 && a < 1250 && !((a > 900) && (a / 60) % 2)) {
				Chamfer(c, L, 98, 196, 440, 108, 14, Rgb{ 30, 6, 14 }, red, 0.94f);
				c.Fill(L.X(98), L.Y(196), L.S(6), L.S(108), red);
				const float tw = SpacedWidth(c, L, a_title, 15, 3);
				Spaced(c, L, 318 - tw / 2, 218, a_title, 15, 3, red);
				const float sw = SpacedWidth(c, L, a_sub, 7.5f, 1);
				Spaced(c, L, 318 - sw / 2, 250, a_sub, 7.5f, 1, Rgb{ 230, 160, 170 });
				for (int i = 0; i < 12; ++i) {
					const bool on = (a / 80 + i) % 3 != 0;
					c.Fill(L.X(130 + float(i) * 32), L.Y(278), L.S(24), L.S(6), red, on ? 0.9f : 0.25f);
				}
			}
			// the collapse: the picture folds into a line, the line shrinks to a point
			if (a >= 1250) {
				const float k = std::min(1.0f, float(a - 1250) / 400.0f);
				const int   mid = L.promptTop / 2;
				const int   half = std::max(1, int(float(mid) * (1.0f - k)));
				std::vector<uint8_t> src(im.rgba.begin(), im.rgba.begin() + std::ptrdiff_t(std::size_t(L.promptTop) * std::size_t(im.w) * 4));
				for (int y = 0; y < L.promptTop; ++y) {
					uint8_t* p = &im.rgba[std::size_t(y) * std::size_t(im.w) * 4];
					if (std::abs(y - mid) >= half) {
						for (int x = 0; x < im.w; ++x) p[x * 4] = kBg.r, p[x * 4 + 1] = kBg.g, p[x * 4 + 2] = kBg.b;
						continue;
					}
					const int sy = std::clamp(mid + (y - mid) * mid / half, 0, L.promptTop - 1);
					std::memcpy(p, &src[std::size_t(sy) * std::size_t(im.w) * 4], std::size_t(im.w) * 4);
				}
				const float k2 = std::clamp(float(a - 1600) / 250.0f, 0.0f, 1.0f);
				const int   lw = int(float(c.W()) * (1.0f - k2));
				if (lw > 0) {
					c.Fill(c.W() / 2 - lw / 2, mid - L.S(1), lw, L.S(2), Rgb{ 255, 200, 210 });
					c.Fill(c.W() / 2 - lw / 2, mid - L.S(5), lw, L.S(10), red, 0.25f);
				}
			}
		}
	
		void Breakthrough(Canvas& c, const Layout& L, int a, const std::string& a_title, const std::string& a_sub)
		{
			if (a < 0) return;
			const int bottom = L.promptTop;
			// the flash
			if (a < 260) c.Fill(0, 0, c.W(), bottom, kWhite, 0.45f * (1.0f - float(a) / 260.0f));
			// the sweep: above it the screen is free (lighter), at it a bright edge
			const float sp = std::min(1.0f, float(a) / 650.0f);
			const int   sy = int(float(bottom) * sp);
			c.Fill(0, 0, c.W(), sy, kMainLight, 0.07f);
			if (sp < 1.0f) {
				for (int k = 0; k < L.S(30); ++k) c.Fill(0, sy - k, c.W(), 1, kMainLight, 0.22f * (1.0f - float(k) / float(L.S(30))));
				c.Fill(0, sy - L.S(1), c.W(), L.S(2), kWhite, 0.9f);
			}
			// rings from the middle
			const int cx = L.X(318), cy = L.Y(250);
			for (int i = 0; i < 2; ++i) {
				const float t = float(a - i * 220) / 900.0f;
				if (t <= 0 || t >= 1) continue;
				const int r = int(float(L.S(360)) * t);
				for (int deg = 0; deg < 360; ++deg) {
					const float rad = float(deg) * 0.0174533f;
					const int   x = cx + int(float(r) * std::cos(rad)), y = cy + int(float(r) * std::sin(rad));
					if (y < bottom) c.Fill(x, y, L.S(2), L.S(2), kMainLight, 0.7f * (1.0f - t));
				}
			}
			// the box with the opening lock
			if (a >= 180 && a < 1550) {
				const float in = std::min(1.0f, float(a - 180) / 160.0f);
				const float bw = 440 * in;
				Chamfer(c, L, 318 - bw / 2, 190, bw, 120, 14, Rgb{ 22, 12, 36 }, kWhite, 0.95f);
				if (in >= 1.0f) {
					c.Fill(L.X(98), L.Y(190), L.S(6), L.S(120), kMainLight);
					// the lock: body, and a shackle that lifts and swings open
					const float lift = std::clamp(float(a - 380) / 260.0f, 0.0f, 1.0f);
					const int   t = std::max(2, L.S(3));
					c.Frame(L.X(130), L.Y(236), L.S(34), L.S(26), t, kWhite);
					c.Fill(L.X(145), L.Y(244), L.S(4), L.S(9), kWhite);
					const float up = 10 * lift;
					c.Fill(L.X(135), L.Y(218 - up), t, L.S(18 + up * 0.2f), kWhite);         // left leg (out of the body)
					c.Fill(L.X(135), L.Y(218 - up), L.S(24), t, kWhite);                      // the bow
					c.Fill(L.X(159) - t, L.Y(218 - up), t, L.S(lift >= 1 ? 6 : 18 - up), kWhite);  // right leg, free once open
					Spaced(c, L, 188, 214, a_title, 15, 3, kWhite);
					Spaced(c, L, 188, 244, a_sub, 7.5f, 1, kMainLight);
					for (int i = 0; i < 10; ++i) {
						const bool on = a > 420 + i * 70;
						c.Fill(L.X(188 + float(i) * 32), L.Y(272), L.S(24), L.S(6), on ? kMainLight : kEdgeDim, on ? 1.0f : 0.6f);
					}
				}
			}
			// the screen lets go: a fade into the summary
			if (a >= 1450) c.Fill(0, 0, c.W(), bottom, kBg, std::min(1.0f, float(a - 1450) / 350.0f));
		}
	}
}
