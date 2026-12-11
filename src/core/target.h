// What the player looks at: a locked door, container or terminal, as the game describes it (src/game.cpp finds it).
#pragma once

#include <cstdint>
#include <string>

namespace Hack
{
	enum class Kind { kDoor, kContainer, kTerminal, kOther };

	// lock levels as the game numbers them (RE::LOCK_LEVEL)
	enum LockLevel : int
	{
		kUnlocked = -1,
		kNovice = 0,
		kAdvanced = 1,
		kExpert = 2,
		kMaster = 3,
		kRequiresKey = 4,
		kInaccessible = 5,
		kTerminalControlled = 6,
		kBarred = 7,
		kChained = 8,
	};

	struct Target
	{
		bool        found = false;
		uint32_t    formId = 0;  // the reference
		std::string name;        // the game's name, may be empty
		Kind        kind = Kind::kOther;
		int         level = kUnlocked;
		float       distM = 0;   // metres from the player
	};

	// the app opens only what a digipick could open: novice .. master
	inline bool Hackable(int a_level) { return a_level >= kNovice && a_level <= kMaster; }

	// the game, as the app needs it (the plugin talks to CommonLibSF; the tests fake it)
	class Game
	{
	public:
		virtual ~Game() = default;
		// the locked object in front of the player (crosshair direction, a few metres); false if there is none
		virtual bool FindTarget(Target& a_target) = 0;
		// unlocks the reference; false with a reason if it is gone or cannot be unlocked
		virtual bool Unlock(uint32_t a_formId, std::string& a_why) = 0;
	};
}
