#include "core/datastream.h"

#include <algorithm>
#include <cstdio>

namespace Hack
{
	namespace
	{
		// the phone's keys, as in minigame.h
		constexpr int kKeyUp = 1, kKeyDown = 2, kKeyLeft = 3, kKeyRight = 4, kKeyEnter = 5;

		uint64_t Mix(uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}

		const char* kHex = "0123456789ABCDEF";
		std::string Tag(uint64_t h)
		{
			return std::string{ kHex[h % 16], kHex[(h >> 4) % 16], ' ', kHex[(h >> 8) % 16], kHex[(h >> 12) % 16] };
		}

		// ---- the harmless fragments of the stream ----
		struct PoolFrag
		{
			const char* de;
			const char* en;
			const char* lines[3];
		};
		const PoolFrag kPool[] = {
			{ "scanner: frachtraum", "scanner: cargo hold", { "if (scan.hit(WEAPON))", "    cargo.lock = TRUE;", "sec.page(BRIDGE);" } },
			{ "schlüssel erneuern", "rotate keys", { "for (k in keyring)", "    k.rotate(3600);", "vault.seal();" } },
			{ "quarantäne", "quarantine", { "if (pkt.sig == UNKNOWN)", "    net.isolate(pkt);", "log.write(pkt.src);" } },
			{ "ports schließen", "close ports", { "for (p in ports)", "    if (!p.allowed)", "        p.state = CLOSED;" } },
			{ "ausweis prüfen", "check badge", { "if (badge.expired)", "    deny(badge.owner);", "audit.flag(badge);" } },
			{ "notabschaltung", "emergency stop", { "if (breach.level > 2)", "    reactor.lock();", "comms.cut(ALL);" } },
			{ "fehlversuche", "failed tries", { "if (auth.fails >= 3)", "    term.freeze(600);", "sec.page(TERMINAL);" } },
			{ "kamera deck 2", "camera deck 2", { "if (cam[4].motion)", "    guard.send(DECK_2);", "log.write(cam[4]);" } },
			{ "firewall regeln", "firewall rules", { "rule.add(DENY, ANY);", "rule.add(ALLOW, CREW);", "fw.reload();" } },
			{ "verschlüsselung", "encryption", { "let key = aes.derive(pin);", "cache.wipe(pin);", "ret key;" } },
			{ "schilde", "shields", { "if (hull.hit)", "    shield.boost(40);", "sec.page(ENGINEERING);" } },
			{ "andockklammern", "docking clamps", { "if (ship.id != KNOWN)", "    clamp.hold();", "log.write(ship.id);" } },
		};
		constexpr int kPoolN = int(std::size(kPool));

		const PoolFrag kIceFrag{ "ice: gegenangriff", "ice: counter strike", { "if (probe.found)", "    trace.lock(src);", "burn(src.link);" } };

		// ---- the programs of stage 2: three fragments, the words that can change, and what a run does ----
		using Words = std::vector<std::string>;
		struct Out
		{
			bool                           de;
			std::vector<DataStream::Note>& notes;
			void Add(int f, int l, const char* a_de, const char* a_en, int kind)
			{
				DataStream::Note n;
				n.frag = f, n.line = l, n.text = de ? a_de : a_en, n.kind = kind, n.order = f * 4 + l;
				notes.push_back(n);
			}
			void Skip(int f, int l) { Add(f, l, "ÜBERSPRUNGEN", "SKIPPED", DataStream::kSkip); }
			void Trace(int f, int l) { Add(f, l, "SPUR", "TRACE", DataStream::kWarn); }
		};
		struct SlotDef
		{
			int                      frag, line;
			std::vector<std::string> opts;  // the first is the original
			const char*              sol;   // nullptr: the original
		};
		struct Program
		{
			const char* name[3][2];
			const char* comment[3][2];
			const char* lines[3][3];
			std::vector<SlotDef> slots;
			void (*run)(const Words& w, Out& o, bool goals[3]);
		};

