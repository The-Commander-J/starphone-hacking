// The look of the hacking app: violet (#702f7d) panels with chamfered corners, small decorative text, scanlines and
// short glitches. Everything is drawn in design units of a 636 x 500 page (the test phone's canvas above the key
// prompts) and scaled to the real canvas.
#pragma once

#include "core/canvas.h"

#include <algorithm>

#include <string>
#include <utility>
#include <vector>

namespace Hack
{
	inline constexpr Rgb kBg{ 12, 9, 20 };
	inline constexpr Rgb kBgGlow{ 42, 22, 69 };
	inline constexpr Rgb kMain{ 0x70, 0x2f, 0x7d };    // #702f7d
	inline constexpr Rgb kMainLight{ 201, 139, 216 };  // text in the main colour
	inline constexpr Rgb kEdge{ 160, 80, 178 };        // bright frame lines
	inline constexpr Rgb kEdgeDim{ 74, 42, 85 };
	inline constexpr Rgb kPanelFill{ 18, 12, 30 };
	inline constexpr Rgb kRowFill{ 26, 17, 41 };
	inline constexpr Rgb kSlotFill{ 42, 20, 50 };
	inline constexpr Rgb kInk{ 233, 228, 242 };
	inline constexpr Rgb kHeadInk{ 244, 233, 247 };
	inline constexpr Rgb kDim{ 141, 132, 163 };
	inline constexpr Rgb kMicro{ 107, 95, 134 };
	inline constexpr Rgb kUsed{ 61, 47, 87 };
	inline constexpr Rgb kAlarm{ 255, 95, 168 };
	inline constexpr Rgb kGold{ 243, 198, 62 };
	inline constexpr Rgb kWhite{ 255, 255, 255 };

	using Prompts = std::vector<std::pair<std::string, std::string>>;  // key, label

	// design units -> pixels
	struct Layout
	{
		int   W = 0, H = 0;
		float s = 1;       // pixels per design unit
		int   ox = 0;      // left edge of the design page
		int   promptTop = 0, promptH = 0;
		float pf = 14;     // prompt font size in pixels
		int   top = 0;     // the phone's status bar above our picture (screen row = our row + top)

		int   X(float v) const { return ox + int(v * s + 0.5f); }
		int   Y(float v) const { return int(v * s + 0.5f); }
		int   S(float v) const { return std::max(1, int(v * s + 0.5f)); }
		float F(float v) const { return v * s; }
	};
	Layout MakeLayout(int a_w, int a_h);

	// the build-up of a game screen: progress of a part that starts after a_delay ms and takes a_dur ms
	struct Build
	{
		int   t = 100000;  // ms since the build started
		float P(int a_delay, int a_dur) const
		{
			const float p = float(t - a_delay) / float(std::max(1, a_dur));
			return p <= 0 ? 0.0f : (p >= 1 ? 1.0f : 1.0f - (1.0f - p) * (1.0f - p));
		}
		bool Done(int a_ms) const { return t >= a_ms; }
	};

	namespace Draw
	{
		void Background(Canvas& c, const Layout& L);
		// something the mouse can point at (design units)
		void Target(Canvas& c, const Layout& L, int a_id, float x, float y, float w, float h);
		// a filled box with the top right and bottom left corners cut, framed (also along the cuts)
		void Chamfer(Canvas& c, const Layout& L, float x, float y, float w, float h, float cut, Rgb a_fill, Rgb a_edge, float a_fillAlpha = 1.0f);
		// a panel with a filled header bar (title left, small text right)
		void Panel(Canvas& c, const Layout& L, float x, float y, float w, float h, const std::string& a_title, const std::string& a_right);
		// text with letter spacing (design units); returns the width in design units
		float Spaced(Canvas& c, const Layout& L, float x, float y, const std::string& a_text, float a_size, float a_spacing, Rgb a_col, float a_alpha = 1.0f);
		float SpacedWidth(Canvas& c, const Layout& L, const std::string& a_text, float a_size, float a_spacing);
		void  Text(Canvas& c, const Layout& L, float x, float y, const std::string& a_text, float a_size, Rgb a_col, float a_alpha = 1.0f);
		float TextW(Canvas& c, const Layout& L, const std::string& a_text, float a_size);
		void  Right(Canvas& c, const Layout& L, float xr, float y, const std::string& a_text, float a_size, Rgb a_col);
		// the page header: OVER<RIDE>, small lines and the target on the right, the line under it
		void Header(Canvas& c, const Layout& L, const std::string& a_micro1, const std::string& a_micro2, const std::string& a_target,
			const std::string& a_chip, Rgb a_chipCol);
		// a bar (0..1) on a dark track
		void Bar(Canvas& c, const Layout& L, float x, float y, float w, float h, float a_part, Rgb a_col);
		// a small code slot with a cut corner
		void Slot(Canvas& c, const Layout& L, float x, float y, float w, float h, const std::string& a_code, bool a_full, bool a_bright);
		// the key prompts at the bottom (drawn by the app, as in the other StarPhone apps)
		void PromptBar(Canvas& c, const Layout& L, const Prompts& a_prompts);
		void Rails(Canvas& c, const Layout& L, int a_tMs);
		void SignalBars(Canvas& c, const Layout& L, float xr, float yb, int a_tMs);

		// effects over the finished picture; a_tMs = time since the screen started, a_strength 0 (off) .. 1
		void ScanRows(Canvas& c, const Layout& L, int a_y0, int a_y1);  // the phone's lines only, every fourth screen row
		void Scanlines(Canvas& c, const Layout& L, int a_tMs, float a_strength);
		void Glitch(Canvas& c, const Layout& L, int a_tMs, float a_strength);
		// a short burst of slices (after a pick): a_age = ms since it started
		void Burst(Canvas& c, const Layout& L, int a_age);
		// the start of a session: flicker and the "connecting" box (a_tMs < kIntroMs)
		inline constexpr int kIntroMs = 700;  // the connect box; then the game builds its screen (MiniGame::IntroMs)
		void Intro(Canvas& c, const Layout& L, int a_tMs, const std::string& a_title, const std::string& a_sub);
		// the violet design turned red (0 none .. 1 full); greys and white stay
		void RedShift(Canvas& c, float a_amount, int a_y1 = -1);
		// the security system fights back: red, glitches that grow, a warning, then the picture collapses (kBreachMs)
		inline constexpr int kBreachMs = 1900;
		void Breach(Canvas& c, const Layout& L, int a_age, const std::string& a_title, const std::string& a_sub);
		// the way through: a flash, a sweep that frees the screen, rings, the lock opening, then a fade (kUnlockMs)
		inline constexpr int kUnlockMs = 1800;
		void Breakthrough(Canvas& c, const Layout& L, int a_age, const std::string& a_title, const std::string& a_sub);
		// the picture under the game (background and header), for Reveal; nullptr: plain background colour (this thread)
		void SetRevealBase(const Image* a_base);
		// hides what is not built yet: the part of a box after a_part (0..1), with a bright edge where it grows;
		// a_inPanel: the box lies in a Panel, which shows through
		void Reveal(Canvas& c, const Layout& L, float x, float y, float w, float h, float a_part, bool a_vertical, bool a_inPanel = false);
	}
}
