#include "core/app.h"

#include "core/codegrid.h"
#include "core/util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <nlohmann/json.hpp>

namespace Hack
{
	namespace
	{
		// upper case, also for the German umlauts
		std::string Upper(std::string a)
		{
			for (const auto& [lo, up] : { std::pair{ "ä", "Ä" }, std::pair{ "ö", "Ö" }, std::pair{ "ü", "Ü" } })
				for (std::size_t p = a.find(lo); p != std::string::npos; p = a.find(lo, p + 2)) a.replace(p, 2, up);
			for (auto& ch : a) ch = char(std::toupper(static_cast<unsigned char>(ch)));
			return a;
		}
	}

	App::App(Host& a_host, Hack::Game& a_game) : m_host(a_host), m_gameIf(a_game) {}
	App::~App() = default;

	void App::Start()
	{
		LoadSettings();
		m_host.Log(std::string("hacking app ") + kVersion + " ready");
	}

	void App::OnGameLoad()
	{
		// a running game belongs to the world that is gone
		if (m_mini && !m_mini->Over()) m_mini->Stop();
		m_mini.reset();
		m_view = View::kNoTarget;
		m_target = {};
		m_picks = -1;
	}

	bool App::German() const
	{
		if (m_set.language == 1) return true;
		if (m_set.language == 2) return false;
		return m_host.PreferGerman();
	}

	std::string App::LevelName(int a_level) const
	{
		switch (a_level) {
		case kNovice: return T("ANFÄNGER", "NOVICE");
		case kAdvanced: return T("FORTGESCHRITTEN", "ADVANCED");
		case kExpert: return T("EXPERTE", "EXPERT");
		case kMaster: return T("MEISTER", "MASTER");
		case kRequiresKey: return T("SCHLÜSSEL", "KEY");
		case kInaccessible: return T("UNZUGÄNGLICH", "INACCESSIBLE");
		case kTerminalControlled: return "TERMINAL";
		case kBarred: return T("VERRIEGELT", "BARRED");
		case kChained: return T("VERKETTET", "CHAINED");
		default: return "";
		}
	}

	Rgb App::LevelColor(int a_level) const
	{
		switch (a_level) {
		case kNovice: return Rgb{ 79, 194, 122 };
		case kAdvanced: return kGold;
		case kExpert: return Rgb{ 234, 139, 44 };
		case kMaster: return Rgb{ 255, 106, 85 };
		default: return Rgb{ 214, 66, 120 };
		}
	}

	std::string App::KindName(Kind a_kind) const
	{
		switch (a_kind) {
		case Kind::kDoor: return T("Tür", "Door");
		case Kind::kContainer: return T("Container", "Container");
		case Kind::kTerminal: return "Terminal";
		default: return T("Objekt", "Object");
		}
	}

	int App::Clock() const { return int(std::max<int64_t>(0, m_host.Millis() - m_screenStart)); }

	HeadInfo App::Head() const
	{
		HeadInfo h;
		char     buf[96];
		if (m_target.found) {
			h.target = KindName(m_target.kind) + (m_target.name.empty() ? "" : " · " + m_target.name);
			h.chip = Hackable(m_target.level) || m_target.level >= 0 ? LevelName(m_target.level) : "";
			h.chipCol = LevelColor(m_target.level);
		}
		std::snprintf(buf, sizeof(buf), "%s 0x%06X", German() ? "KNOTEN" : "NODE", unsigned(m_target.formId & 0xFFFFFF));
		switch (m_view) {
		case View::kTest:
			h.micro1 = T("TESTMODUS · KEIN ZIEL", "TEST MODE · NO TARGET");
			h.micro2 = T("PROTOKOLL 7-A · SIMULATION", "PROTOCOL 7-A · SIMULATION");
			break;
		case View::kOutro:
			h.micro1 = m_won ? T("SICHERHEIT UMGANGEN · ", "SECURITY BYPASSED · ") + std::string(buf) : T("ALARM · GEGENMASSNAHME AKTIV", "ALERT · COUNTERMEASURE ACTIVE");
			h.micro2 = m_won ? T("PROTOKOLL 7-A · FREIGABE", "PROTOCOL 7-A · RELEASE") : T("PROTOKOLL 7-A · VERBINDUNG VERLOREN", "PROTOCOL 7-A · LINK LOST");
			break;
		case View::kPlay:
			h.micro1 = T("VERBINDUNG AKTIV · ", "LINK ACTIVE · ") + std::string(buf);
			h.micro2 = T("PROTOKOLL 7-A · SPUREN WERDEN VERWISCHT", "PROTOCOL 7-A · COVERING TRACKS");
			break;
		case View::kResult: {
			char s[48];
			std::snprintf(s, sizeof(s), " %d:%02d", m_sessionMs / 60000, m_sessionMs / 1000 % 60);
			h.micro1 = T("VERBINDUNG GETRENNT · SPUREN GELÖSCHT", "LINK CLOSED · TRACKS WIPED");
			h.micro2 = T("SITZUNG", "SESSION") + std::string(s) + " · " + buf;
			break;
		}
		default:
			if (m_target.found) {
				std::snprintf(buf, sizeof(buf), "%s · %.1f M · %s 0x%06X", German() ? "ZIEL ERFASST" : "TARGET LOCKED", double(m_target.distM),
					German() ? "KNOTEN" : "NODE", unsigned(m_target.formId & 0xFFFFFF));
				h.micro1 = buf;
			} else h.micro1 = T("SUCHE ZIEL …", "SEARCHING …");
			h.micro2 = T("PROTOKOLL 7-A · BEREIT", "PROTOCOL 7-A · READY");
			if (German()) std::replace(h.micro1.begin(), h.micro1.end(), '.', ',');
			break;
		}
		return h;
	}