		void RunFirewall(const Words& w, Out& o, bool g[3])
		{
			const bool        aCond = w[0] == "!=";  // you are not crew
			const std::string port = aCond ? w[1] : "CLOSED";
			if (!aCond) o.Skip(0, 2);
			else if (port == "OPENED") o.Add(0, 2, "PORT OFFEN", "PORT OPEN", DataStream::kGood);
			else o.Add(0, 2, "PORT ZU", "PORT SHUT", DataStream::kBad);
			if (w[2] == "erase") o.Add(0, 3, "LOG GELÖSCHT", "LOG ERASED", DataStream::kGood);
			else o.Trace(0, 3);
			const bool bCond = w[3] != "GUEST";  // your rank is the lowest
			const bool locked = bCond && w[4] == "TRUE";
			if (!bCond) o.Skip(1, 2);
			else if (locked) o.Add(1, 2, "TÜR GESPERRT", "DOOR LOCKED", DataStream::kBad);
			else o.Add(1, 2, "TÜR FREI", "DOOR FREE", DataStream::kGood);
			const bool armed = w[5] != "mute";
			bool       alarm = w[5] == "test";
			if (w[5] == "mute") o.Add(1, 3, "STUMM", "MUTED", DataStream::kGood);
			else if (alarm) o.Add(1, 3, "TESTALARM!", "TEST ALARM!", DataStream::kBad);
			else o.Add(1, 3, "SCHARF", "ARMED", DataStream::kWarn);
			const bool cCond = (w[6] == "!=") == (port != "CLOSED");
			if (!cCond) o.Skip(2, 2);
			else if (w[7] == "ping") o.Add(2, 2, "NUR PING", "PING ONLY", DataStream::kGood);
			else if (armed) {
				o.Add(2, 2, "ALARM!", "ALARM!", DataStream::kBad);
				alarm = true;
			} else o.Add(2, 2, "WIRKUNGSLOS", "NO EFFECT", DataStream::kGood);
			if (w[8] == "start") o.Trace(2, 3);
			else if (w[8] == "pause") o.Add(2, 3, "PAUSIERT", "PAUSED", DataStream::kGood);
			else o.Add(2, 3, "SPUR GELÖSCHT", "TRACE CLEARED", DataStream::kGood);
			g[0] = port == "OPENED" && !locked;
			g[1] = !alarm;
			g[2] = w[2] == "erase" && w[8] != "start";
		}

		void RunVault(const Words& w, Out& o, bool g[3])
		{
			const bool ok = w[0] == "ANY";  // you do not own it
			if (ok) o.Add(0, 1, "SCHLÜSSEL PASST", "KEY FITS", DataStream::kGood);
			else o.Add(0, 1, "FALSCHER SCHLÜSSEL", "WRONG KEY", DataStream::kWarn);
			const bool sealed = w[1] == "!ok" ? !ok : ok;
			if (sealed) o.Add(0, 2, "VERSIEGELT", "SEALED", DataStream::kBad);
			else o.Add(0, 2, "KEIN SIEGEL", "NOT SEALED", DataStream::kGood);
			if (w[2] == "skip") o.Add(0, 3, "KEIN EINTRAG", "NO ENTRY", DataStream::kGood);
			else o.Trace(0, 3);
			const bool strict = w[4] == "STRICT";
			const bool reach = w[3] == "ALLOW" || !strict;
			if (w[3] == "ALLOW") o.Add(1, 1, "ERLAUBT", "ALLOWED", DataStream::kGood);
			else o.Add(1, 1, "BLOCKIERT", "BLOCKED", strict ? DataStream::kBad : DataStream::kWarn);
			if (strict) o.Add(1, 2, "STRENG", "STRICT", DataStream::kSkip);
			else o.Add(1, 2, w[4] == "PASSIVE" ? "PASSIV" : "LAUTLOS", w[4] == "PASSIVE" ? "PASSIVE" : "SILENT", DataStream::kWarn);
			if (w[5] == "erase") o.Add(1, 3, "LOG GELÖSCHT", "LOG ERASED", DataStream::kGood);
			else o.Trace(1, 3);
			const bool cCond = (w[6] == "!=") == !strict;
			bool       alarm = false;
			if (!cCond) o.Skip(2, 2);
			else if (w[7] == "wake") {
				o.Add(2, 2, "ICE ERWACHT", "ICE AWAKE", DataStream::kBad);
				alarm = true;
			} else o.Add(2, 2, "ICE SCHLÄFT", "ICE ASLEEP", DataStream::kGood);
			if (w[8] == "pause") o.Add(2, 3, "PAUSIERT", "PAUSED", DataStream::kGood);
			else o.Trace(2, 3);
			g[0] = !sealed && reach;
			g[1] = !alarm;
			g[2] = w[2] == "skip" && w[5] == "erase" && w[8] == "pause";
		}

