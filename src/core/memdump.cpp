#include "core/memdump.h"

#include <algorithm>
#include <cstdio>
#include <numeric>

namespace Hack
{
	namespace
	{
		// space station, ship and terminal words; filtered by length at run time
		const char* const kWordsDe[] = {
			"ANKER", "BLOCK", "DATEN", "FELGE", "FUNKE", "GLEIS", "HAFEN", "KABEL", "KERNE", "LADEN", "LASER", "MOTOR", "NEBEL", "ORBIT",
			"PANEL", "PILOT", "RADAR", "SCHUB", "SONDE", "STERN", "WAFFE", "ZELLE", "KOMET", "MODUL", "LAGER",
			"PLASMA", "SEKTOR", "TRESOR", "FRACHT", "KAPSEL", "SIGNAL", "SYSTEM", "KAMMER", "KANZEL", "SCHILD", "HANGAR", "PLANET", "TUNNEL",
			"VEKTOR", "KRATER", "KUPPEL", "ZUGANG", "FILTER", "LIZENZ", "MATRIX", "SERVER", "SCHUTZ", "SENSOR", "STRAHL", "KONVOI",
			"ANTRIEB", "ANTENNE", "KOLONIE", "ZENTRUM", "REAKTOR", "STATION", "KONSOLE", "ROBOTER", "LEITUNG", "MINERAL", "KREUZER", "KOMPASS",
			"GALAXIS", "MONITOR", "AUSGANG", "SCANNER", "ZUGRIFF", "KONTAKT", "VERSAND", "SCHACHT", "KARTELL", "MAGAZIN", "ENERGIE", "EINGANG",
			"FREQUENZ", "SCHLEUSE", "TERMINAL", "SPEICHER", "FAHRWERK", "PASSWORT", "SENSOREN", "FUNKTURM", "SATELLIT", "FREIGABE", "LAGERUNG",
			"SCHALTER", "NOTSTROM", "FLUGBAHN", "KOMMANDO", "SICHTUNG", "MASCHINE", "KRISTALL", "OPERATOR", "RAUMANZUG"
		};
		const char* const kWordsEn[] = {
			"ALLOY", "ARMOR", "BLADE", "CARGO", "CHAIN", "CODEX", "DRIVE", "FORGE", "GUARD", "LASER", "MINER", "NODES", "ORBIT", "PILOT",
			"PROBE", "RADAR", "SHIPS", "SOLAR", "STEEL", "TOWER", "VAULT", "ROVER", "COMET",
			"ACCESS", "BEACON", "BRIDGE", "CIPHER", "COLONY", "ENGINE", "GALAXY", "HANGAR", "KERNEL", "MATRIX", "MODULE", "NEBULA", "PLANET",
			"ROCKET", "SECTOR", "SENSOR", "SIGNAL", "SYSTEM", "THRUST", "TUNNEL", "VECTOR", "SHIELD",
			"FREIGHT", "REACTOR", "AIRLOCK", "ANTENNA", "CAPTAIN", "CONSOLE", "CRUISER", "DISPLAY", "GRAVITY", "MINERAL", "NETWORK", "OUTPOST",
			"PAYLOAD", "SCANNER", "SHUTTLE", "STATION", "TRACKER", "VOYAGER", "BATTERY", "CONTACT", "CHARTER",
			"PROTOCOL", "TERMINAL", "PASSWORD", "SECURITY", "OVERRIDE", "DATABASE", "LAUNCHER", "NAVIGATE", "OPERATOR", "CONTROLS", "COMMANDS",
			"DIRECTOR", "ASTEROID", "STARPORT", "GRAVITON", "SHIPYARD", "HARDWARE", "SOFTWARE", "ELEVATOR"
		};
		const char kNoise[] = "!\"#$%&'*+,-./:;=?@\\^_`|~";
		const char kOpen[] = "([{<";
		const char kClose[] = ")]}>";

	}

