// A mini game for one kind of object. The app asks MakeMiniGame() which game a door, a container or a terminal gets;
// today every kind gets the code grid, and a new game only needs a class of its own and a line there.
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

	class MiniGame
	{
	public:
		using Painter = std::function<void(Canvas&, const Layout&, int a_tMs)>;

		virtual ~MiniGame() = default;
		virtual std::string Id() const = 0;
		virtual std::string Name(bool a_de) const = 0;
		// a new round for a lock level (0 novice .. 3 master)
		virtual void Start(int a_level, bool a_timeLimit, uint64_t a_seed) = 0;
		// a key while the game is on screen (Back is the app's); a_nowMs: the app's clock, for effects
		virtual bool Key(int a_key, int a_nowMs) = 0;
		virtual void Elapse(int a_ms) = 0;
		virtual bool Over() const = 0;
		virtual bool Won() const = 0;
		virtual void Stop() = 0;
		virtual int  TimeLeftMs() const = 0;
		virtual int  TimeMs() const = 0;  // 0 = no limit
		virtual std::vector<GoalInfo> Goals(bool a_de) const = 0;
		virtual std::vector<std::string> Buffer() const = 0;
		virtual int  BufferMax() const = 0;
		// the play area below the header, as a copy of the state (drawn on the worker)
		virtual Painter Paint(bool a_de, int a_nowMs) const = 0;
		virtual Prompts Keys(bool a_de, const std::string& a_backKey) const = 0;
		// keys that win from the start of a round (the tests play with them)
		virtual std::vector<int> WinningKeys() const = 0;
	};

	std::unique_ptr<MiniGame> MakeMiniGame(Kind a_kind);
}