		void RunLogin(const Words& w, Out& o, bool g[3])
		{
			const bool aCond = w[0] == "!=";  // you are no admin
			const bool open = !aCond || w[1] == "grant";
			if (!aCond) o.Skip(0, 2);
			else if (open) o.Add(0, 2, "ZUGANG", "GRANTED", DataStream::kGood);
			else o.Add(0, 2, w[1] == "deny" ? "ABGELEHNT" : "BEENDET", w[1] == "deny" ? "DENIED" : "CLOSED", DataStream::kBad);
			const int total = w[2] == "count" ? 3 : 0;
			if (total) o.Add(0, 3, "FEHLER 3", "FAILS 3", DataStream::kWarn);
			else o.Add(0, 3, "ZÄHLER 0", "COUNT 0", DataStream::kGood);
			const bool bCond = total >= std::atoi(w[3].c_str());
			const bool frozen = bCond && w[4] == "freeze";
			const bool alarm = bCond && w[5] == "page";
			if (!bCond) o.Skip(1, 2), o.Skip(1, 3);
			else {
				if (frozen) o.Add(1, 2, "GESPERRT", "FROZEN", DataStream::kBad);
				else o.Add(1, 2, "WARTET", "WAITS", DataStream::kWarn);
				if (alarm) o.Add(1, 3, "ALARM!", "ALARM!", DataStream::kBad);
				else o.Add(1, 3, "RUHIG", "QUIET", DataStream::kGood);
			}
			const bool cCond = open && w[6] == "ADMIN";  // your session is a guest's
			if (!cCond) o.Skip(2, 2);
			else if (w[7] == "start") o.Trace(2, 2);
			else o.Add(2, 2, "PAUSIERT", "PAUSED", DataStream::kGood);
			if (w[8] == "erase") o.Add(2, 3, "LOG GELÖSCHT", "LOG ERASED", DataStream::kGood);
			else o.Trace(2, 3);
			g[0] = open && !frozen;
			g[1] = !alarm;
			g[2] = !(cCond && w[7] == "start") && w[8] == "erase";
		}

		const Program kPrograms[] = {
			{ { { "FIREWALL", "FIREWALL" }, { "ZUGANG", "ACCESS" }, { "WÄCHTER", "WARDEN" } },
				{ { "firewall 3: zugang heck", "firewall 3: rear access" }, { "tür 7: nur offiziere", "door 7: officers only" },
					{ "wächter: prüft firewall", "warden: checks firewall" } },
				{ { "if (src.id $ CREW)", "    port.state = $;", "log.$(src.id);" }, { "if (user.rank < $)", "    door.lock = $;", "alarm.$(SECTOR_7);" },
					{ "if (port.state $ CLOSED)", "    alarm.$(SECTOR_7);", "trace.$(src.id);" } },
				{ { 0, 1, { "!=", "==" }, nullptr }, { 0, 2, { "CLOSED", "OPENED", "LOCKED" }, "OPENED" }, { 0, 3, { "write", "erase", "print" }, "erase" },
					{ 1, 1, { "OFFICER", "GUEST", "CAPTAIN" }, "GUEST" }, { 1, 2, { "TRUE", "FALSE" }, nullptr }, { 1, 3, { "arm", "mute", "test" }, "mute" },
					{ 2, 1, { "!=", "==" }, nullptr }, { 2, 2, { "trip", "ping" }, nullptr }, { 2, 3, { "start", "pause", "reset" }, "pause" } },
				RunFirewall },
			{ { { "SCHLÜSSEL", "KEY CHECK" }, { "FIREWALL", "FIREWALL" }, { "ICE-WÄCHTER", "ICE WARDEN" } },
				{ { "tresor 4: schlüssel prüfen", "vault 4: check the key" }, { "firewall: port 9", "firewall: port 9" },
					{ "ice: wacht über firewall", "ice: guards the firewall" } },
				{ { "let ok = key.match($);", "if ($) vault.seal();", "audit.$(key.id);" }, { "rule.add($, PORT_9);", "fw.mode = $;", "log.$(PORT_9);" },
					{ "if (fw.mode $ STRICT)", "    ice.$();", "trace.$(PORT_9);" } },
				{ { 0, 1, { "OWNER", "ANY", "NONE" }, "ANY" }, { 0, 2, { "!ok", "ok" }, nullptr }, { 0, 3, { "write", "skip", "print" }, "skip" },
					{ 1, 1, { "DENY", "ALLOW", "DROP" }, "ALLOW" }, { 1, 2, { "STRICT", "PASSIVE", "SILENT" }, nullptr }, { 1, 3, { "write", "erase" }, "erase" },
					{ 2, 1, { "!=", "==" }, nullptr }, { 2, 2, { "wake", "sleep" }, nullptr }, { 2, 3, { "start", "pause" }, "pause" } },
				RunVault },
			{ { { "LOGIN", "LOGIN" }, { "SPERRE", "LOCKOUT" }, { "WÄCHTER", "WARDEN" } },
				{ { "login deck 2: nur admins", "login deck 2: admins only" }, { "sperre nach 3 fehlern", "lockout after 3 fails" },
					{ "wächter 4: sitzungen", "warden 4: sessions" } },
				{ { "if (user.role $ ADMIN)", "    session.$();", "fails.$(user);" }, { "if (fails.total >= $)", "    term.$(600);", "    sec.$(BRIDGE);" },
					{ "if (session.role != $)", "    trace.$(user);", "log.$(session);" } },
				{ { 0, 1, { "!=", "==" }, nullptr }, { 0, 2, { "deny", "grant", "close" }, "grant" }, { 0, 3, { "count", "reset" }, "reset" },
					{ 1, 1, { "3", "1", "99" }, nullptr }, { 1, 2, { "freeze", "wait" }, nullptr }, { 1, 3, { "page", "idle" }, nullptr },
					{ 2, 1, { "ADMIN", "GUEST" }, "GUEST" }, { 2, 2, { "start", "pause" }, nullptr }, { 2, 3, { "write", "erase" }, "erase" } },
				RunLogin },
		};
		constexpr int kProgramN = int(std::size(kPrograms));