	MemDumpConfig MemDumpFor(int a_level, bool a_timeLimit)
	{
		static const MemDumpConfig k[4] = { { 5, 8, 5, 4, 90000 }, { 6, 10, 4, 4, 75000 }, { 7, 12, 3, 4, 60000 }, { 8, 14, 2, 4, 50000 } };
		MemDumpConfig c = k[std::clamp(a_level, 0, 3)];
		if (!a_timeLimit) c.timeMs = 0;
		return c;
	}

	std::vector<std::string> DumpWords(int a_len, bool a_de)
	{
		std::vector<std::string> out;
		auto take = [&](const auto& list) {
			for (const char* w : list)
				if (int(std::char_traits<char>::length(w)) == a_len && std::find(out.begin(), out.end(), w) == out.end()) out.emplace_back(w);
		};
		if (a_de) take(kWordsDe);
		else take(kWordsEn);
		return out;
	}

	int MemDump::Likeness(const std::string& a, const std::string& b)
	{
		int n = 0;
		for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
			if (a[i] == b[i]) ++n;
		return n;
	}

	void MemDump::Generate(const MemDumpConfig& a_cfg, uint64_t a_seed, bool a_de)
	{
		*this = MemDump();
		m_cfg = a_cfg;
		m_de = a_de;
		m_rng.seed(a_seed);
		auto rnd = [&](int n) { return int(m_rng() % uint64_t(std::max(1, n))); };
		m_attempts = m_cfg.attempts;
		m_left = m_cfg.timeMs;
		m_base = 0xF000u + unsigned(rnd(0x60)) * 0x10u;

		// the noise: symbols, now and then a bracket
		m_chars.assign(std::size_t(kLines * kWidth), '.');
		for (auto& ch : m_chars) ch = rnd(100) < 7 ? (rnd(2) ? kOpen[rnd(4)] : kClose[rnd(4)]) : kNoise[rnd(int(sizeof(kNoise)) - 1)];
		m_owner.assign(m_chars.size(), -1);

		// the words: the password and others, half of them close to it (so the hints help)
		auto pool = DumpWords(m_cfg.wordLen, a_de);
		if (pool.empty()) pool = DumpWords(5, a_de);
		std::shuffle(pool.begin(), pool.end(), m_rng);
		const std::string pass = pool[0];
		std::vector<std::string> rest(pool.begin() + 1, pool.end());
		std::stable_sort(rest.begin(), rest.end(), [&](const std::string& a, const std::string& b) { return Likeness(a, pass) > Likeness(b, pass); });
		const int                n = std::min(m_cfg.words, int(pool.size()));
		std::vector<std::string> chosen{ pass };
		const int                closeCount = (n - 1) / 2;
		for (int i = 0; i < closeCount && i < int(rest.size()); ++i) chosen.push_back(rest[std::size_t(i)]);
		std::vector<std::string> others(rest.begin() + std::min<std::ptrdiff_t>(closeCount, std::ptrdiff_t(rest.size())), rest.end());
		std::shuffle(others.begin(), others.end(), m_rng);
		for (std::size_t i = 0; int(chosen.size()) < n && i < others.size(); ++i) chosen.push_back(others[i]);
		std::shuffle(chosen.begin(), chosen.end(), m_rng);

		std::vector<int> lines(kLines);
		std::iota(lines.begin(), lines.end(), 0);
		std::shuffle(lines.begin(), lines.end(), m_rng);
		for (std::size_t i = 0; i < chosen.size(); ++i) {
			Word w;
			w.text = chosen[i];
			w.line = lines[i];
			w.x = rnd(kWidth - int(w.text.size()) + 1);
			for (std::size_t k = 0; k < w.text.size(); ++k) {
				const std::size_t cell = std::size_t(w.line * kWidth + w.x + int(k));
				m_chars[cell] = w.text[k];
				m_owner[cell] = int(m_words.size());
			}
			if (w.text == pass) m_password = int(m_words.size());
			m_words.push_back(w);
		}

		// planted bracket pairs, in lines without a word first
		int planted = 0;
		for (std::size_t i = chosen.size(); i < lines.size() && planted < m_cfg.brackets; ++i) {
			const int line = lines[i];
			const int len = 2 + rnd(5);
			const int x = rnd(kWidth - len + 1);
			const int t = rnd(4);
			m_chars[std::size_t(line * kWidth + x)] = kOpen[t];
			for (int k = 1; k < len - 1; ++k) {
				char& ch = m_chars[std::size_t(line * kWidth + x + k)];
				if (ch == kClose[t]) ch = '.';
			}
			m_chars[std::size_t(line * kWidth + x + len - 1)] = kClose[t];
			++planted;
		}

		m_line = 0, m_x = 0;
		Add(a_de ? "> VERBINDUNG STEHT" : "> LINK ESTABLISHED", LogKind::kInfo);
		char buf[48];
		std::snprintf(buf, sizeof(buf), a_de ? "> PASSWORT: %d ZEICHEN" : "> PASSWORD: %d CHARS", m_cfg.wordLen);
		Add(buf, LogKind::kInfo);
	}