	// ---- settings ----

	void App::LoadSettings()
	{
		std::string v;
		if (m_host.StoreGet(kGlobal, "fx", v)) m_set.effects = v != "0";
		if (m_host.StoreGet(kGlobal, "time", v)) m_set.timeLimit = v != "0";
		if (m_host.StoreGet(kGlobal, "picks", v)) m_set.digipicks = v != "0";
		if (m_host.StoreGet(kGlobal, "lang", v)) m_set.language = std::clamp(std::atoi(v.c_str()), 0, 2);
	}

	void App::SaveSettings()
	{
		const std::string fx = m_set.effects ? "1" : "0", tl = m_set.timeLimit ? "1" : "0", dp = m_set.digipicks ? "1" : "0",
						  lang = std::to_string(m_set.language);
		m_host.StoreSet(kGlobal, "fx", &fx);
		m_host.StoreSet(kGlobal, "time", &tl);
		m_host.StoreSet(kGlobal, "picks", &dp);
		m_host.StoreSet(kGlobal, "lang", &lang);
	}

	void App::ShowSettings()
	{
		m_view = View::kSettings;
		m_canvasPage = false;
		Ticks();
		std::string p = "{ \"id\": \"settings\", \"title\": " + Json(T("Override · Einstellungen", "Override · Settings")) +
		                ", \"back\": \"settings-back\", \"blocks\": [";
		p += "{ \"toggle\": " + Json(T("Effekte (Scanlines, Glitches)", "Effects (scanlines, glitches)")) + ", \"to\": \"fx:{on}\", \"on\": " +
		     (m_set.effects ? "true" : "false") + ", \"sub\": " + Json(T("Aus: ruhiges Bild, weniger Last", "Off: a still picture, less load")) + " },";
		p += "{ \"toggle\": " + Json(T("Zeitlimit", "Time limit")) + ", \"to\": \"time:{on}\", \"on\": " + (m_set.timeLimit ? "true" : "false") +
		     ", \"sub\": " + Json(T("45 bis 75 Sekunden je nach Schloss", "45 to 75 seconds by lock level")) + " },";
		p += "{ \"toggle\": " + Json(T("Digipicks verbrauchen", "Use digipicks")) + ", \"to\": \"picks:{on}\", \"on\": " +
		     (m_set.digipicks ? "true" : "false") + ", \"sub\": " + Json(T("Ein Versuch kostet einen Digipick", "A try costs a digipick")) + " },";
		p += "{ \"choice\": [" + Json(T("Automatisch", "Automatic")) + ", \"Deutsch\", \"English\"], \"to\": \"lang:{i}\", \"selected\": " +
		     std::to_string(m_set.language) + ", \"label\": " + Json(T("Sprache", "Language")) + " },";
		p += "{ \"note\": " + Json(std::string("Override ") + kVersion) + " } ] }";
		m_host.SetPage(p);
	}

	// ---- digipicks (the phone's inventory answer) ----

	void App::FetchPicks()
	{
		if (!m_set.digipicks) return;
		if (!m_host.Fetch("inventory:MISC", "picks")) m_picks = -1;
	}

