// Finding and unlocking locks with CommonLibSF.
//
// Only what CommonLibSF has for the running game version is used: the references of the player's cell, their base
// object's form type, the lock data in the reference's extra data (ExtraLock / REFR_LOCK) and the Papyrus VM.
// REFR_LOCK::GetLockLevel and TESObjectREFR::GetLock / AddLockChange have no address in CommonLibSF yet, so the lock
// is read from its extra data and opened through the game's own script function ObjectReference.Lock(false, false, true), which
// also records the change in the save. The lock flag is cleared at once as well, so the object opens right away.

#include "game.h"
#include "core/wire.h"

#include "RE/Starfield.h"
#include "SFSE/SFSE.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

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
			float              hitAt = 1e9f;  // game units along the line of sight where it is hit
		};

		// ---- an object's box: its base object's bounds, scaled and turned with the reference ----
		struct Box
		{
			RE::NiPoint3 min, max;  // local, game units (scaled)
			bool         ok = false;
		};

		float RefScale(const RE::TESObjectREFR* a_ref)
		{
			return a_ref->scale >= 10 && a_ref->scale <= 1000 ? float(a_ref->scale) / 100.0f : 1.0f;  // stored in percent
		}

		Box BoxOf(RE::TESObjectREFR* a_ref, float a_unit)
		{
			Box        b;
			const auto base = a_ref->GetBaseObject();
			if (!base) return b;
			const float sc = RefScale(a_ref);
			b.min = { base->boundMin.x * sc, base->boundMin.y * sc, base->boundMin.z * sc };
			b.max = { base->boundMax.x * sc, base->boundMax.y * sc, base->boundMax.z * sc };
			const float ex = (b.max.x - b.min.x) / a_unit, ey = (b.max.y - b.min.y) / a_unit, ez = (b.max.z - b.min.z) / a_unit;
			b.ok = ex > 0.02f && ey > 0.02f && ez > 0.02f && ex < 60 && ey < 60 && ez < 60;
			return b;
		}

		// a point or direction from the world into the reference's frame (its heading; objects stand upright)
		RE::NiPoint3 ToLocal(const RE::TESObjectREFR* a_ref, RE::NiPoint3 a_v, bool a_point)
		{
			if (a_point) {
				const auto pos = a_ref->GetPosition();
				a_v = { a_v.x - pos.x, a_v.y - pos.y, a_v.z - pos.z };
			}
			// the heading turns clockwise seen from above, as the player's: local forward (0, 1) is world (sin a, cos a)
			const float a = a_ref->GetAngleZ(), c = std::cos(a), s = std::sin(a);
			return { a_v.x * c - a_v.y * s, a_v.x * s + a_v.y * c, a_v.z };
		}

		// where the line of sight enters the box (game units from the eye), or a negative value if it misses;
		// a_inside: the eye is in the box
		float RayBox(const Box& a_box, const RE::NiPoint3& a_o, const RE::NiPoint3& a_d, float a_margin, bool* a_inside = nullptr)
		{
			float       t0 = -1e30f, t1 = 1e30f;
			const float o[3] = { a_o.x, a_o.y, a_o.z }, d[3] = { a_d.x, a_d.y, a_d.z };
			const float lo[3] = { a_box.min.x - a_margin, a_box.min.y - a_margin, a_box.min.z - a_margin };
			const float hi[3] = { a_box.max.x + a_margin, a_box.max.y + a_margin, a_box.max.z + a_margin };
			bool        inside = true;
			for (int i = 0; i < 3; ++i) {
				if (o[i] < lo[i] || o[i] > hi[i]) inside = false;
				if (std::abs(d[i]) < 1e-6f) {
					if (o[i] < lo[i] || o[i] > hi[i]) return -1;
					continue;
				}
				float a = (lo[i] - o[i]) / d[i], b = (hi[i] - o[i]) / d[i];
				if (a > b) std::swap(a, b);
				t0 = std::max(t0, a), t1 = std::min(t1, b);
				if (t0 > t1) return -1;
			}
			if (a_inside) *a_inside = inside;
			if (t1 < 0) return -1;
			return std::max(0.0f, t0);
		}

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

		// ---- where the camera looks ----
		// The player's own X angle stays 0 in Starfield, so the pitch comes from the camera's node: its world rotation
		// holds the view direction in one of its columns (or rows). Which one is found once, while the player looks
		// level (it then matches the heading), and kept.
		int g_camAxis = -1;  // 0..2 column, 3..5 row, +6 negated

		bool CameraDir(float a_yaw, RE::NiPoint3& a_dir, float& a_pitch)
		{
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!cam) return false;
			const void* root = nullptr;
			if (!SafeRead(reinterpret_cast<const char*>(cam) + 0x08, &root, sizeof(root)) || !root) return false;
			float m[16];  // NiTransform world at 0x80 of the node: 3 rows of 4 floats, then the translation
			if (!SafeRead(reinterpret_cast<const char*>(root) + 0x80, m, sizeof(m))) return false;
			auto axis = [&](int i) -> RE::NiPoint3 {
				const int   k = i % 6;
				const float sg = i >= 6 ? -1.0f : 1.0f;
				if (k < 3) return { sg * m[0 * 4 + k], sg * m[1 * 4 + k], sg * m[2 * 4 + k] };
				return { sg * m[(k - 3) * 4 + 0], sg * m[(k - 3) * 4 + 1], sg * m[(k - 3) * 4 + 2] };
			};
			auto unit = [](const RE::NiPoint3& v) {
				const float l = v.x * v.x + v.y * v.y + v.z * v.z;
				return std::isfinite(l) && l > 0.9f && l < 1.1f;
			};
			const RE::NiPoint3 level{ std::sin(a_yaw), std::cos(a_yaw), 0 };
			if (g_camAxis < 0) {
				int   bestI = -1;
				float bestDot = 0.97f;  // only while looking nearly level
				for (int i = 0; i < 12; ++i) {
					const auto v = axis(i);
					if (!unit(v)) continue;
					const float d = v.x * level.x + v.y * level.y + v.z * level.z;
					if (d > bestDot) bestDot = d, bestI = i;
				}
				if (bestI < 0) return false;
				g_camAxis = bestI;
				REX::INFO("target: the camera looks along axis {}", bestI);
			}
			const auto v = axis(g_camAxis);
			if (!unit(v)) return false;
			// a sanity check: the view must still turn with the heading
			const float h = std::sqrt(v.x * v.x + v.y * v.y);
			if (h > 0.2f && (v.x * level.x + v.y * level.y) / h < 0.7f) {
				REX::INFO("target: the camera axis does not follow the heading, looked for again");
				g_camAxis = -1;
				return false;
			}
			a_dir = v;
			a_pitch = std::asin(std::clamp(-v.z, -1.0f, 1.0f));
			return true;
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
			const float range = 2.5f * e.unit;  // metres the app looks ahead: the player stands in front of it
			// the line of sight must really hit the object's box (a hand's width of slack); the nearest hit wins, so an
			// object in front hides one behind it
			if (const Box box = BoxOf(ref, e.unit); box.ok) {
				const auto  o = ToLocal(ref, e.eye, true), d = ToLocal(ref, e.dir, false);
				const float t = RayBox(box, o, d, 0.08f * e.unit);
				if (t < 0 || t > range) return 0;
				const float cx = pos.x - e.eye.x, cy = pos.y - e.eye.y, cz = pos.z - e.eye.z;
				if (t < e.best->hitAt) *e.best = { ref, t, std::sqrt(cx * cx + cy * cy + cz * cz) / e.unit, t };
				return 1;
			}
			// no usable box: close to the line of sight and near
			const float aside = 0.4f * e.unit;
			// aim at the middle of the object, not at its foot
			const float lift = (kind == Hack::Kind::kDoor ? 1.0f : (kind == Hack::Kind::kContainer ? 0.4f : 0.9f)) * e.unit;
			const float vx = pos.x - e.eye.x, vy = pos.y - e.eye.y, vz = pos.z + lift - e.eye.z;
			const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
			if (dist > range) return 0;
			const float along = vx * e.dir.x + vy * e.dir.y + vz * e.dir.z;
			if (along <= 0) return 0;  // behind the player
			const float off = std::sqrt(std::max(0.0f, dist * dist - along * along));
			if (off > aside + 0.1f * along) return 0;
			const float hit = std::max(0.0f, along - 0.3f * e.unit);
			if (hit < e.best->hitAt) *e.best = { ref, off, dist / e.unit, hit };
			return 1;
		}

		// ---- something in the way: a wall, a door or a container between the eye and the target ----
		struct Block
		{
			RE::TESObjectREFR* ref;
			RE::TESObjectREFR* target;
			RE::NiPoint3       eye, dir;
			float              unit, before;  // the target's hit, game units
			RE::TESObjectREFR** by;
		};

		int BlockRef(void* a_ctx)
		{
			auto& b = *static_cast<Block*>(a_ctx);
			RE::TESObjectREFR* ref = b.ref;
			if (ref == b.target || ref->IsDisabled() || ref->IsDeleted() || ref->IsPlayerRef()) return 0;
			const auto base = ref->GetBaseObject();
			if (!base) return 0;
			switch (base->GetFormType()) {
			case RE::FormType::kSTAT:
			case RE::FormType::kDOOR:
			case RE::FormType::kCONT:
			case RE::FormType::kTERM:
			case RE::FormType::kFURN: break;
			default: return 0;
			}
			const Box box = BoxOf(ref, b.unit);
			if (!box.ok) return 0;
			bool        inside = false;
			const auto  o = ToLocal(ref, b.eye, true), d = ToLocal(ref, b.dir, false);
			const float t = RayBox(box, o, d, 0, &inside);
			if (inside || t < 0) return 0;  // rooms and floors around the player do not count
			// the target itself in or at this box (a door frame or a wall around a door, a shelf around a safe): not in
			// the way. Checked at the spot where the line of sight meets the target and at the middle of the target's
			// box, because a reference's origin often sits at an edge of the object (doors: on the hinge side).
			const float m = 0.3f * b.unit;
			auto        near = [&](const RE::NiPoint3& p) {
                return p.x >= box.min.x - m && p.x <= box.max.x + m && p.y >= box.min.y - m && p.y <= box.max.y + m &&
                       p.z >= box.min.z - m && p.z <= box.max.z + m;
			};
			const RE::NiPoint3 hit{ b.eye.x + b.dir.x * b.before, b.eye.y + b.dir.y * b.before, b.eye.z + b.dir.z * b.before };
			if (near(ToLocal(ref, hit, true))) return 0;
			if (const Box tb = BoxOf(b.target, b.unit); tb.ok) {
				// the middle of the target's box, from its frame into the world and then into this box's frame
				const RE::NiPoint3 mid{ (tb.min.x + tb.max.x) / 2, (tb.min.y + tb.max.y) / 2, (tb.min.z + tb.max.z) / 2 };
				const float a = b.target->GetAngleZ(), c = std::cos(a), s = std::sin(a);
				const auto  tpos = b.target->GetPosition();
				const RE::NiPoint3 w{ tpos.x + mid.x * c + mid.y * s, tpos.y - mid.x * s + mid.y * c, tpos.z + mid.z };
				if (near(ToLocal(ref, w, true))) return 0;
			}
			const auto tp = ToLocal(ref, b.target->GetPosition(), true);
			if (near(tp)) return 0;
			if (t < b.before - 0.3f * b.unit) {
				*b.by = ref;
				return 1;
			}
			return 0;
		}

		// ---- the scanner's echo: what stands in front of the player, by kind ----
		struct Amb
		{
			RE::TESObjectREFR* ref;
			RE::NiPoint3       eye, dir, right;
			float              unit;
			float*             sum;   // per band: the sum of the weights
			float*             side;  // per band: the weights times the bearing
			int*               aimed;    // the band of the nearest object the line of sight hits
			float*             aimedAt;  // and where (game units along the line of sight)
		};

		int AmbRef(void* a_ctx)
		{
			auto& a = *static_cast<Amb*>(a_ctx);
			RE::TESObjectREFR* ref = a.ref;
			if (ref->IsDisabled() || ref->IsDeleted() || ref->IsPlayerRef()) return 0;
			const auto base = ref->GetBaseObject();
			if (!base) return 0;
			int band = -1;
			switch (base->GetFormType()) {
			case RE::FormType::kDOOR: band = Hack::kBandDoor; break;
			case RE::FormType::kCONT: band = Hack::kBandContainer; break;
			case RE::FormType::kTERM: band = Hack::kBandTerminal; break;
			case RE::FormType::kFURN: band = Hack::kBandFurniture; break;
			case RE::FormType::kSTAT:
			case RE::FormType::kMSTT: band = Hack::kBandStatic; break;
			case RE::FormType::kNPC_: band = Hack::kBandActor; break;
			case RE::FormType::kACTI: band = Hack::kBandActivator; break;
			default: return 0;
			}
			const auto  pos = ref->GetPosition();
			const float vx = (pos.x - a.eye.x) / a.unit, vy = (pos.y - a.eye.y) / a.unit, vz = (pos.z + 0.8f * a.unit - a.eye.z) / a.unit;
			const float d = std::sqrt(vx * vx + vy * vy + vz * vz);
			if (d > 12.0f || d < 0.2f) return 0;
			const float along = (vx * a.dir.x + vy * a.dir.y + vz * a.dir.z) / d;  // cosine to the line of sight
			if (along < 0.55f) return 0;
			const float f = (along - 0.55f) / 0.45f, cone = f * f * (3 - 2 * f);
			const float nearW = (1.0f - d / 12.0f) * (1.0f - d / 12.0f);
			float       w = cone * nearW;
			if (band == Hack::kBandStatic) w *= 0.12f;  // walls and floors are everywhere: a low hum
			const float bear = std::clamp((vx * a.right.x + vy * a.right.y) / d / 0.84f, -1.0f, 1.0f);
			a.sum[band] += w, a.side[band] += w * bear;
			// what the player looks straight at (not walls and floors: those are no target)
			if (band != Hack::kBandStatic && d < 4.0f) {
				if (const Box box = BoxOf(ref, a.unit); box.ok) {
					const auto  o = ToLocal(ref, a.eye, true), dl = ToLocal(ref, a.dir, false);
					bool        inside = false;
					const float t = RayBox(box, o, dl, 0.05f * a.unit, &inside);
					if (t >= 0 && !inside && t < 3.5f * a.unit && t < *a.aimedAt) *a.aimedAt = t, *a.aimed = band;
				}
			}
			// a lock out of reach: a strong echo of its own, but never a find
			if (const auto* lock = LockOf(ref); lock && lock->IsLocked() && d > 2.5f) {
				a.sum[Hack::kBandLockedFar] += w * 1.6f, a.side[Hack::kBandLockedFar] += w * 1.6f * bear;
			}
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
			if (!best.ref) return best;
			// nothing may stand between the eye and the target
			RE::TESObjectREFR* by = nullptr;
			for (uint32_t i = 0; i < a_refs.size && !by; ++i) {
				RE::TESObjectREFR* ref = nullptr;
				if (!SafeRead(a_refs.data + i, &ref, sizeof(ref)) || !ref) continue;
				Block b{ ref, best.ref, a_eye, a_dir, a_unit, best.hitAt, &by };
				if (Guarded(BlockRef, &b) == -1000) ++a_faults;
			}
			if (by) {
				const auto  bb = BoxOf(by, a_unit);
				const auto  bs = by->GetBaseObject();
				REX::INFO("target: {:08X} hidden behind {:08X} (type {}, {:.2f} x {:.2f} x {:.2f} m)", best.ref->GetFormID(), by->GetFormID(),
					bs ? int(bs->GetFormType()) : -1, (bb.max.x - bb.min.x) / a_unit, (bb.max.y - bb.min.y) / a_unit, (bb.max.z - bb.min.z) / a_unit);
				return {};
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

	bool StarfieldGame::GetAmbient(Hack::Ambient& a_out)
	{
		if (!m_hasAmbient) return false;
		a_out = m_ambient;
		return true;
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
		float              pitch = player->GetAngleX();
		const float        yaw = player->GetAngleZ();
		RE::NiPoint3       dir{ std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };
		g_step = "camera";
		{
			RE::NiPoint3 cd;
			float        cp = 0;
			if (CameraDir(yaw, cd, cp)) dir = cd, pitch = cp;
		}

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
		if (!best.ref) {
			// nothing to hack: the scanner shows the echo of the surroundings instead (same references, no script)
			g_step = "ambient";
			const float  unit = m_unitsPerMetre > 0 ? m_unitsPerMetre : 1.0f;
			const RE::NiPoint3 eye{ pos.x, pos.y, pos.z + 1.6f * unit };
			const RE::NiPoint3 right{ std::cos(yaw), -std::sin(yaw), 0 };
			float sum[Hack::kBands] = {}, side[Hack::kBands] = {};
			int   aimed = -1;
			float aimedAt = 1e9f;
			for (uint32_t i = 0; i < refs.size; ++i) {
				RE::TESObjectREFR* ref = nullptr;
				if (!SafeRead(refs.data + i, &ref, sizeof(ref)) || !ref) continue;
				Amb a{ ref, eye, dir, right, unit, sum, side, &aimed, &aimedAt };
				Guarded(AmbRef, &a);
			}
			for (int b = 0; b < Hack::kBands; ++b) {
				m_ambient.strength[b] = 1.0f - std::exp(-sum[b] * 1.4f);
				m_ambient.bearing[b] = sum[b] > 1e-4f ? std::clamp(side[b] / sum[b], -1.0f, 1.0f) : 0.0f;
			}
			m_ambient.aimed = aimed;
			m_ambient.aimedDist = aimed >= 0 ? aimedAt / unit : 0.0f;
			m_hasAmbient = true;
			return false;
		}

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
			const Box   box = BoxOf(ref, unit);
			const float ex = (box.max.x - box.min.x) / unit, ey = (box.max.y - box.min.y) / unit, ez = (box.max.z - box.min.z) / unit;
			if (box.ok) {
				a_target.sizeM[0] = std::max(ex, ey);  // the wide side faces the player
				a_target.sizeM[1] = ez;
				a_target.sizeM[2] = std::min(ex, ey);
				if (a_target.kind == Hack::Kind::kDoor) a_target.sizeM[2] = Hack::kDoorDepth;  // the bounds hold the swing
			}
			Trace("target: bounds ({:.1f} {:.1f} {:.1f}) .. ({:.1f} {:.1f} {:.1f}), scale {}, {:.2f} x {:.2f} x {:.2f} m{}", base->boundMin.x, base->boundMin.y,
				base->boundMin.z, base->boundMax.x, base->boundMax.y, base->boundMax.z, ref->scale, ex, ey, ez, box.ok ? "" : " (not usable)");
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

	// ---- the alarm of the manual way: the people near the lock (up to kAlarmPeople within kAlarmRangeM) get the
	// game's script function Actor.SendTrespassAlarm(player), Creation Kit wiki: they behave as if they caught the player
	// trespassing ----

	constexpr float kAlarmRangeM = 20.0f;
	constexpr int   kAlarmPeople = 8;

	struct AlarmCtx
	{
		StarfieldGame* self;
		uint32_t       id;
	};

	int StarfieldGame::RaiseAlarm(uint32_t a_formId)
	{
		AlarmCtx  ctx{ this, a_formId };
		const int r = Guarded([](void* a) -> int {
			auto* c = static_cast<AlarmCtx*>(a);
			return c->self->RaiseAlarmUnguarded(c->id);
		}, &ctx);
		if (r == -1000) {
			REX::ERROR("alarm: crashed at \"{}\"", static_cast<const char*>(g_step));
			return -1;
		}
		REX::INFO("alarm {:08X}: {} people alarmed", a_formId, r);
		return r;
	}

	int StarfieldGame::RaiseAlarmUnguarded(uint32_t a_formId)
	{
		g_step = "alarm: player";
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->parentCell : nullptr;
		if (!cell) return -1;
		RefArray refs;
		g_step = "alarm: cell references";
		if (!CellReferences(cell, refs)) return -1;
		auto*       lockRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_formId);
		const auto  at = lockRef ? lockRef->GetPosition() : player->GetPosition();
		const float unit = m_unitsPerMetre > 0 ? m_unitsPerMetre : 1.0f, range = kAlarmRangeM * unit;
		// the nearest people
		std::vector<std::pair<float, RE::Actor*>> near;
		g_step = "alarm: people";
		for (uint32_t i = 0; i < refs.size; ++i) {
			auto* ref = refs.data[i];
			if (!ref || ref == player || ref->GetFormType() != RE::FormType::kACHR || ref->IsDeleted()) continue;
			auto* actor = static_cast<RE::Actor*>(ref);
			if (actor->IsDead()) continue;
			const auto  p = ref->GetPosition();
			const float d = std::sqrt((p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z));
			if (d <= range) near.emplace_back(d, actor);
		}
		std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		if (near.size() > std::size_t(kAlarmPeople)) near.resize(std::size_t(kAlarmPeople));
		g_step = "alarm: script";
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) return -1;
		RE::BSScript::Variable criminal;
		RE::BSScript::PackVariable(criminal, static_cast<const RE::Actor*>(player));
		int sent = 0;
		for (const auto& [d, actor] : near) {
			RE::BSScript::Variable self;
			RE::BSScript::PackVariable(self, static_cast<const RE::Actor*>(actor));
			if (!self.is<RE::BSScript::Object>()) continue;
			const auto                                                     object = RE::BSScript::get<RE::BSScript::Object>(self);
			const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
			if (vm->DispatchMethodCall(object, "SendTrespassAlarm",
					[criminal](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
						a_args.resize(1);
						a_args[0] = criminal;
						return true;
					},
					none, 0))
				++sent;
		}
		return sent;
	}

	// the Security skill: a perk (editor ID Skill_Security, else found by its name) whose rank the player holds
	int StarfieldGame::SecurityRank()
	{
		const int r = Guarded([](void* a) -> int { return static_cast<StarfieldGame*>(a)->SecurityRankUnguarded(); }, this);
		if (r == -1000) {
			REX::ERROR("security rank: crashed at \"{}\"", static_cast<const char*>(g_step));
			return -1;
		}
		if (r != m_lastRank) REX::INFO("security rank: {}", r);
		m_lastRank = r;
		return r;
	}

	int StarfieldGame::SecurityRankUnguarded()
	{
		g_step = "security: player";
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return -1;
		if (!m_securityTried) {
			m_securityTried = true;
			g_step = "security: editor id";
			auto* perk = RE::TESForm::LookupByEditorID<RE::BGSPerk>("Skill_Security");
			if (!perk && player->perks && player->perks->perkRanks) {
				g_step = "security: by name";
				for (const auto& pr : *player->perks->perkRanks) {
					const char* name = pr.perk ? pr.perk->GetFullName() : nullptr;
					if (name && (std::strcmp(name, "Security") == 0 || std::strcmp(name, "Sicherheit") == 0)) {
						perk = pr.perk;
						break;
					}
				}
			}
			m_securityPerk = perk;
			REX::INFO("security perk: {}", perk ? std::format("{:08X}", perk->GetFormID()) : std::string("not found, every lock allowed"));
		}
		auto* perk = static_cast<RE::BGSPerk*>(m_securityPerk);
		if (!perk) return -1;
		g_step = "security: ranks";
		if (!player->perks || !player->perks->perkRanks) return 0;
		for (const auto& pr : *player->perks->perkRanks)
			if (pr.perk == perk) return std::clamp(int(pr.currentRank), 0, 4);
		return 0;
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
