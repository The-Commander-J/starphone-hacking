// Finding and unlocking locks with CommonLibSF.
//
// Only what CommonLibSF has for the running game version is used: the references of the player's cell, their base
// object's form type, the lock data in the reference's extra data (ExtraLock / REFR_LOCK) and the Papyrus VM.
// REFR_LOCK::GetLockLevel and TESObjectREFR::GetLock / AddLockChange have no address in CommonLibSF yet, so the lock
// is read from its extra data and opened through the game's own script function ObjectReference.Lock(false, false, true), which
// also records the change in the save. The lock flag is cleared at once as well, so the object opens right away.

#include "game.h"

#include "RE/Starfield.h"
#include "SFSE/SFSE.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace GameSide
{
	namespace
	{
		// where the search is, for the log when something in the game's data does not look as expected
		const char* volatile g_step = "";

		// runs a_fn under structured exception handling: an access violation in the game's data ends up in the log
		// instead of crashing the game (no C++ objects in here, as __try needs)
		int Guarded(int (*a_fn)(void*), void* a_ctx)
		{
			__try {
				return a_fn(a_ctx);
			} __except (1 /* EXCEPTION_EXECUTE_HANDLER */) {
				return -1000;
			}
		}

		RE::REFR_LOCK* LockOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || !a_ref->extraDataList) return nullptr;
			auto* extra = a_ref->extraDataList->GetByType<RE::ExtraLock>();
			return extra ? extra->lock : nullptr;
		}

		Hack::Kind KindOf(RE::TESObjectREFR* a_ref)
		{
			const auto base = a_ref->GetBaseObject();
			if (!base) return Hack::Kind::kOther;
			switch (base->GetFormType()) {
			case RE::FormType::kDOOR: return Hack::Kind::kDoor;
			case RE::FormType::kCONT: return Hack::Kind::kContainer;
			case RE::FormType::kTERM: return Hack::Kind::kTerminal;
			default: return Hack::Kind::kOther;
			}
		}

		struct Candidate
		{
			RE::TESObjectREFR* ref = nullptr;
			float              score = 1e9f, dist = 0;
		};

		// the best locked reference in front of the player, for one guess of the unit size
		Candidate Search(RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_dir, float a_unit, int& a_seen)
		{
			Candidate best;
			const float range = 4.5f * a_unit;      // metres the app looks ahead
			const float aside = 1.2f * a_unit;      // how far beside the line of sight a target may be
			// no cell lock: this runs on the game thread, and a lock held when the guard catches a fault would stay held
			for (const auto& a_ptr : a_cell->references) {
				g_step = "reference";
				RE::TESObjectREFR* ref = a_ptr.get();
				if (!ref || ref->IsDisabled() || ref->IsDeleted() || ref->IsPlayerRef()) continue;
				g_step = "extra data";
				const auto* lock = LockOf(ref);
				if (!lock || !lock->IsLocked()) continue;
				++a_seen;
				g_step = "base object";
				const auto  kind = KindOf(ref);
				const auto  pos = ref->GetPosition();
				// aim at the middle of the object, not at its foot
				const float lift = (kind == Hack::Kind::kDoor ? 1.0f : (kind == Hack::Kind::kContainer ? 0.4f : 0.9f)) * a_unit;
				const float vx = pos.x - a_eye.x, vy = pos.y - a_eye.y, vz = pos.z + lift - a_eye.z;
				const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
				if (dist > range) continue;
				const float along = vx * a_dir.x + vy * a_dir.y + vz * a_dir.z;
				if (along <= 0) continue;  // behind the player
				const float off = std::sqrt(std::max(0.0f, dist * dist - along * along));
				if (off > aside + 0.25f * along) continue;
				const float score = off + 0.15f * along;
				if (score < best.score) best = { ref, score, dist / a_unit };
				continue;
			}
			return best;
		}
	}

	struct FindCtx
	{
		StarfieldGame* self;
		Hack::Target*  target;
	};

	bool StarfieldGame::FindTarget(Hack::Target& a_target)
	{
		FindCtx ctx{ this, &a_target };
		REX::INFO("target: searching");
		const int r = Guarded([](void* a) -> int {
			auto* c = static_cast<FindCtx*>(a);
			return c->self->FindTargetUnguarded(*c->target) ? 1 : 0;
		}, &ctx);
		if (r == -1000) {
			REX::ERROR("target: the search crashed at \"{}\" (the game's data is not where CommonLibSF expects it)", static_cast<const char*>(g_step));
			a_target = {};
			return false;
		}
		return r == 1;
	}

	bool StarfieldGame::FindTargetUnguarded(Hack::Target& a_target)
	{
		a_target = {};
		g_step = "player";
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->parentCell : nullptr;
		REX::INFO("target: player {}, cell {}", static_cast<const void*>(player), static_cast<const void*>(cell));
		if (!cell) return false;
		g_step = "cell references";
		REX::INFO("target: {} references in the cell", cell->references.size());
		g_step = "position";
		const auto  pos = player->GetPosition();
		const float pitch = player->GetAngleX(), yaw = player->GetAngleZ();
		const RE::NiPoint3 dir{ std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };

		// the game's unit: tried in metres first, then in the old Bethesda units; the one that finds something stays
		Candidate best;
		int       seen = 0;
		for (const float unit : { m_unitsPerMetre > 0 ? m_unitsPerMetre : 1.0f, m_unitsPerMetre > 0 ? 0.0f : 70.0f }) {
			if (unit <= 0) continue;
			const RE::NiPoint3 eye{ pos.x, pos.y, pos.z + 1.6f * unit };
			seen = 0;
			g_step = "references";
			best = Search(cell, eye, dir, unit, seen);
			if (best.ref) {
				if (m_unitsPerMetre <= 0) {
					m_unitsPerMetre = unit;
					REX::INFO("target: the game's unit is {} per metre", unit);
				}
				break;
			}
		}
		REX::INFO("target: {} locked references in the cell, pos ({:.1f}, {:.1f}, {:.1f}), yaw {:.2f}, pitch {:.2f}", seen, pos.x, pos.y, pos.z, yaw, pitch);
		if (!best.ref) return false;

		g_step = "target details";
		auto* ref = best.ref;
		const auto* lock = LockOf(ref);
		a_target.found = true;
		a_target.formId = ref->GetFormID();
		a_target.kind = KindOf(ref);
		const int raw = lock ? int(static_cast<uint8_t>(lock->baseLevel)) : 0;
		a_target.level = Hack::LevelFromRaw(raw);
		REX::INFO("target: lock raw level {} (leveled {}, key {})", raw, lock && lock->flags.all(RE::REFR_LOCK::Flag::kLeveled),
			lock && lock->key ? "yes" : "no");
		a_target.distM = best.dist;
		g_step = "name";
		if (const char* name = ref->GetDisplayFullName(); name && *name) a_target.name = name;
		REX::INFO("target: {:08X} kind {} level {} at {:.1f} m \"{}\"", a_target.formId, int(a_target.kind), a_target.level, a_target.distM,
			a_target.name);
		return true;
	}

	struct UnlockCtx
	{
		StarfieldGame* self;
		uint32_t       id;
		std::string*   why;
	};

	bool StarfieldGame::Unlock(uint32_t a_formId, std::string& a_why)
	{
		UnlockCtx ctx{ this, a_formId, &a_why };
		const int r = Guarded([](void* a) -> int {
			auto* c = static_cast<UnlockCtx*>(a);
			return c->self->UnlockUnguarded(c->id, *c->why) ? 1 : 0;
		}, &ctx);
		if (r == -1000) {
			REX::ERROR("unlock: crashed at \"{}\"", static_cast<const char*>(g_step));
			a_why = "Fehler beim Aufschließen (siehe Log).";
			return false;
		}
		return r == 1;
	}

	bool StarfieldGame::UnlockUnguarded(uint32_t a_formId, std::string& a_why)
	{
		g_step = "lookup";
		auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_formId);
		if (!ref || ref->IsDeleted()) {
			a_why = "Das Objekt ist nicht mehr da.";
			return false;
		}
		auto* lock = LockOf(ref);
		if (!lock) {
			a_why = "Das Objekt hat kein Schloss mehr.";
			return false;
		}
		if (!lock->IsLocked()) return true;

		// the game's script function: keeps the change in the save
		g_step = "script";
		bool script = false;
		if (auto* game = RE::GameVM::GetSingleton(); game) {
			if (auto* vm = game->GetVM(); vm) {
				RE::BSScript::Variable self;
				RE::BSScript::PackVariable(self, static_cast<const RE::TESObjectREFR*>(ref));
				if (self.is<RE::BSScript::Object>()) {
					const auto object = RE::BSScript::get<RE::BSScript::Object>(self);
					const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
					script = vm->DispatchMethodCall(object, "Lock",
						[](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
							// Lock(bool abLock, bool abAsOwner, bool abTraverseLinkedLockables), Creation Kit wiki
							a_args.resize(3);
							a_args[0] = false;  // abLock
							a_args[1] = false;  // abAsOwner
							a_args[2] = true;   // linked locks (double doors) too
							return true;
						},
						none, 0);
				}
			}
		}
		REX::INFO("unlock {:08X}: script call {}", a_formId, script ? "queued" : "not possible");
		g_step = "lock flag";
		lock->SetLocked(false);
		return true;
	}
}
