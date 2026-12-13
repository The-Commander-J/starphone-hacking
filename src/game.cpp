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
#include <cstring>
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

		// ---- the references of a cell ----
		// CommonLibSF's TESObjectCELL::references is not at the right place in the current game version, so the app
		// looks for the array itself: { uint32 size, uint32 capacity, TESObjectREFR** data } whose entries point back
		// to the cell (TESObjectREFR::parentCell). Every read is guarded.

		bool SafeRead(const void* a_from, void* a_to, std::size_t a_n)
		{
			__try {
				std::memcpy(a_to, a_from, a_n);
				return true;
			} __except (1) {
				return false;
			}
		}

		constexpr std::ptrdiff_t kParentCell = 0xB0;  // TESObjectREFR::parentCell (CommonLibSF; matches the player)

		struct RefArray
		{
			RE::TESObjectREFR* const* data = nullptr;
			uint32_t                  size = 0;
		};

		std::ptrdiff_t g_refsOffset = -1;

		bool ReadArray(const RE::TESObjectCELL* a_cell, std::ptrdiff_t a_off, RefArray& a_out)
		{
			struct Raw
			{
				uint32_t size, capacity;
				void*    data;
			} raw{};
			if (!SafeRead(reinterpret_cast<const char*>(a_cell) + a_off, &raw, sizeof(raw))) return false;
			if (raw.size == 0 || raw.size > raw.capacity || raw.capacity > 500000 || !raw.data) return false;
			if ((reinterpret_cast<uintptr_t>(raw.data) & 7) != 0) return false;
			// the entries must point back to the cell
			int checked = 0, back = 0;
			for (uint32_t i = 0; i < raw.size && checked < 24; ++i) {
				void* ref = nullptr;
				if (!SafeRead(static_cast<char*>(raw.data) + i * sizeof(void*), &ref, sizeof(ref))) return false;
				if (!ref) continue;
				++checked;
				void* parent = nullptr;
				if (SafeRead(static_cast<char*>(ref) + kParentCell, &parent, sizeof(parent)) && parent == a_cell) ++back;
			}
			if (back < std::min(2, checked) || back * 2 < checked || checked == 0) return false;
			a_out.data = static_cast<RE::TESObjectREFR* const*>(raw.data);
			a_out.size = raw.size;
			return true;
		}

		bool CellReferences(const RE::TESObjectCELL* a_cell, RefArray& a_out)
		{
			if (g_refsOffset >= 0 && ReadArray(a_cell, g_refsOffset, a_out)) return true;
			for (std::ptrdiff_t off = 0x40; off <= 0x400; off += 8) {
				if (ReadArray(a_cell, off, a_out)) {
					if (off != g_refsOffset) REX::INFO("target: the cell's references are at offset 0x{:X} ({} of them)", off, a_out.size);
					g_refsOffset = off;
					return true;
				}
			}
			return false;
		}

		// ---- one reference ----

		struct Eval
		{
			RE::TESObjectREFR* ref;
			RE::NiPoint3       eye, dir;
			float              unit;
			Candidate*         best;
			int*               seen;
		};

		int EvalRef(void* a_ctx)
		{
			auto& e = *static_cast<Eval*>(a_ctx);
			RE::TESObjectREFR* ref = e.ref;
			if (ref->IsDisabled() || ref->IsDeleted() || ref->IsPlayerRef()) return 0;
			const auto* lock = LockOf(ref);
			if (!lock || !lock->IsLocked()) return 0;
			++*e.seen;
			const auto  kind = KindOf(ref);
			const auto  pos = ref->GetPosition();
			const float range = 4.5f * e.unit;  // metres the app looks ahead
			const float aside = 1.2f * e.unit;  // how far beside the line of sight a target may be
			// aim at the middle of the object, not at its foot
			const float lift = (kind == Hack::Kind::kDoor ? 1.0f : (kind == Hack::Kind::kContainer ? 0.4f : 0.9f)) * e.unit;
			const float vx = pos.x - e.eye.x, vy = pos.y - e.eye.y, vz = pos.z + lift - e.eye.z;
			const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
			if (dist > range) return 0;
			const float along = vx * e.dir.x + vy * e.dir.y + vz * e.dir.z;
			if (along <= 0) return 0;  // behind the player
			const float off = std::sqrt(std::max(0.0f, dist * dist - along * along));
			if (off > aside + 0.25f * along) return 0;
			const float score = off + 0.15f * along;
			if (score < e.best->score) *e.best = { ref, score, dist / e.unit };
			return 1;
		}

		// the best locked reference in front of the player, for one guess of the unit size
		Candidate Search(const RefArray& a_refs, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_dir, float a_unit, int& a_seen, int& a_faults)
		{
			Candidate best;
			for (uint32_t i = 0; i < a_refs.size; ++i) {
				RE::TESObjectREFR* ref = nullptr;
				if (!SafeRead(a_refs.data + i, &ref, sizeof(ref)) || !ref) continue;
				Eval e{ ref, a_eye, a_dir, a_unit, &best, &a_seen };
				if (Guarded(EvalRef, &e) == -1000) ++a_faults;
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
		m_trace.clear();
		const int r = Guarded([](void* a) -> int {
			auto* c = static_cast<FindCtx*>(a);
			return c->self->FindTargetUnguarded(*c->target) ? 1 : 0;
		}, &ctx);
		const uint32_t id = r == 1 ? a_target.formId : 0;
		if (id != m_lastId || r == -1000) {
			std::size_t from = 0;
			for (std::size_t nl = m_trace.find('\n'); nl != std::string::npos; from = nl + 1, nl = m_trace.find('\n', from))
				REX::INFO("{}", m_trace.substr(from, nl - from));
			if (r == 0) REX::INFO("target: none in sight");
		}
		m_lastId = id;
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
		Trace("target: player {}, cell {}", static_cast<const void*>(player), static_cast<const void*>(cell));
		if (!cell) return false;
		g_step = "cell references";
		RefArray refs;
		if (!CellReferences(cell, refs)) {
			REX::WARN("target: the cell's references were not found");
			return false;
		}
		g_step = "position";
		const auto  pos = player->GetPosition();
		const float pitch = player->GetAngleX(), yaw = player->GetAngleZ();
		const RE::NiPoint3 dir{ std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };

		// the game's unit: tried in metres first, then in the old Bethesda units; the one that finds something stays
		Candidate best;
		int       seen = 0, faults = 0;
		for (const float unit : { m_unitsPerMetre > 0 ? m_unitsPerMetre : 1.0f, m_unitsPerMetre > 0 ? 0.0f : 70.0f }) {
			if (unit <= 0) continue;
			const RE::NiPoint3 eye{ pos.x, pos.y, pos.z + 1.6f * unit };
			seen = 0, faults = 0;
			g_step = "references";
			best = Search(refs, eye, dir, unit, seen, faults);
			if (best.ref) {
				if (m_unitsPerMetre <= 0) {
					m_unitsPerMetre = unit;
					REX::INFO("target: the game's unit is {} per metre", unit);
				}
				break;
			}
		}
		Trace("target: {} references, {} locked, {} unreadable, pos ({:.1f}, {:.1f}, {:.1f}), yaw {:.2f}, pitch {:.2f}", refs.size, seen, faults, pos.x, pos.y, pos.z, yaw, pitch);
		if (!best.ref) return false;

		g_step = "target details";
		auto* ref = best.ref;
		const auto* lock = LockOf(ref);
		a_target.found = true;
		a_target.formId = ref->GetFormID();
		a_target.kind = KindOf(ref);
		const int raw = lock ? int(static_cast<uint8_t>(lock->baseLevel)) : 0;
		a_target.level = Hack::LevelFromRaw(raw);
		Trace("target: lock raw level {} (leveled {}, key {})", raw, lock && lock->flags.all(RE::REFR_LOCK::Flag::kLeveled),
			lock && lock->key ? "yes" : "no");
		a_target.distM = best.dist;
		g_step = "bounds";
		if (const auto base = ref->GetBaseObject(); base) {
			const float unit = m_unitsPerMetre > 0 ? m_unitsPerMetre : 1.0f;
			float       scale = 1.0f;
			if (ref->scale >= 10 && ref->scale <= 1000) scale = float(ref->scale) / 100.0f;  // stored in percent
			const float ex = (base->boundMax.x - base->boundMin.x) * scale / unit, ey = (base->boundMax.y - base->boundMin.y) * scale / unit,
						ez = (base->boundMax.z - base->boundMin.z) * scale / unit;
			const bool sane = ex > 0.05f && ey > 0.02f && ez > 0.05f && ex < 40 && ey < 40 && ez < 40;
			if (sane) {
				a_target.sizeM[0] = std::max(ex, ey);  // the wide side faces the player
				a_target.sizeM[1] = ez;
				a_target.sizeM[2] = std::min(ex, ey);
			}
			Trace("target: bounds {:.2f} x {:.2f} x {:.2f} m (raw scale {})", ex, ey, ez, ref->scale);
			g_step = "model";
			const RE::TESModel* model = nullptr;
			switch (base->GetFormType()) {
			case RE::FormType::kDOOR: model = static_cast<const RE::TESObjectDOOR*>(base.get()); break;
			case RE::FormType::kCONT: model = static_cast<const RE::TESObjectCONT*>(base.get()); break;
			case RE::FormType::kTERM: model = static_cast<const RE::BGSTerminal*>(base.get()); break;
			default: break;
			}
			if (model && !model->model.empty()) a_target.model = model->model.c_str();
			Trace("target: model \"{}\"", a_target.model);
		}
		g_step = "name";
		if (const char* name = ref->GetDisplayFullName(); name && *name) a_target.name = name;
		Trace("target: {:08X} kind {} level {} at {:.1f} m \"{}\"", a_target.formId, int(a_target.kind), a_target.level, a_target.distM,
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

	// ---- digipicks: counted in the player's inventory and taken with the game's own script function, so the app needs
	// no StarPhone permission for them ----

	constexpr uint32_t kDigipickId = 0x0000000A;

	int StarfieldGame::Digipicks()
	{
		const int r = Guarded([](void* a) -> int { return static_cast<StarfieldGame*>(a)->DigipicksUnguarded(); }, this);
		if (r == -1000) {
			REX::ERROR("digipicks: crashed at \"{}\"", static_cast<const char*>(g_step));
			return -1;
		}
		return r;
	}

	int StarfieldGame::DigipicksUnguarded()
	{
		g_step = "digipicks: player";
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return -1;
		g_step = "digipicks: inventory";
		int count = 0;
		player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
			if (a_item.object && a_item.object->GetFormID() == kDigipickId)
				for (const auto& st : a_item.stacks) count += int(st.count);
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return count;
	}

	struct TakeCtx
	{
		StarfieldGame* self;
		std::string*   why;
	};

	bool StarfieldGame::TakeDigipick(std::string& a_why)
	{
		TakeCtx   ctx{ this, &a_why };
		const int r = Guarded([](void* a) -> int {
			auto* c = static_cast<TakeCtx*>(a);
			return c->self->TakeDigipickUnguarded(*c->why) ? 1 : 0;
		}, &ctx);
		if (r == -1000) {
			REX::ERROR("digipick: crashed at \"{}\"", static_cast<const char*>(g_step));
			a_why = "crash";
			return false;
		}
		return r == 1;
	}

	bool StarfieldGame::TakeDigipickUnguarded(std::string& a_why)
	{
		g_step = "digipick: forms";
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* pick = RE::TESForm::LookupByID<RE::TESObjectMISC>(kDigipickId);
		if (!player || !pick) {
			a_why = "no player or no digipick form";
			return false;
		}
		g_step = "digipick: script";
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			a_why = "no script VM";
			return false;
		}
		RE::BSScript::Variable self;
		RE::BSScript::PackVariable(self, static_cast<const RE::TESObjectREFR*>(player));
		if (!self.is<RE::BSScript::Object>()) {
			a_why = "player not bound";
			return false;
		}
		RE::BSScript::Variable item;
		RE::BSScript::PackVariable(item, static_cast<const RE::TESObjectMISC*>(pick));
		const auto object = RE::BSScript::get<RE::BSScript::Object>(self);
		const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
		// ObjectReference.RemoveItem(Form akItemToRemove, int aiCount, bool abSilent, ObjectReference akOtherContainer)
		const bool ok = vm->DispatchMethodCall(object, "RemoveItem",
			[item](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
				a_args.resize(4);
				a_args[0] = item;
				a_args[1] = 1;
				a_args[2] = false;  // show the game's own "removed" message
				a_args[3] = nullptr;
				return true;
			},
			none, 0);
		REX::INFO("digipick: RemoveItem {}", ok ? "queued" : "not possible");
		if (!ok) a_why = "script call failed";
		return ok;
	}
}