	void MemDump::Add(const std::string& a_text, LogKind a_kind)
	{
		m_log.push_back({ a_text, a_kind });
		++m_logTotal;
		if (m_log.size() > 40) m_log.erase(m_log.begin());
	}

	int MemDump::WordAt(int a_line, int a_x) const
	{
		if (a_line < 0 || a_line >= kLines || a_x < 0 || a_x >= kWidth) return -1;
		const int w = m_owner[std::size_t(a_line * kWidth + a_x)];
		return w >= 0 && !m_words[std::size_t(w)].dud ? w : -1;
	}

	bool MemDump::BracketUsed(int a_line, int a_x) const
	{
		return std::find(m_usedBrackets.begin(), m_usedBrackets.end(), a_line * kWidth + a_x) != m_usedBrackets.end();
	}

	int MemDump::BracketEnd(int a_line, int a_x) const
	{
		const char  c = At(a_line, a_x);
		const char* p = std::char_traits<char>::find(kOpen, 4, c);
		if (!p) return -1;
		const char close = kClose[p - kOpen];
		for (int x = a_x + 1; x < kWidth; ++x) {
			if (WordAt(a_line, x) >= 0) return -1;
			if (At(a_line, x) == close) return x;
		}
		return -1;
	}

	MemDump::Sel MemDump::Selection() const
	{
		Sel s;
		s.line = m_line;
		s.x0 = s.x1 = m_x;
		const int w = WordAt(m_line, m_x);
		if (w >= 0) {
			s.word = w;
			s.x0 = m_words[std::size_t(w)].x;
			s.x1 = s.x0 + int(m_words[std::size_t(w)].text.size()) - 1;
			return s;
		}
		if (!BracketUsed(m_line, m_x)) {
			const int e = BracketEnd(m_line, m_x);
			if (e > 0) {
				s.bracket = true;
				s.x1 = e;
			}
		}
		return s;
	}

	std::string MemDump::SelectedText() const
	{
		const Sel   s = Selection();
		std::string t;
		for (int x = s.x0; x <= s.x1; ++x) t += At(s.line, x);
		return t;
	}

	void MemDump::MoveH(int a_dir)
	{
		if (m_over) return;
		const Sel s = Selection();
		int       x = (s.word >= 0 ? (a_dir > 0 ? s.x1 : s.x0) : m_x) + (a_dir > 0 ? 1 : -1);
		int       col = m_line / kRows, row = m_line % kRows;
		if (x >= kWidth) col = 1 - col, x = 0;
		else if (x < 0) col = 1 - col, x = kWidth - 1;
		m_line = col * kRows + row;
		m_x = x;
		const int w = WordAt(m_line, m_x);
		if (w >= 0) m_x = m_words[std::size_t(w)].x;
	}

	void MemDump::MoveV(int a_dir)
	{
		if (m_over) return;
		const int col = m_line / kRows, row = (m_line % kRows + (a_dir > 0 ? 1 : kRows - 1)) % kRows;
		m_line = col * kRows + row;
		const int w = WordAt(m_line, m_x);
		if (w >= 0) m_x = m_words[std::size_t(w)].x;
	}

	bool MemDump::MoveTo(int a_line, int a_x)
	{
		if (m_over || a_line < 0 || a_line >= kLines || a_x < 0 || a_x >= kWidth) return false;
		m_line = a_line, m_x = a_x;
		const int w = WordAt(m_line, m_x);
		if (w >= 0) m_x = m_words[std::size_t(w)].x;
		return true;
	}

