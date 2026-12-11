// The game side of the app: finds the locked reference the player looks at and unlocks it (CommonLibSF).
#pragma once

#include "core/target.h"

namespace GameSide
{
	class StarfieldGame : public Hack::Game
	{
	public:
		bool FindTarget(Hack::Target& a_target) override;
		bool Unlock(uint32_t a_formId, std::string& a_why) override;

	private:
		float m_unitsPerMetre = 0;  // 0 = not known yet (1 if the game works in metres, about 70 in old Bethesda units)
	};
}