		// a look-alike: the first digit in the text changed
		std::vector<std::string> Alike(std::vector<std::string> a_lines, uint64_t h)
		{
			for (auto& l : a_lines)
				for (auto& ch : l)
					if (ch >= '0' && ch <= '9') {
						ch = char('0' + (ch - '0' + 1 + int(h % 8)) % 10);
						return a_lines;
					}
			return a_lines;
		}
	}

	StreamConfig StreamFor(int a_level, bool a_timeLimit)
	{
		// the speed: one page of cards every 10, 8, 6.5 or 5 seconds
		constexpr float    P = DataStream::kStep;
		static const StreamConfig kLevels[4] = {
			{ P / 10000, 5, 8, 15, 100000, 8, 4, 150000 },
			{ P / 8000, 4, 12, 30, 90000, 7, 3, 130000 },
			{ P / 6500, 3, 16, 45, 80000, 6, 3, 110000 },
			{ P / 5000, 3, 20, 60, 70000, 5, 2, 100000 },
		};
		StreamConfig c = kLevels[std::clamp(a_level, 0, 3)];
		if (!a_timeLimit) c.time1Ms = c.time2Ms = 0;
		return c;
	}

	uint64_t DataStream::Hash(long a_row, int a_col, int a_salt) const
	{
		return Mix(m_seed ^ Mix(uint64_t(a_row) * 0x100000001B3ull + uint64_t(a_col) * 0x9E37ull + uint64_t(a_salt) * 0x5851F42Dull));
	}