	void App::ReadPicks(bool a_ok, const std::string& a_json)
	{
		if (!a_ok) {
			m_host.Log("digipicks: inventory not read (" + a_json.substr(0, 120) + ")");
			m_picks = -1;
			return;
		}
		const auto j = nlohmann::json::parse(a_json, nullptr, false);
		const nlohmann::json* rows = &j;
		if (j.is_object())
			for (const char* k : { "items", "rows" })
				if (j.contains(k) && j[k].is_array()) rows = &j[k];
		if (!rows->is_array()) {
			m_picks = -1;
			return;
		}
		auto norm = [](std::string id) {
			for (auto& ch : id) ch = char(std::toupper(static_cast<unsigned char>(ch)));
			if (id.rfind("0X", 0) == 0) id = id.substr(2);
			id.erase(0, std::min(id.find_first_not_of('0'), id.size()));
			return id;
		};
		int count = 0;
		for (const auto& r : *rows) {
			if (!r.is_object()) continue;
			const std::string id = r.contains("id") && r["id"].is_string() ? r["id"].get<std::string>() : std::string();
			const std::string name = r.contains("name") && r["name"].is_string() ? Lower(r["name"].get<std::string>()) : std::string();
			if (norm(id) != "A" && name.find("digipick") == std::string::npos) continue;
			int n = 1;
			for (const char* k : { "count", "n", "amount" })
				if (r.contains(k) && r[k].is_number()) n = r[k].get<int>();
			count += n;
			m_pickId = id;
		}
		m_picks = count;
		m_host.Log("digipicks: " + std::to_string(count));
	}

	void App::TakeDigipick()
	{
		const std::string id = m_pickId.empty() ? "0000000A" : m_pickId;
		const int         r = m_host.Action("take_item", "{ \"id\": " + Json(id) + ", \"count\": 1 }", "take");
		if (r == -2) m_host.Log("digipick: taking it is not allowed (App permissions)");
		m_tookPick = r == 0;
		if (m_picks > 0) --m_picks;
	}

	// ---- flow ----

	void App::Scan()
	{
		m_mini.reset();
		m_test = false;
		m_target = {};
		const bool found = m_gameIf.FindTarget(m_target) && m_target.found;
		if (!found) m_target = {};
		m_view = !found ? View::kNoTarget : (Hackable(m_target.level) ? View::kTarget : View::kBlocked);
		m_host.Log(found ? "target: " + KindName(m_target.kind) + " \"" + m_target.name + "\" level " + std::to_string(m_target.level) :
		                   std::string("target: none"));
		m_screenStart = m_lastScan = m_host.Millis();
		m_lockAt = found ? m_screenStart : -100000;
		m_misses = 0;
		FetchPicks();
		Show();
	}

	void App::Rescan()
	{
		m_lastScan = m_host.Millis();
		Target     t;
		const bool found = m_gameIf.FindTarget(t) && t.found;
		if (found && m_target.found && t.formId == m_target.formId) {
			m_target.distM = t.distM;
			m_misses = 0;
			return;
		}
		if (!found) {
			// lost: only after two misses in a row, so a short glance aside does not drop it
			if (!m_target.found || ++m_misses < 2) return;
			m_target = {};
			m_view = View::kNoTarget;
			m_host.Log("target: lost");
			return;
		}
		m_misses = 0;
		m_target = t;
		m_view = Hackable(t.level) ? View::kTarget : View::kBlocked;
		m_lockAt = m_host.Millis();
		m_host.Sound("move");
		m_host.Vibrate(0.15f, 0.08f);
		m_host.Log("target: " + KindName(t.kind) + " \"" + t.name + "\" level " + std::to_string(t.level));
	}

	void App::ShowTest()
	{
		if (m_mini && !m_mini->Over()) m_mini->Stop();
		m_mini.reset();
		m_test = false;
		m_target = {};
		m_view = View::kTest;
		m_screenStart = m_host.Millis();
		Show();
	}

	void App::StartTest()
	{
		const auto& g = kGames[std::size_t(std::clamp(m_testGame, 0, int(std::size(kGames)) - 1))];
		m_test = true;
		m_target = {};
		m_target.found = true;
		m_target.formId = 0x00FE57;
		m_target.kind = g.kind;
		m_target.level = m_testLevel;
		m_target.name = T("Testziel", "Test target");
		m_host.Log(std::string("test round: ") + g.id + " level " + std::to_string(m_testLevel));
		StartGame(g.id);
	}

