// The game side of the app: finds the locked reference the player looks at and unlocks it (CommonLibSF).
#pragma once

#include "core/target.h"

#include <format>
#include <string>
#include <utility>

namespace GameSide
{
	class StarfieldGame : public Hack::Game
	{
	public:
		bool FindTarget(Hack::Target& a_target) override;
		bool Unlock(uint32_t a_formId, std::string& a_why) override;
		int  Digipicks() override;
		bool TakeDigipick(std::string& a_why) override;
		bool GetAmbient(Hack::Ambient& a_out) override;
		int  SecurityRank() override;
		int  RaiseAlarm(uint32_t a_formId) override;
		int  RaiseAlarmUnguarded(uint32_t a_formId);

		// the work, without the guard (public for the guard's callbacks)
		bool FindTargetUnguarded(Hack::Target& a_target);
		bool UnlockUnguarded(uint32_t a_formId, std::string& a_why);
		int  DigipicksUnguarded();
		int  SecurityRankUnguarded();
		bool TakeDigipickUnguarded(std::string& a_why);

		// a line for the log; the lines of a search are written only when its result changed (the app scans often)
		template <class... A>
		void Trace(std::format_string<A...> a_fmt, A&&... a_args)
		{
			m_trace += std::format(a_fmt, std::forward<A>(a_args)...);
			m_trace += '\n';
		}

	private:
		std::string m_trace;
		uint32_t    m_lastId = 0xFFFFFFFF;
		Hack::Ambient m_ambient;
		bool          m_hasAmbient = false;
		void*         m_securityPerk = nullptr;  // RE::BGSPerk of the Security skill, found once
		bool          m_securityTried = false;
		int           m_lastRank = -2;
		float m_unitsPerMetre = 0;  // 0 = not known yet (1 if the game works in metres, about 70 in old Bethesda units)
	};
}