	void DataStream::Start(const StreamConfig& a_cfg, uint64_t a_seed)
	{
		m_cfg = a_cfg;
		m_seed = Mix(a_seed);
		m_phase = kStream;
		m_clock = 0;
		m_left1 = m_cfg.time1Ms, m_left2 = m_cfg.time2Ms;
		m_scroll = 0;
		m_selRow = 0, m_selCol = 1;
		m_found = 0, m_attempts = m_cfg.attempts;
		m_taken.clear();
		m_lastGrab = kNothing;
		m_grabAt = m_morphAt = m_runAt = -100000;
		m_won = m_ran = m_popup = false;
		m_notes.clear();
		m_goal[0] = m_goal[1] = m_goal[2] = 0;
		m_runs = m_cfg.runs;
		m_cursor = 0;

		// three different tags for the wanted fragments
		for (int i = 0; i < 3; ++i)
			for (int salt = 0;; ++salt) {
				m_tags[i] = Tag(Mix(m_seed + uint64_t(i * 131 + salt)) >> 7);
				bool same = false;
				for (int j = 0; j < i; ++j) same |= m_tags[j] == m_tags[i];
				if (!same) break;
			}

		// the program and its fragments
		m_scenario = int(Mix(m_seed ^ 0x51) % uint64_t(kProgramN));
		const Program& p = kPrograms[m_scenario];
		const int      li = m_de ? 0 : 1;
		for (int f = 0; f < 3; ++f) {
			m_frags[f].name = p.name[f][li];
			m_frags[f].lines[0] = std::string("// ") + p.comment[f][li];
			for (int l = 0; l < 3; ++l) m_frags[f].lines[l + 1] = p.lines[f][l];
		}
		m_slots.clear();
		std::mt19937_64 rng(m_seed ^ 0xC0DE);
		for (const auto& d : p.slots) {
			Slot s;
			s.frag = d.frag, s.line = d.line;
			s.opts = d.opts;
			s.sol = d.sol ? d.sol : d.opts[0];
			const std::string orig = d.opts[0];
			std::shuffle(s.opts.begin(), s.opts.end(), rng);
			s.orig = s.cur = int(std::find(s.opts.begin(), s.opts.end(), orig) - s.opts.begin());
			m_slots.push_back(s);
		}
	}

	DataStream::Card DataStream::CardAt(long a_row, int a_col) const
	{
		Card       c;
		const int  k = int(((a_row + long(m_seed % 3)) % 3 + 3) % 3);
		const int  tCol = int(Hash(a_row, 9, 1) % 3);
		const bool decoyRow = a_row > 0 && int(Hash(a_row, 9, 2) % 100) < m_cfg.decoyPct;
		const int  dCol = (tCol + 1 + int(Hash(a_row, 9, 3) % 2)) % 3;
		if (a_col == tCol) {
			c.target = k;
			c.tag = m_tags[k];
		} else if (decoyRow && a_col == dCol) {
			c.target = k;
			c.decoy = true;
			// one nibble of the wanted tag changed
			std::string t = m_tags[k];
			const int   pos[4] = { 0, 1, 3, 4 };
			const int   at = pos[Hash(a_row, 9, 4) % 4];
			const char* hp = std::find(kHex, kHex + 16, t[std::size_t(at)]);
			t[std::size_t(at)] = kHex[(int(hp - kHex) + 1 + int(Hash(a_row, 9, 5) % 14)) % 16];
			c.tag = t;
		} else if (int(Hash(a_row, a_col, 6) % 100) < m_cfg.icePct && a_row > 0) {
			c.ice = true;
			c.tag = "ICE";
		} else {
			c.pool = int(Hash(a_row, a_col, 7) % uint64_t(kPoolN));
			for (int salt = 0;; ++salt) {
				c.tag = Tag(Hash(a_row, a_col, 8 + salt) >> 9);
				if (c.tag != m_tags[0] && c.tag != m_tags[1] && c.tag != m_tags[2]) break;
			}
		}
		for (const auto& t : m_taken)
			if (t.first == a_row && t.second == a_col) c.taken = true;
		return c;
	}

	std::vector<std::string> DataStream::CardLines(const Card& a_card) const
	{
		if (a_card.target >= 0) {
			std::vector<std::string> v;
			for (int l = 0; l < 4; ++l) {
				std::string s = m_frags[a_card.target].lines[l];
				for (const auto& sl : m_slots)
					if (sl.frag == a_card.target && sl.line == l) {
						const auto p = s.find('$');
						if (p != std::string::npos) s.replace(p, 1, sl.opts[std::size_t(sl.orig)]);
					}
				v.push_back(s);
			}
			return a_card.decoy ? Alike(v, uint64_t(a_card.tag[4])) : v;
		}
		const PoolFrag& p = a_card.ice ? kIceFrag : kPool[std::size_t(std::max(0, a_card.pool))];
		return { std::string("// ") + (m_de ? p.de : p.en), p.lines[0], p.lines[1], p.lines[2] };
	}

	long DataStream::FirstRow() const { return long((Shown() - 6) / kPitch) - 1; }

	void DataStream::Normalize()
	{
		while (RowY(m_selRow) < kTop) ++m_selRow;
	}

	void DataStream::MoveWindow(int a_dRow, int a_dCol)
	{
		if (m_phase != kStream) return;
		if (a_dRow < 0 && RowY(m_selRow - 1) >= kTop) --m_selRow;
		if (a_dRow > 0 && RowY(m_selRow + 1) <= kBottom - kCardH * 0.5f) ++m_selRow;
		m_selCol = std::clamp(m_selCol + a_dCol, 0, 2);
	}

