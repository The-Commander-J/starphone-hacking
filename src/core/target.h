// What the player looks at: a locked door, container or terminal, as the game describes it (src/game.cpp finds it).
#pragma once

#include <algorithm>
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
		float       sizeM[3] = { 0, 0, 0 };  // width, height, depth in metres (the base object's bounds); 0 = not known
		std::string model;                   // the base object's model path (for the wireframe's shape)
	};

	// The lock's stored level (as Papyrus GetLockLevel / SetLockLevel count it, Starfield Creation Kit wiki) as a
	// LockLevel: up to 25 novice, 50 advanced, 75 expert, 100 master; 101 / 251 barred, 252 chained, 253 terminal,
	// 254 inaccessible, 255 requires key.
	inline int LevelFromRaw(int a_raw)
	{
		const int v = a_raw & 0xFF;
		switch (v) {
		case 255: return kRequiresKey;
		case 254: return kInaccessible;
		case 253: return kTerminalControlled;
		case 252: return kChained;
		case 251:
		case 101: return kBarred;
		default: break;
		}
		if (v <= 25) return kNovice;
		if (v <= 50) return kAdvanced;
		if (v <= 75) return kExpert;
		if (v <= 100) return kMaster;
		return kInaccessible;  // unknown: leave it shut
	}

	// What is around the player, as the scanner's echo: per kind of object a strength (0 nothing .. 1 strong: near and
	// straight ahead) and where it lies across the view (-1 left .. 1 right). Gathered in the same pass over the cell
	// that looks for a target: no script runs for it.
	enum Band : int { kBandDoor, kBandContainer, kBandTerminal, kBandFurniture, kBandStatic, kBandActor, kBandActivator, kBandLockedFar, kBands };
	struct Ambient
	{
		float strength[kBands] = {};
		float bearing[kBands] = {};
		int   aimed = -1;      // the band of the object the line of sight hits (nothing to hack there), -1 none
		float aimedDist = 0;   // metres to it
	};

	// the app opens only what a digipick could open: novice .. master
	inline bool Hackable(int a_level) { return a_level >= kNovice && a_level <= kMaster; }
	// as in the game: a digipick needs Security rank 1 for advanced locks, 2 for expert, 3 for master (rank -1: not known)
	inline bool SkillAllows(int a_level, int a_rank) { return a_rank < 0 || a_level <= a_rank; }

	// the game, as the app needs it (the plugin talks to CommonLibSF; the tests fake it)
	class Game
	{
	public:
		virtual ~Game() = default;
		// the locked object in front of the player (crosshair direction, a few metres); false if there is none
		virtual bool FindTarget(Target& a_target) = 0;
		// unlocks the reference; false with a reason if it is gone or cannot be unlocked
		virtual bool Unlock(uint32_t a_formId, std::string& a_why) = 0;
		// the echo of the surroundings from the last FindTarget; false if not known
		virtual bool GetAmbient(Ambient&) { return false; }
		// digipicks in the player's inventory; -1 not known
		virtual int Digipicks() { return -1; }
		// the manual way set off the lock's alarm: people near it act as if they caught the player trespassing (they
		// come, and those of a faction with a crime faction hand out a bounty, as in the game); returns how many, -1 failed
		virtual int RaiseAlarm(uint32_t) { return -1; }
		// the player's rank in the Security skill (0 none .. 4); -1 not known (then every lock is allowed)
		virtual int SecurityRank() { return -1; }
		// takes one digipick from the player; false with a reason
		virtual bool TakeDigipick(std::string& a_why)
		{
			a_why = "not available";
			return false;
		}
	};
}