	void App::StartGame(const std::string& a_id)
	{
		m_mini = a_id.empty() ? MakeMiniGame(m_target.kind) : MakeMiniGameById(a_id);
		if (!m_mini) m_mini = MakeMiniGame(m_target.kind);
		m_mini->SetLanguage(German());
		m_manual = !m_test && m_mini->Id() == kManualGame;
		const uint64_t seed = uint64_t(m_host.Millis()) * 0x9E3779B97F4A7C15ull ^ m_target.formId;
		m_mini->Start(m_target.level, m_set.timeLimit, seed);
		m_view = View::kPlay;
		m_screenStart = m_lastTick = m_host.Millis();
		m_intro = true;
		m_sessionMs = 0;
		m_won = m_unlocked = m_keptPick = m_tookPick = false;
		m_unlockWhy.clear();
		m_host.Sound("ok");
		m_host.Log("game " + m_mini->Id() + " started (level " + std::to_string(m_target.level) + ")");
		Show();
	}

	void App::Finish(bool a_userStop)
	{
		if (!m_mini) return;
		if (!m_mini->Over()) m_mini->Stop();
		m_won = m_mini->Won();
		for (const auto& g : m_mini->Goals(German()))
			if (g.id == "digipick" && g.state == GoalInfo::kDone) m_keptPick = true;
		if (m_test) {
			// a test round opens nothing and costs nothing
			m_unlocked = m_won;
			m_host.Log(std::string("test round ") + (m_won ? "won" : "lost"));
		} else {
			if (m_won) {
				m_unlocked = m_gameIf.Unlock(m_target.formId, m_unlockWhy);
				m_host.Log(m_unlocked ? "unlocked" : "unlock failed: " + m_unlockWhy);
			}
			if (m_set.digipicks && !m_keptPick && m_picks != 0 && !m_manual) TakeDigipick();
		}
		m_host.Sound(m_won && m_unlocked ? "ok" : "back");
		m_host.Vibrate(m_won ? 0.3f : 0.6f, m_won ? 0.15f : 0.35f);
		// first the outro: the way through, or the security system fighting back (not when the player cut the link)
		m_view = !a_userStop ? View::kOutro : View::kResult;
		m_screenStart = m_host.Millis();
		if (m_view == View::kOutro && !m_won) m_host.Vibrate(0.8f, 0.5f);
		Show();
	}

	void App::Ticks()
	{
		int want = 0;
		if (m_shown && m_view != View::kSettings) {
			if (m_view == View::kPlay) want = m_set.effects || m_intro || (m_mini && m_mini->Animating()) ? 80 : 250;
			else if (m_view == View::kOutro) want = 60;
			else if (m_view == View::kResult || m_view == View::kTest) want = m_set.effects ? 150 : 0;
			else if (m_view == View::kNoTarget) want = m_set.effects ? 80 : 150;  // the running search: the radar
			else want = 150;
		}
		if (want == m_tickMs) return;
		m_tickMs = want;
		m_host.SetTimer("fx", uint32_t(want), want > 0);
	}

	void App::Tick()
	{
		const int64_t now = m_host.Millis();
		const int     dt = int(std::clamp<int64_t>(now - m_lastTick, 0, 300));
		m_lastTick = now;
		if (m_view == View::kOutro) {
			if (Clock() >= (m_won ? Draw::kUnlockMs : Draw::kBreachMs)) {
				m_view = View::kResult;
				m_screenStart = now;
				Show();
			} else Redraw();
			return;
		}
		if (m_view == View::kPlay && m_mini) {
			if (m_intro && Clock() >= Draw::kIntroMs + m_mini->IntroMs()) {
				m_intro = false;
				Ticks();
			}
			if (!m_intro) {
				m_mini->Elapse(dt);
				m_sessionMs += dt;
			}
			if (m_mini->Over()) {
				Finish();
				return;
			}
			Ticks();  // a game that moves by itself keeps the fast timer
			const int sec = m_mini->TimeLeftMs() / 1000;
			if (!m_set.effects && sec == m_lastSecond && !m_intro && !m_mini->Animating() && now - m_lastKeyAt > 700) return;  // still: only after a key
			m_lastSecond = sec;
		}
		const bool scanning = m_view == View::kTarget || m_view == View::kNoTarget || m_view == View::kBlocked;
		if (scanning && now - m_lastScan >= kScanMs) {
			const auto before = m_target.formId;
			const auto view = m_view;
			Rescan();
			if (m_view != view || m_target.formId != before) {
				Ticks();
				Redraw();
				return;
			}
		}
		const bool lockOn = now - m_lockAt < kLockOnMs + 100;
		if (m_set.effects || m_view == View::kPlay || scanning || lockOn) Redraw();
	}

