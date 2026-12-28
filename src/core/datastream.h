// The data stream, the manual way in (no digipick): two stages.
//   1. Three columns of code fragments run upwards. The player moves a window over them and taps the three wanted
//      fragments one after the other (ICE and look-alikes cost attempts).
//   2. The three fragments, now large and readable, are a small security program. The player swaps single words in
//      it until a test run opens the lock without an alarm and without a trace.
// No drawing here (see datastream_game.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace Hack
{
	struct StreamConfig
	{
		float speed = 0.024f;  // design units per ms the columns run up
		int   attempts = 4;    // wrong grabs (ICE, wrong fragment) until the stream locks
		int   icePct = 12;     // share of ICE cards
		int   decoyPct = 30;   // rows that hold a look-alike of a wanted fragment
		int   time1Ms = 0;     // 0 = no limit
		int   rights = 7;      // words that may differ from the original at the same time
		int   runs = 3;        // test runs
		int   time2Ms = 0;
	};

	// lock level 0 (novice) .. 3 (master)
	StreamConfig StreamFor(int a_level, bool a_timeLimit);

	class DataStream
	{
	public:
		enum Phase { kStream, kMorph, kRewrite, kEnding, kDone };
		enum Grab { kNothing, kHit, kWrong, kIce };
		enum NoteKind { kGood, kWarn, kBad, kSkip };

		// the stream's geometry, in design units (the play area of a 636 x 500 page)
		static constexpr float kTop = 198, kBottom = 486, kCardH = 76, kPitch = 80, kColW = 188, kColGap = 6, kLeft = 30;
		// the stream stands still most of the time (the text stays sharp and readable); then all visible cards are
		// replaced at once: the columns glide up by a whole page. The glide comes at the end of each interval, so the
		// stream starts still. The rate of cards stays the same as a steady stream at m_cfg.speed.
		static constexpr int   kPageRows = 4;                            // rows on screen (the last one in part)
		static constexpr float kStep = kPitch * kPageRows, kGlideMs = 900;  // a page, and how long it glides
		float Shown() const
		{
			const float g = std::clamp(m_cfg.speed * kGlideMs / kStep, 0.05f, 0.6f);  // the part of a page's time spent moving
			const float p = m_scroll / kStep, n = std::floor(p), f = std::clamp((p - n - (1 - g)) / g, 0.0f, 1.0f);
			return (n + f * f * f * (f * (f * 6 - 15) + 10)) * kStep;
		}
		static constexpr int   kMorphMs = 2600;  // the found fragments become the program
		static constexpr int   kEndMs = 1400;    // a test run plays out before the game ends
		static constexpr int   kLostMs = 600;    // the last wrong grab flashes before the game ends

		struct Frag
		{
			std::string name;     // FIREWALL, ACCESS, ...
			std::string lines[4]; // line 0 is the comment; '$' marks where a slot's word goes
		};
		struct Slot
		{
			int                      frag = 0, line = 1;
			std::vector<std::string> opts;
			int                      orig = 0, cur = 0;
			std::string              sol;  // a word of a known solution
		};
		struct Note
		{
			int         frag = 0, line = 0;
			std::string text;
			int         kind = kGood;
			int         order = 0;  // when it lights up in the run
		};
		struct Card
		{
			std::string tag;
			int         target = -1;  // 0..2: one of the wanted fragments
			int         pool = -1;    // otherwise a harmless fragment of the pool
			bool        ice = false, decoy = false, taken = false;
		};

		void SetLanguage(bool a_de) { m_de = a_de; }
		void Start(const StreamConfig& a_cfg, uint64_t a_seed);
		void Elapse(int a_ms);
		void Stop();

		// ---- stage 1 ----
		void MoveWindow(int a_dRow, int a_dCol);
		bool SetWindow(long a_row, int a_col);  // to a card; false: not one that can be chosen now
		bool CanChoose(long a_row) const { return RowY(a_row) >= kTop && RowY(a_row) <= kBottom - kCardH * 0.5f; }
		Grab TakeCard();
		Card CardAt(long a_row, int a_col) const;
		float RowY(long a_row) const { return kTop + 4 + float(a_row) * kPitch - Shown(); }
		long  FirstRow() const;  // the first row (partly) on screen
		long  SelRow() const { return m_selRow; }
		int   SelCol() const { return m_selCol; }
		int   Found() const { return m_found; }
		int   AttemptsLeft() const { return m_attempts; }
		int   Attempts() const { return m_cfg.attempts; }
		const std::string& TargetTag(int i) const { return m_tags[std::size_t(i)]; }
		// the text of a card: a wanted fragment (with the slots' original words), a look-alike or one of the pool
		std::vector<std::string> CardLines(const Card& a_card) const;
		static float ColX(int a_col) { return kLeft + float(a_col) * (kColW + kColGap); }

		// ---- stage 2 ----
		const Frag&              Fragment(int i) const { return m_frags[std::size_t(i)]; }
		const std::vector<Slot>& Slots() const { return m_slots; }
		// a line split at its slot: the text before, the slot's current word, the text after; -1 when it has none
		int  LineParts(int a_frag, int a_line, std::string& a_pre, std::string& a_word, std::string& a_post) const;
		int  Cursor() const { return m_cursor; }  // a slot, or Slots().size() for the run button
		bool PopupOpen() const { return m_popup; }
		int  PopupSel() const { return m_popSel; }
		void Step(int a_d);                       // the next or previous slot (or the run button)
		void StepLine(int a_d);                   // to a slot in another line
		bool Enter();                             // opens the choice, takes a word, or runs; false: not allowed
		void PopupStep(int a_d);
		bool SetCursor(int a_i);                  // to a slot or the run button (closes the choice)
		bool SetPopup(int a_i);                   // to a word of the open choice
		void ClosePopup() { m_popup = false; }
		int  Changed() const;                     // words that differ from the original
		int  Rights() const { return m_cfg.rights; }
		int  RunsLeft() const { return m_runs; }
		int  Runs() const { return m_cfg.runs; }
		const std::vector<Note>& Notes() const { return m_notes; }
		int  GoalState(int i) const { return m_goal[i]; }  // 0 not run yet, 1 met, 2 missed
		bool Ran() const { return m_ran; }
		int  RunAge() const { return m_clock - m_runAt; }

		// ---- both ----
		Phase Stage() const { return m_phase; }
		int   Clock() const { return m_clock; }  // ms of play (stops when it ends)
		int   MorphAge() const { return m_clock - m_morphAt; }
		int   LastGrabAge() const { return m_clock - m_grabAt; }
		Grab  LastGrab() const { return m_lastGrab; }
		long  LastGrabRow() const { return m_grabRow; }
		int   LastGrabCol() const { return m_grabCol; }
		int   FoundRow(int i) const { return int(m_foundRow[i]); }
		bool  Over() const { return m_phase == kDone; }
		bool  Won() const { return m_won; }
		int   TimeMs() const { return m_phase >= kMorph ? m_cfg.time2Ms : m_cfg.time1Ms; }
		int   TimeLeftMs() const { return m_phase >= kMorph ? m_left2 : m_left1; }
		bool  Animated() const { return m_phase == kStream || m_phase == kMorph || m_phase == kEnding; }
		int   Scenario() const { return m_scenario; }

		// keys that win from now on (stage 1: grabs on screen; stage 2: the known solution and a run)
		std::vector<int> WinKeys() const;

	private:
		uint64_t Hash(long a_row, int a_col, int a_salt) const;
		void     Normalize();
		void     Evaluate();
		void     End(bool a_won, int a_delay);

		StreamConfig             m_cfg;
		uint64_t                 m_seed = 0;
		bool                     m_de = true;
		Phase                    m_phase = kStream;
		int                      m_clock = 0, m_left1 = 0, m_left2 = 0;
		float                    m_scroll = 0;
		long                     m_selRow = 0;
		int                      m_selCol = 1;
		int                      m_found = 0, m_attempts = 0;
		std::string              m_tags[3];
		std::vector<std::pair<long, int>> m_taken;
		long                     m_foundRow[3] = { 0, 0, 0 };
		int                      m_foundCol[3] = { 0, 0, 0 };
		Grab                     m_lastGrab = kNothing;
		int                      m_grabAt = -100000, m_morphAt = -100000, m_runAt = -100000, m_endAt = 0;
		long                     m_grabRow = 0;
		int                      m_grabCol = 0;

		int                      m_scenario = 0;
		Frag                     m_frags[3];
		std::vector<Slot>        m_slots;
		int                      m_cursor = 0, m_popSel = 0, m_runs = 0;
		bool                     m_popup = false, m_ran = false, m_won = false;
		int                      m_goal[3] = { 0, 0, 0 };
		std::vector<Note>        m_notes;

	public:
		int FoundCol(int i) const { return m_foundCol[i]; }
	};
}