	bool DataStream::SetWindow(long a_row, int a_col)
	{
		if (m_phase != kStream || a_col < 0 || a_col > 2 || !CanChoose(a_row)) return false;
		m_selRow = a_row, m_selCol = a_col;
		return true;
	}

	DataStream::Grab DataStream::TakeCard()
	{
		if (m_phase != kStream) return kNothing;
		const Card c = CardAt(m_selRow, m_selCol);
		if (c.taken) return kNothing;
		m_grabAt = m_clock, m_grabRow = m_selRow, m_grabCol = m_selCol;
		if (c.target == m_found && !c.decoy) {
			m_taken.push_back({ m_selRow, m_selCol });
			m_foundRow[m_found] = m_selRow, m_foundCol[m_found] = m_selCol;
			++m_found;
			m_lastGrab = kHit;
			if (m_found == 3) {
				m_phase = kMorph;
				m_morphAt = m_clock;
			}
			return kHit;
		}
		m_lastGrab = c.ice ? kIce : kWrong;
		if (--m_attempts <= 0) {
			m_attempts = 0;
			End(false, kLostMs);
		}
		return m_lastGrab;
	}

	void DataStream::End(bool a_won, int a_delay)
	{
		m_won = a_won;
		m_popup = false;
		m_phase = a_delay > 0 ? kEnding : kDone;
		m_endAt = m_clock + a_delay;
	}

	void DataStream::Elapse(int a_ms)
	{
		if (m_phase == kDone || a_ms <= 0) return;
		m_clock += a_ms;
		switch (m_phase) {
		case kStream:
			m_scroll += m_cfg.speed * float(a_ms);
			Normalize();
			if (m_cfg.time1Ms > 0 && (m_left1 -= a_ms) <= 0) {
				m_left1 = 0;
				End(false, 0);
			}
			break;
		case kMorph:
			if (MorphAge() >= kMorphMs) m_phase = kRewrite;
			break;
		case kRewrite:
			if (m_cfg.time2Ms > 0 && (m_left2 -= a_ms) <= 0) {
				m_left2 = 0;
				End(false, 0);
			}
			break;
		case kEnding:
			if (m_clock >= m_endAt) m_phase = kDone;
			break;
		default: break;
		}
	}

	void DataStream::Stop()
	{
		if (m_phase != kDone) m_won = false;
		m_phase = kDone;
	}

	int DataStream::LineParts(int a_frag, int a_line, std::string& a_pre, std::string& a_word, std::string& a_post) const
	{
		const std::string& s = m_frags[a_frag].lines[a_line];
		for (std::size_t i = 0; i < m_slots.size(); ++i) {
			const auto& sl = m_slots[i];
			if (sl.frag != a_frag || sl.line != a_line) continue;
			const auto p = s.find('$');
			a_pre = s.substr(0, p);
			a_word = sl.opts[std::size_t(sl.cur)];
			a_post = s.substr(p + 1);
			return int(i);
		}
		a_pre = s, a_word.clear(), a_post.clear();
		return -1;
	}

	void DataStream::Step(int a_d)
	{
		if (m_phase != kRewrite || m_popup) return;
		const int n = int(m_slots.size()) + 1;
		m_cursor = ((m_cursor + a_d) % n + n) % n;
	}

	void DataStream::StepLine(int a_d) { Step(a_d); }

	void DataStream::PopupStep(int a_d)
	{
		if (!m_popup) return;
		const int n = int(m_slots[std::size_t(m_cursor)].opts.size());
		m_popSel = ((m_popSel + a_d) % n + n) % n;
	}

	bool DataStream::SetCursor(int a_i)
	{
		if (m_phase != kRewrite || a_i < 0 || a_i > int(m_slots.size())) return false;
		m_popup = false;
		m_cursor = a_i;
		return true;
	}

	bool DataStream::SetPopup(int a_i)
	{
		if (m_phase != kRewrite || !m_popup || a_i < 0 || a_i >= int(m_slots[std::size_t(m_cursor)].opts.size())) return false;
		m_popSel = a_i;
		return true;
	}

	int DataStream::Changed() const
	{
		int n = 0;
		for (const auto& s : m_slots) n += s.cur != s.orig;
		return n;
	}