	int App::Key(int a_key)
	{
		switch (m_view) {
		case View::kTarget:
			if (a_key == kEnter) {
				if (m_set.digipicks && m_picks == 0) {
					m_host.Sound("back");
					return 1;
				}
				StartGame();
				return 1;
			}
			if (a_key == kRight) return StartGame(kManualGame), 1;  // the manual way: no digipick
			if (a_key == kDown) return ShowSettings(), 1;
			if (a_key == kUp) return ShowTest(), 1;
			return a_key == kBack ? 0 : 1;
		case View::kNoTarget:
		case View::kBlocked:
			if (a_key == kDown) return ShowSettings(), 1;
			if (a_key == kUp) return ShowTest(), 1;
			return a_key == kBack ? 0 : 1;
		case View::kTest: {
			const int n = int(std::size(kGames));
			if (a_key == kUp || a_key == kDown) m_testGame = (m_testGame + (a_key == kDown ? 1 : n - 1)) % n;
			else if (a_key == kLeft || a_key == kRight) m_testLevel = std::clamp(m_testLevel + (a_key == kRight ? 1 : -1), 0, 3);
			else if (a_key == kEnter) return StartTest(), 1;
			else if (a_key == kBack) return Scan(), 1;
			m_host.Sound("move");
			Redraw();
			return 1;
		}
		case View::kPlay:
			if (!m_mini) return 0;
			if (m_intro && a_key != kBack) return 1;  // the screen still builds
			if (a_key == kBack) {
				m_host.Dialog("disconnect", T("Verbindung trennen?", "Disconnect?"),
					T("Der Hack endet mit dem, was im Puffer steht.", "The hack ends with what the buffer holds."), T("Trennen", "Disconnect"),
					T("Weiter", "Continue"));
				return 1;
			}
			m_lastKeyAt = m_host.Millis();
			if (m_mini->Key(a_key, Clock())) {
				if (a_key == kEnter) {
					const std::string fb = m_mini->Feedback();
					m_host.Sound(fb == "wrong" ? "back" : (fb == "bonus" ? "ok" : "move"));
					if (fb == "wrong") m_host.Vibrate(0.35f, 0.12f);
				}
				if (m_mini->Over()) Finish();
				else Redraw();
			}
			return 1;
		case View::kOutro: return 1;
		case View::kResult:
			// the summary only ends: back to the scan (or the test menu)
			if (a_key == kEnter || a_key == kBack) return m_test ? ShowTest() : Scan(), 1;
			return 1;
		case View::kSettings:
		default: return 0;
		}
	}

	int App::OnEvent(const Event& ev)
	{
		const std::string& t = ev.target;
		switch (ev.type) {
		case kOpen:
			m_shown = true;
			if (t == "settings") {
				ShowSettings();
				return 0;
			}
			if (m_view == View::kPlay && m_mini && !m_mini->Over()) {
				// back to a running game: a short connect again
				m_screenStart = m_lastTick = m_host.Millis();
				m_intro = true;
				Show();
			} else if (m_test && (m_view == View::kResult || m_view == View::kOutro)) {
				ShowTest();
			} else Scan();  // after a finished hack: a fresh scan
			return 0;
		case kClose:
			m_shown = false;
			m_canvasPage = false;
			Ticks();
			return 0;
		case kPhone:
			if (ev.value == 0) {
				m_shown = false;
				m_canvasPage = false;
				Ticks();
			}
			return 0;
		case kKeyEvent: return Key(ev.key);
		case kLanguage:
			if (m_view == View::kSettings) ShowSettings();
			else if (m_shown) Redraw();
			return 0;
		case kLink:
			if (t.rfind("fx:", 0) == 0) m_set.effects = t == "fx:1";
			else if (t.rfind("time:", 0) == 0) m_set.timeLimit = t == "time:1";
			else if (t.rfind("picks:", 0) == 0) m_set.digipicks = t == "picks:1";
			else if (t.rfind("lang:", 0) == 0) m_set.language = std::clamp(std::atoi(t.c_str() + 5), 0, 2);
			else if (t == "settings-back") {
				Scan();
				return 0;
			}
			SaveSettings();
			ShowSettings();
			return 0;
		case kDialog:
			if (t == "disconnect" && ev.value == 0 && m_view == View::kPlay && m_mini) Finish(true);
			return 0;
		case kTimer:
			if (t == "fx" && m_shown) Tick();
			return 0;
		case kFetch:
			if (t == "picks") {
				ReadPicks(ev.value != 0, ev.text);
				if (m_shown && m_view == View::kTarget) Redraw();
			}
			return 0;
		case kAction:
			if (t == "take") m_host.Log(std::string("digipick taken: ") + (ev.value ? "yes" : "no (" + ev.text + ")"));
			return 0;
		default: return 0;
		}
	}

