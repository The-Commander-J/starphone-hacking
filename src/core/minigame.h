// A mini game for one kind of object. The app asks MakeMiniGame() which game a door, a container or a terminal gets;
// a new game only needs a class of its own and a line there.
#pragma once

#include "core/style.h"
#include "core/target.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Hack
{
	// the phone's keys (StarPhoneAPI.h)
	enum KeyCode { kUp = 1, kDown = 2, kLeft = 3, kRight = 4, kEnter = 5, kBack = 6 };

	struct GoalInfo
	{
		enum State { kOpen, kDone, kFailed };
		std::string              id;     // "lock" (must be reached to open), "digipick" (keep the digipick)
		std::string              label;  // shown, upper case
		bool                     required = false;
		State                    state = kOpen;
		std::vector<std::string> codes;
		int                      matched = 0;  // codes at the end of the buffer that already start the sequence
	};

	// the manual way's alarm, for the games that show it (level -1: not shown)
	struct AlarmInfo
	{
		float level = -1;    // 0..1
		float next = 0;      // what one more failed try adds
		bool  raised = false;
		bool  de = true;
	};

	inline constexpr int kMiniTarget = 10000;  // the first id of the games' own mouse targets

	class MiniGame
	{
	public:
		using Painter = std::function<void(Canvas&, const Layout&, int a_tMs)>;
		void SetAlarm(const AlarmInfo& a_alarm) { m_alarm = a_alarm; }

		virtual ~MiniGame() = default;
		virtual std::string Id() const = 0;
		virtual std::string Name(bool a_de) const = 0;
		// the language of texts made in the game itself (before Start)
		virtual void SetLanguage(bool) {}
		// how long the screen takes to build after the connect box (keys wait for it); the painter gets the time since
		// the build started
		virtual int IntroMs() const { return 1000; }
		// a new round for a lock level (0 novice .. 3 master)
		virtual void Start(int a_level, bool a_timeLimit, uint64_t a_seed) = 0;
		// a key while the game is on screen (Back is the app's); a_nowMs: the app's clock, for effects
		virtual bool Key(int a_key, int a_nowMs) = 0;
		// the mouse is over something the picture named (its id, from kMiniTarget on): true when that is chosen now. A click
		// goes on with Enter then
		virtual bool PointAt(int, bool /* a_click */, int /* a_nowMs */) { return false; }
		virtual void Elapse(int a_ms) = 0;
		virtual bool Over() const = 0;
		virtual bool Won() const = 0;
		virtual void Stop() = 0;
		virtual int  TimeLeftMs() const = 0;
		virtual int  TimeMs() const = 0;  // 0 = no limit
		virtual std::vector<GoalInfo> Goals(bool a_de) const = 0;
		virtual std::vector<std::string> Buffer() const = 0;
		virtual int  BufferMax() const = 0;
		virtual std::string BufferLabel(bool a_de) const { return a_de ? "PUFFER" : "BUFFER"; }
		// one line for the result screen (upper case); empty: the app's own
		virtual std::string Summary(bool) const { return ""; }
		// what the last key did, for sounds: "wrong", "bonus" or ""
		virtual std::string Feedback() const { return ""; }
		// true while the picture moves by itself (redraws keep running even with effects off)
		virtual bool Animating() const { return false; }
		// the play area below the header, as a copy of the state (drawn on the worker)
		virtual Painter Paint(bool a_de, int a_nowMs) const = 0;
		virtual Prompts Keys(bool a_de, const std::string& a_backKey) const = 0;
		// keys that win from the start of a round (the tests play with them)
		virtual std::vector<int> WinningKeys() const = 0;

	protected:
		AlarmInfo m_alarm;
	};

	// the game for a kind of object: doors get the conduit grid, terminals the memory dump, the rest the code grid
	std::unique_ptr<MiniGame> MakeMiniGame(Kind a_kind);
	// by id ("codegrid", "memdump", "pipes", "datastream"); nullptr if unknown
	std::unique_ptr<MiniGame> MakeMiniGameById(const std::string& a_id);
	// the manual way in, for any lock and without a digipick
	inline constexpr const char* kManualGame = "datastream";
	// the manual way plays two levels above the lock, to stay harder than a digipick: novice -> expert, advanced and up -> master
	inline int ManualLevel(int a_lock, bool a_manual) { return a_manual ? (a_lock + 2 < int(kMaster) ? a_lock + 2 : int(kMaster)) : a_lock; }
}