	bool DataStream::Enter()
	{
		if (m_phase != kRewrite) return false;
		if (m_cursor >= int(m_slots.size())) {
			if (m_runs <= 0) return false;
			--m_runs;
			Evaluate();
			return true;
		}
		Slot& s = m_slots[std::size_t(m_cursor)];
		if (!m_popup) {
			m_popup = true;
			m_popSel = s.cur;
			return true;
		}
		if (m_popSel != s.cur) {
			const int after = Changed() - (s.cur != s.orig) + (m_popSel != s.orig);
			if (after > m_cfg.rights) return false;  // no write rights left: the choice stays open
			s.cur = m_popSel;
			m_ran = false;
			m_notes.clear();
			m_goal[0] = m_goal[1] = m_goal[2] = 0;
		}
		m_popup = false;
		return true;
	}

	void DataStream::Evaluate()
	{
		Words w;
		for (const auto& s : m_slots) w.push_back(s.opts[std::size_t(s.cur)]);
		m_notes.clear();
		Out  o{ m_de, m_notes };
		bool g[3] = { false, false, false };
		kPrograms[m_scenario].run(w, o, g);
		std::sort(m_notes.begin(), m_notes.end(), [](const Note& a, const Note& b) { return a.order < b.order; });
		for (std::size_t i = 0; i < m_notes.size(); ++i) m_notes[i].order = int(i);
		for (int i = 0; i < 3; ++i) m_goal[i] = g[i] ? 1 : 2;
		m_ran = true;
		m_runAt = m_clock;
		if (g[0] && g[1] && g[2]) End(true, kEndMs);
		else if (m_runs <= 0) End(false, kEndMs);
	}

	std::vector<int> DataStream::WinKeys() const
	{
		std::vector<int> keys;
		DataStream       g = *this;
		auto             push = [&](int k, int n) {
            for (int i = 0; i < n; ++i) keys.push_back(k);
		};
		if (g.m_phase == kStream) {
			while (g.m_found < 3 && g.m_phase == kStream) {
				// a wanted card on screen: every row holds one, every third row the one wanted now
				long row = g.m_selRow;
				while (g.RowY(row - 1) >= kTop) --row;
				int col = -1;
				for (long r = row; g.RowY(r) <= kBottom - kCardH * 0.5f && col < 0; ++r)
					for (int cc = 0; cc < 3 && col < 0; ++cc) {
						const Card c = g.CardAt(r, cc);
						if (c.target == g.m_found && !c.decoy && !c.taken) row = r, col = cc;
					}
				if (col < 0) break;
				while (g.m_selRow > row) push(kKeyUp, 1), g.MoveWindow(-1, 0);
				while (g.m_selRow < row) push(kKeyDown, 1), g.MoveWindow(1, 0);
				while (g.m_selCol != col) {
					const int d = col > g.m_selCol ? 1 : -1;
					push(d > 0 ? kKeyRight : kKeyLeft, 1);
					g.MoveWindow(0, d);
				}
				push(kKeyEnter, 1);
				g.TakeCard();
			}
			return keys;
		}
		if (g.m_phase != kRewrite) return keys;
		if (g.m_popup) {
			// leave the choice as it is
			const int n = int(g.m_slots[std::size_t(g.m_cursor)].opts.size());
			push(kKeyDown, ((g.m_slots[std::size_t(g.m_cursor)].cur - g.m_popSel) % n + n) % n);
			push(kKeyEnter, 1);
			g.m_popup = false;
		}
		const int n = int(g.m_slots.size()) + 1;
		auto      go = [&](int target) {
            push(kKeyRight, ((target - g.m_cursor) % n + n) % n);
            g.m_cursor = target;
		};
		// first back to the original where the solution keeps it (frees rights), then the solution's words
		for (int pass = 0; pass < 2; ++pass)
			for (int i = 0; i < int(g.m_slots.size()); ++i) {
				auto&     s = g.m_slots[std::size_t(i)];
				const int want = int(std::find(s.opts.begin(), s.opts.end(), s.sol) - s.opts.begin());
				if (s.cur == want || (pass == 0) != (want == s.orig)) continue;
				go(i);
				push(kKeyEnter, 1);
				const int m = int(s.opts.size());
				push(kKeyDown, ((want - s.cur) % m + m) % m);
				push(kKeyEnter, 1);
				s.cur = want;
			}
		go(int(g.m_slots.size()));
		push(kKeyEnter, 1);
		return keys;
	}
}