	MemDump::Result MemDump::Enter()
	{
		if (m_over) return Result::kNone;
		m_lastRemoved = -1;
		const Sel s = Selection();
		if (s.word >= 0) {
			Word& w = m_words[std::size_t(s.word)];
			Add("> " + w.text, LogKind::kInput);
			if (w.tried) {
				Add(m_de ? "> BEREITS GEPRÜFT" : "> ALREADY CHECKED", LogKind::kInfo);
				return Result::kRepeat;
			}
			char buf[16];
			w.likeness = Likeness(w.text, Password());
			std::snprintf(buf, sizeof(buf), "%d/%d", w.likeness, int(w.text.size()));
			m_guesses.push_back(buf);
			if (s.word == m_password) {
				m_won = m_over = true;
				Add(m_de ? "> TREFFER" : "> MATCH", LogKind::kGood);
				Add(m_de ? "> ZUGRIFF GEWÄHRT" : "> ACCESS GRANTED", LogKind::kGood);
				return Result::kWon;
			}
			w.tried = true;
			--m_attempts;
			++m_wrong;
			Add(m_de ? "> ABGEWIESEN" : "> REJECTED", LogKind::kBad);
			Add(std::string("> ") + buf + (m_de ? " AN DER STELLE" : " IN PLACE"), w.likeness > 0 ? LogKind::kHint : LogKind::kMiss);
			if (m_attempts <= 0) {
				m_over = true;
				Add(m_de ? "> SPERRE AKTIV" : "> LOCKED OUT", LogKind::kBad);
				return Result::kLockout;
			}
			return Result::kWrong;
		}
		if (s.bracket) {
			Add("> " + SelectedText(), LogKind::kInput);
			m_usedBrackets.push_back(s.line * kWidth + s.x0);
			std::vector<int> duds;
			for (std::size_t i = 0; i < m_words.size(); ++i)
				if (int(i) != m_password && !m_words[i].dud) duds.push_back(int(i));
			const bool refill = m_attempts < m_cfg.attempts && (duds.empty() || m_rng() % 4 == 0);
			if (refill || duds.empty()) {
				m_attempts = m_cfg.attempts;
				Add(m_de ? "> VERSUCHE AUFGEFÜLLT" : "> ATTEMPTS RESTORED", LogKind::kGood);
				return Result::kRefilled;
			}
			// prefer a word not tried yet: that one tells the most
			std::stable_partition(duds.begin(), duds.end(), [&](int i) { return !m_words[std::size_t(i)].tried; });
			int untried = 0;
			while (untried < int(duds.size()) && !m_words[std::size_t(duds[std::size_t(untried)])].tried) ++untried;
			const int pick = duds[std::size_t(untried > 0 ? int(m_rng() % uint64_t(untried)) : 0)];
			Word&     w = m_words[std::size_t(pick)];
			w.dud = true;
			for (std::size_t k = 0; k < w.text.size(); ++k) m_chars[std::size_t(w.line * kWidth + w.x + int(k))] = '.';
			m_lastRemoved = pick;
			Add(m_de ? "> ATTRAPPE GELÖSCHT" : "> DECOY REMOVED", LogKind::kGood);
			return Result::kDudRemoved;
		}
		Add(std::string("> ") + At(m_line, m_x), LogKind::kInput);
		Add(m_de ? "> UNGÜLTIG" : "> INVALID", LogKind::kInfo);
		return Result::kInvalid;
	}

	void MemDump::Elapse(int a_ms)
	{
		if (m_over || m_cfg.timeMs <= 0) return;
		m_left = std::max(0, m_left - a_ms);
		if (m_left == 0) {
			m_over = true;
			Add(m_de ? "> ZEIT ABGELAUFEN" : "> TIME IS UP", LogKind::kBad);
		}
	}

	void MemDump::Stop()
	{
		if (m_over) return;
		m_over = true;
		Add(m_de ? "> GETRENNT" : "> DISCONNECTED", LogKind::kBad);
	}
}