	// ---- drawing ----

	void App::Show()
	{
		if (!m_canvasPage) {
			m_host.SetPage("{ \"id\": \"hack\", \"canvas\": \"mem:screen\", \"blocks\": [] }");
			m_canvasPage = true;
		}
		Ticks();
		Redraw();
	}

	void App::Redraw()
	{
		if (m_view == View::kSettings) return;
		int w = 0, h = 0;
		m_host.CanvasSize(w, h);
		w = std::clamp(w, 64, 2048);
		h = std::clamp(h, 64, 2048);
		const bool             de = German();
		std::function<Image()> draw;
		Effects                fx;
		fx.tMs = Clock();
		fx.strength = m_set.effects ? 1.0f : 0.0f;
		const HeadInfo head = Head();

		switch (m_view) {
		case View::kTarget: {
			TargetScene s;
			s.head = head;
			s.fx = fx;
			s.panelTitle = T("ZIEL", "TARGET");
			s.panelRight = T("SCHLOSS ERKANNT", "LOCK FOUND");
			s.name = m_target.name.empty() ? KindName(m_target.kind) : m_target.name;
			char sub[64];
			std::snprintf(sub, sizeof(sub), "%.1f M", double(m_target.distM));
			std::string d = sub;
			if (de) std::replace(d.begin(), d.end(), '.', ',');
			s.sub = Upper(KindName(m_target.kind)) + " · " + d;
			const auto mini = MakeMiniGame(m_target.kind);
			s.rows.push_back({ T("OBJEKT", "OBJECT"), KindName(m_target.kind) + T(" (verschlossen)", " (locked)") });
			std::string lvl = LevelName(m_target.level);
			if (!lvl.empty()) {
				lvl = lvl.substr(0, 1) + Lower(lvl.substr(1));
				for (const auto& [up, lo] : { std::pair{ "Ä", "ä" }, std::pair{ "Ö", "ö" }, std::pair{ "Ü", "ü" } })
					for (std::size_t p = lvl.find(up); p != std::string::npos; p = lvl.find(up, p + 2)) lvl.replace(p, 2, lo);
			}
			s.rows.push_back({ T("SCHLOSS", "LOCK"), lvl });
			s.rows.push_back({ "SECURITY", mini->Name(de) });
			std::string cost = !m_set.digipicks ? T("Keine", "None") :
			                   T("1 Digipick pro Versuch", "1 digipick per try") +
			                       (m_picks >= 0 ? T(" · du hast ", " · you carry ") + std::to_string(m_picks) : std::string());
			s.rows.push_back({ T("KOSTEN", "COST"), cost });
			mini->Start(m_target.level, true, 1);
			s.rows.push_back({ T("ZEIT", "TIME"), m_set.timeLimit ? std::to_string(mini->TimeMs() / 1000) + " s" : T("ohne Limit", "no limit") });
			s.rows.push_back({ T("MANUELL", "MANUAL"), T("Datenstrom · ohne Digipick", "Data stream · no digipick") });
			if (m_set.digipicks && m_picks == 0)
				s.warn = T("Keine Digipicks im Inventar. Mit → geht es manuell.", "No digipicks in your inventory. → goes in manually.");
			s.button = T("HACK STARTEN", "START HACK");
			s.prompts = { { "Enter", T("Starten", "Start") }, { "→", T("Manuell", "Manual") }, { "↑", T("Test", "Test") },
				{ "↓", T("Optionen", "Options") }, { BackKey(), T("Zurück", "Back") } };
			s.lockAge = int(m_host.Millis() - m_lockAt);
			if (s.lockAge < kLockOnMs) s.panelRight = T("ZIEL ERFASST", "TARGET ACQUIRED");
			s.live = T("LIVE-SCAN AKTIV", "LIVE SCAN ON");
			draw = [s, w, h]() { return DrawTarget(s, w, h); };
			break;
		}
		case View::kNoTarget:
		case View::kBlocked: {
			MessageScene s;
			s.head = head;
			s.fx = fx;
			if (m_view == View::kNoTarget) {
				s.panelTitle = T("SCAN LÄUFT", "SCANNING");
				s.scanning = true;
				s.title = T("Kein Ziel im Blick", "No target in sight");
				s.text = T("Schau auf eine verschlossene Tür, ein Terminal oder einen Container in ein paar Metern. Die App erfasst es von selbst.",
					"Look at a locked door, terminal or container a few metres away. The app picks it up by itself.");
				s.scanLabel = T("SCANNE BLICKFELD", "SCANNING VIEW");
				s.lines = { T("Reichweite bis 4,5 m", "Range up to 4.5 m") };
			} else {
				s.bad = true;
				s.panelTitle = T("GESPERRT", "BLOCKED");
				s.title = (m_target.name.empty() ? KindName(m_target.kind) : m_target.name) + T(" lässt sich nicht hacken", " cannot be hacked");
				switch (m_target.level) {
				case kRequiresKey: s.text = T("Dieses Schloss braucht einen Schlüssel.", "This lock needs a key."); break;
				case kTerminalControlled: s.text = T("Diese Tür wird von einem Terminal gesteuert.", "This door is controlled by a terminal."); break;
				case kInaccessible: s.text = T("Dieses Schloss ist unzugänglich.", "This lock is inaccessible."); break;
				default: s.text = T("Dieses Schloss ist nicht für Digipicks gemacht.", "This lock is not made for digipicks."); break;
				}
				s.lines = { T("Schlösser mit Schlüssel oder „unzugänglich“ bleiben zu", "Locks that need a key or are inaccessible stay shut"),
					T("Türen, die ein Terminal steuert, bleiben zu", "Doors that a terminal controls stay shut"),
					T("So bleiben Quests unberührt", "So quests stay untouched") };
			}
			s.prompts = { { "↑", T("Testmenü", "Test menu") }, { "↓", T("Einstellungen", "Settings") }, { BackKey(), T("Zurück", "Back") } };
			s.lockAge = int(m_host.Millis() - m_lockAt);
			s.live = T("LIVE-SCAN AKTIV", "LIVE SCAN ON");
			draw = [s, w, h]() { return DrawMessage(s, w, h); };
			break;
		}
		case View::kTest: {
			MenuScene s;
			s.head = head;
			s.fx = fx;
			s.panelTitle = T("TESTMODUS", "TEST MODE");
			s.panelRight = T("OHNE ZIEL · OHNE KOSTEN", "NO TARGET · NO COST");
			for (const auto& g : kGames) {
				const auto mini = MakeMiniGameById(g.id);
				const std::string id = g.id;
				std::string       sub = id == "memdump" ? T("TERMINALS · PASSWORT IM SPEICHER FINDEN", "TERMINALS · FIND THE PASSWORD IN MEMORY") :
				                        id == "pipes"   ? T("TÜREN · LEITUNGEN DREHEN, STROMKREIS SCHLIESSEN", "DOORS · TURN THE PIPES, CLOSE THE CIRCUIT") :
				                        id == "datastream" ? T("MANUELL · FRAGMENTE ABGREIFEN, CODE UMSCHREIBEN", "MANUAL · GRAB FRAGMENTS, REWRITE THE CODE") :
				                                          T("CONTAINER · CODES IN DEN PUFFER", "CONTAINERS · CODES INTO THE BUFFER");
				s.items.push_back({ mini->Name(de), sub });
			}
			s.selected = m_testGame;
			s.levelLabel = T("SCHLOSSSTUFE", "LOCK LEVEL");
			for (int l = 0; l < 4; ++l) {
				s.levels.push_back(LevelName(l));
				s.levelCols.push_back(LevelColor(l));
			}
			s.level = m_testLevel;
			s.note = T("Testrunden öffnen nichts und kosten keine Digipicks.", "Test rounds open nothing and cost no digipicks.");
			s.prompts = { { "↑ ↓", T("Spiel", "Game") }, { "← →", T("Stufe", "Level") }, { "Enter", T("Starten", "Start") },
				{ BackKey(), T("Zurück", "Back") } };
			draw = [s, w, h]() { return DrawMenu(s, w, h); };
			break;
		}
		case View::kOutro:
		case View::kPlay: {
			if (!m_mini) return;
			PlayScene s;
			s.head = head;
			s.fx = fx;
			s.paint = m_mini->Paint(de, fx.tMs);
			s.intro = m_intro;
			char node[64];
			std::snprintf(node, sizeof(node), "%s 0x%06X", de ? "VERBINDUNG ZU KNOTEN" : "CONNECTING TO NODE", unsigned(m_target.formId & 0xFFFFFF));
			s.introTitle = node;
			s.introSub = T("HANDSHAKE · SCHLÜSSEL TAUSCHEN · SCHICHT 1", "HANDSHAKE · KEY EXCHANGE · LAYER 1");
			s.prompts = m_mini->Keys(de, BackKey());
			if (m_view == View::kOutro) {
				s.intro = false;
				s.breachAge = fx.tMs;
				s.breachWon = m_won;
				s.breachTitle = m_won ? T("ZUGRIFF GEWÄHRT", "ACCESS GRANTED") : T("ZUGRIFF ABGEWEHRT", "INTRUSION BLOCKED");
				s.breachSub = m_won ? T("SICHERHEITSSYSTEM UMGANGEN · SCHLOSS FREI", "SECURITY BYPASSED · LOCK RELEASED") :
				                      T("SICHERHEITSSYSTEM HAT DIE VERBINDUNG GEKAPPT", "THE SECURITY SYSTEM CUT THE LINK");
				s.prompts = {};
			}
			draw = [s, w, h]() { return DrawPlay(s, w, h); };
			break;
		}
		case View::kResult: {
			if (!m_mini) return;
			ResultScene s;
			s.head = head;
			s.fx = fx;
			s.won = m_won && m_unlocked;
			s.goals = m_mini->Goals(de);
			int done = 0;
			for (const auto& g : s.goals) {
				if (g.state == GoalInfo::kDone) ++done;
				std::string st;
				if (g.state == GoalInfo::kDone) st = T("GESCHAFFT", "DONE");
				else if (g.id == "digipick") st = m_set.digipicks ? T("VERPASST · 1 DIGIPICK WEG", "MISSED · 1 DIGIPICK USED") : T("VERPASST", "MISSED");
				else st = T("VERPASST", "MISSED");
				s.goalStates.push_back(st);
			}
			s.buffer = m_mini->Buffer();
			s.bufferMax = m_mini->BufferMax();
			s.bufferLabel = m_mini->BufferLabel(de);
			s.panelTitle = s.won ? T("ZUGRIFF GEWÄHRT", "ACCESS GRANTED") : T("ZUGRIFF VERWEIGERT", "ACCESS DENIED");
			s.panelRight = std::to_string(done) + T(" VON ", " OF ") + std::to_string(s.goals.size()) + T(" ZIELEN", " GOALS");
			if (m_test) s.title = m_won ? T("Testlauf geschafft", "Test passed") : T("Testlauf gescheitert", "Test failed");
			else if (s.won) s.title = KindName(m_target.kind) + T(" entsperrt", " unlocked");
			else if (m_won) s.title = T("Schloss nicht geöffnet", "Lock not opened");
			else s.title = T("Hack fehlgeschlagen", "Hack failed");
			if (m_won && !m_unlocked) s.sub = Shorten(m_unlockWhy, 60);
			else if (!m_mini->Summary(de).empty()) s.sub = m_mini->Summary(de);
			else {
				const int left = m_mini->TimeMs() > 0 ? m_mini->TimeLeftMs() : 1;
				s.sub = std::to_string(s.buffer.size()) + T(" von ", " of ") + std::to_string(s.bufferMax) + T(" Pufferplätzen", " buffer slots") +
				        (left == 0 ? T(" · Zeit abgelaufen", " · time is up") : std::string());
			}
			s.sub = Upper(s.sub);
			s.prompts = { { "Enter", T("Beenden", "Finish") } };
			draw = [s, w, h]() { return DrawResult(s, w, h); };
			break;
		}
		default: return;
		}

		{
			std::lock_guard lk(m_drawLock);
			m_nextDraw = std::move(draw);
			if (m_drawQueued) return;
			m_drawQueued = true;
		}
		m_host.Post([this]() -> std::function<void()> {
			while (true) {
				std::function<Image()> f;
				{
					std::lock_guard lk(m_drawLock);
					f = std::move(m_nextDraw);
					m_nextDraw = nullptr;
					if (!f) {
						m_drawQueued = false;
						return nullptr;
					}
				}
				const Image img = f();
				m_host.SetImage("screen", &img);
			}
		});
	}
}
