#include "core/app.h"
#include "core/wire.h"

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

	namespace
	{
		constexpr float   kAlarmFill[4] = { 0.25f, 0.34f, 0.5f, 1.0f };
		constexpr int64_t kAlarmDrainMs = 180000;
		float AlarmFill(int a_level) { return kAlarmFill[std::clamp(a_level, 0, 3)]; }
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
			// the manual way plays harder than the lock: its level shows while it runs
			const bool manual = m_manual && (m_view == View::kPlay || m_view == View::kOutro || m_view == View::kResult);
			const int  lvl = manual ? m_playLevel : m_target.level;
			h.chip = Hackable(lvl) || lvl >= 0 ? LevelName(lvl) : "";
			h.chipCol = LevelColor(lvl);
		}
		std::snprintf(buf, sizeof(buf), "%s 0x%06X", German() ? "KNOTEN" : "NODE", unsigned(m_target.formId & 0xFFFFFF));
		switch (m_view) {
		case View::kSettings:
			h.micro1 = T("SYSTEMKONFIGURATION \xC2\xB7 LOKAL", "SYSTEM CONFIGURATION \xC2\xB7 LOCAL");
			h.micro2 = T("PROTOKOLL 7-A \xC2\xB7 BEREIT", "PROTOCOL 7-A \xC2\xB7 READY");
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
		if (m_host.StoreGet(kGlobal, "lang", v)) m_set.language = std::clamp(std::atoi(v.c_str()), 0, 2);
		if (m_host.StoreGet(kGlobal, "scan", v)) m_set.scanStyle = std::clamp(std::atoi(v.c_str()), 0, 3);
	}

	void App::SaveSettings()
	{
		const std::string fx = m_set.effects ? "1" : "0", lang = std::to_string(m_set.language);
		m_host.StoreSet(kGlobal, "fx", &fx);
		m_host.StoreSet(kGlobal, "lang", &lang);
		const std::string scan = std::to_string(m_set.scanStyle);
		m_host.StoreSet(kGlobal, "scan", &scan);
	}

	// the options: a release note (.nfo) on the app's canvas
	void App::ShowSettings()
	{
		m_view = View::kSettings;
		m_optSel = -1;
		m_optScroll = 0;
		m_optPast = false;
		m_screenStart = m_host.Millis();
		Show();
	}

	NfoScene App::Nfo() const
	{
		NfoScene s;
		s.version = kVersion;
		s.options = { { "EFFECTS", "scanlines & glitches", { "ON", "OFF" }, m_set.effects ? 0 : 1 },
			{ "LANGUAGE", "follows the phone", { "AUTO", "DEUTSCH", "ENGLISH" }, m_set.language },
			{ "SCANNER", "model box", { "PATTERNS", "SPECTRUM", "WATERFALL", "RING" }, m_set.scanStyle } };
		s.selected = m_optSel;
		s.scroll = m_optScroll;
		return s;
	}

	// the options come first: ↓ walks through them, then reads on through the manual and the notes; ↑ goes back the same way
	int App::OptionsKey(int a_key)
	{
		const NfoScene   s = Nfo();
		const NfoMetrics m = MeasureNfo(s);
		const int        n = int(s.options.size());
		constexpr float  kStep = 42;
		if (a_key == kBack) return Scan(), 1;
		// the options in full view (and the page scrolled so they are)
		const auto optionsShown = [&]() { return m_optScroll <= m.optionsTop - 30 && m_optScroll + m.viewH >= m.optionsBottom + 8; };
		const auto showOptions = [&]() {
			m_optScroll = std::clamp(m_optScroll, std::max(0.0f, m.optionsBottom + 8 - m.viewH), std::max(0.0f, m.optionsTop - 30));
		};
		if (a_key == kDown) {
			if (m_optSel >= 0 && m_optSel < n - 1) ++m_optSel;
			else if (m_optSel >= 0) m_optSel = -1, m_optPast = true, m_optScroll = std::min(m.maxScroll, m_optScroll + kStep);  // read on
			else if (!m_optPast && optionsShown()) m_optSel = 0;
			else m_optScroll = std::min(m.maxScroll, m_optScroll + kStep);
			if (m_optSel >= 0) showOptions();
		} else if (a_key == kUp) {
			if (m_optSel > 0) --m_optSel;
			else if (m_optSel == 0) m_optSel = -1, m_optScroll = 0;
			else if (m_optPast && optionsShown()) m_optSel = n - 1, m_optPast = false;
			else {
				m_optScroll = std::max(0.0f, m_optScroll - kStep);
				if (m_optPast && optionsShown()) m_optSel = n - 1, m_optPast = false;
			}
			if (m_optSel >= 0) showOptions();
		} else if ((a_key == kLeft || a_key == kRight || a_key == kEnter) && m_optSel >= 0) {
			const int d = a_key == kLeft ? -1 : 1;
			auto      wrap = [d](int v, int k) { return (v + d + k) % k; };
			if (m_optSel == 0) m_set.effects = !m_set.effects;
			else if (m_optSel == 1) m_set.language = wrap(m_set.language, 3);
			else m_set.scanStyle = wrap(m_set.scanStyle, 4);
			SaveSettings();
		} else return 1;
		m_host.Sound("move");
		Redraw();
		return 1;
	}

	// ---- digipicks (read and taken in the game itself: no app permission needed) ----

	void App::FetchPicks()
	{
		m_picks = m_gameIf.Digipicks();
		m_rank = m_gameIf.SecurityRank();
	}

	void App::TakeDigipick()
	{
		std::string why;
		const int   before = m_picks;
		m_tookPick = m_gameIf.TakeDigipick(why);
		m_host.Log(m_tookPick ? std::string("digipick taken") : "digipick not taken: " + why);
		// the game removes it a moment later (script): count it down now, the next scan reads the real number
		if (m_tookPick && before > 0) m_picks = before - 1;
	}

	// ---- flow ----

	void App::Scan()
	{
		m_mini.reset();
		m_target = {};
		const bool found = m_gameIf.FindTarget(m_target) && m_target.found;
		if (!found) m_target = {};
		m_hasAmb = !found && m_gameIf.GetAmbient(m_ambWant);
		m_ambHist.clear();
		if (m_hasAmb) {
			m_amb = m_ambWant;
			m_ambHist.assign(64, m_amb);  // the waterfall starts full
			m_excite = m_amb.aimed >= 0 ? 1.0f : 0.0f;
		}
		m_view = !found ? View::kNoTarget : (Hackable(m_target.level) ? View::kTarget : View::kBlocked);
		m_host.Log(found ? "target: " + KindName(m_target.kind) + " \"" + m_target.name + "\" level " + std::to_string(m_target.level) :
		                   std::string("target: none"));
		m_screenStart = m_lastScan = m_host.Millis();
		m_lockAt = found ? m_screenStart : -100000;
		m_lostAt = -100000;
		m_misses = 0;
		FetchPicks();
		m_button = (m_set.digipicks && m_picks == 0) || !PickAllowed() ? 1 : 0;
		Show();
	}

	// the scanner's echo glides to the newest reading (the game is read every kScanMs), and the waterfall keeps a
	// row every kAmbRowMs
	void App::StepAmbient(int64_t a_now, int a_dt)
	{
		const float k = std::clamp(float(a_dt) / 350.0f, 0.0f, 1.0f);
		m_excite += ((m_ambWant.aimed >= 0 ? 1.0f : 0.0f) - m_excite) * std::clamp(float(a_dt) / 250.0f, 0.0f, 1.0f);
		m_amb.aimed = m_ambWant.aimed, m_amb.aimedDist = m_ambWant.aimedDist;
		for (int b = 0; b < kBands; ++b) {
			m_amb.strength[b] += (m_ambWant.strength[b] - m_amb.strength[b]) * k;
			m_amb.bearing[b] += (m_ambWant.bearing[b] - m_amb.bearing[b]) * k;
		}
		if (a_now - m_ambRowAt >= kAmbRowMs) {
			m_ambRowAt = a_now;
			m_ambHist.push_back(m_amb);
			++m_ambRows;
			if (m_ambHist.size() > 64) m_ambHist.erase(m_ambHist.begin());
		}
	}

	void App::Rescan()
	{
		m_lastScan = m_host.Millis();
		FetchPicks();
		Target     t;
		const bool found = m_gameIf.FindTarget(t) && t.found;
		if (!found) m_hasAmb = m_gameIf.GetAmbient(m_ambWant);
		if (found && m_target.found && t.formId == m_target.formId) {
			m_target.distM = t.distM;
			m_misses = 0;
			return;
		}
		if (!found) {
			// lost: only after two misses in a row, so a short glance aside does not drop it
			if (!m_target.found || ++m_misses < 2) return;
			m_lost = m_target;
			m_lostAt = m_host.Millis();
			m_target = {};
			m_view = View::kNoTarget;
			m_host.Log("target: lost");
			return;
		}
		m_misses = 0;
		m_target = t;
		m_view = Hackable(t.level) ? View::kTarget : View::kBlocked;
		m_button = (m_set.digipicks && m_picks == 0) || !PickAllowed() ? 1 : 0;
		m_lockAt = m_host.Millis();
		m_host.Sound("move");
		m_host.Vibrate(0.15f, 0.08f);
		m_host.Log("target: " + KindName(t.kind) + " \"" + t.name + "\" level " + std::to_string(t.level));
	}

	// the manual way's alarm: a failed try fills it by the lock's real level, it drains in kAlarmDrainMs (about an hour
	// of game time); full: the people near the lock are alarmed
	float App::AlarmNow() const
	{
		const float drained = float(m_host.Millis() - m_alarm.at) / float(kAlarmDrainMs);
		return std::clamp(m_alarm.level - drained, 0.0f, 1.0f);
	}

	void App::StartGame(const std::string& a_id)
	{
		m_mini = a_id.empty() ? MakeMiniGame(m_target.kind) : MakeMiniGameById(a_id);
		if (!m_mini) m_mini = MakeMiniGame(m_target.kind);
		m_mini->SetLanguage(German());
		m_manual = m_mini->Id() == kManualGame;
		m_playLevel = ManualLevel(m_target.level, m_manual);
		const uint64_t seed = uint64_t(m_host.Millis()) * 0x9E3779B97F4A7C15ull ^ m_target.formId;
		m_mini->Start(m_playLevel, m_set.timeLimit, seed);
		m_view = View::kPlay;
		m_screenStart = m_lastTick = m_host.Millis();
		m_intro = true;
		m_sessionMs = 0;
		m_won = m_unlocked = m_keptPick = m_tookPick = m_alarmRaised = false;
		m_unlockWhy.clear();
		m_host.Sound("ok");
		m_host.Log("game " + m_mini->Id() + " started (level " + std::to_string(m_playLevel) + ")");
		Show();
	}

	void App::Finish(bool a_userStop)
	{
		if (!m_mini) return;
		if (!m_mini->Over()) m_mini->Stop();
		m_won = m_mini->Won();
		for (const auto& g : m_mini->Goals(German()))
			if (g.id == "digipick" && g.state == GoalInfo::kDone) m_keptPick = true;
		if (m_won) {
			m_unlocked = m_gameIf.Unlock(m_target.formId, m_unlockWhy);
			m_host.Log(m_unlocked ? "unlocked" : "unlock failed: " + m_unlockWhy);
		}
		if (m_set.digipicks && !m_keptPick && m_picks != 0 && !m_manual) TakeDigipick();
		if (m_manual && !m_won) {
			float level = AlarmNow() + AlarmFill(m_target.level);
			if (level >= 0.999f) {
				m_alarmRaised = true;
				m_alarmPeople = m_gameIf.RaiseAlarm(m_target.formId);
				m_host.Log("alarm raised: " + std::to_string(m_alarmPeople) + " people");
				level = 0;
			}
			m_alarm = { level, m_host.Millis() };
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
			if (m_view == View::kPlay) want = m_mini && m_mini->Animating() ? 40 : (m_set.effects || m_intro ? 80 : 250);  // moving games: smooth
			else if (m_view == View::kOutro) want = 60;
			else if (m_view == View::kResult) want = m_set.effects ? 150 : 0;
			else if (m_view == View::kNoTarget) want = m_set.effects ? 80 : 150;  // the running search: the radar
			else if (m_view == View::kTarget) want = 40;                          // the turning model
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
			if (m_mouse) Point();  // the stream moves under a cursor that stands still
			const int sec = m_mini->TimeLeftMs() / 1000;
			if (!m_set.effects && sec == m_lastSecond && !m_intro && !m_mini->Animating() && now - m_lastKeyAt > 700) return;  // still: only after a key
			m_lastSecond = sec;
		}
		const bool scanning = m_view == View::kTarget || m_view == View::kNoTarget || m_view == View::kBlocked;
		if (m_view == View::kNoTarget && m_hasAmb) StepAmbient(now, dt);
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
		const bool lockOn = now - m_lockAt < kTargetBuildMs + 100;
		if (m_set.effects || m_view == View::kPlay || m_view == View::kTarget || scanning || lockOn) Redraw();
	}

	int App::Key(int a_key)
	{
		switch (m_view) {
		case View::kTarget:
			if (a_key == kEnter) {
				if (m_button == 2) return ShowSettings(), 1;          // the cog: options
				if (m_button == 1) return StartGame(kManualGame), 1;  // the manual way: no digipick
				if ((m_set.digipicks && m_picks == 0) || !PickAllowed()) {
					m_host.Sound("back");
					return 1;
				}
				StartGame();
				return 1;
			}
			if (a_key == kLeft || a_key == kRight) {
				m_button = std::clamp(m_button + (a_key == kRight ? 1 : -1), 0, 2);
				m_host.Sound("move");
				Redraw();
				return 1;
			}
			return a_key == kBack ? 0 : 1;
		case View::kNoTarget:
		case View::kBlocked:
			if (a_key == kEnter) return ShowSettings(), 1;  // the cog is the only button here
			return a_key == kBack ? 0 : 1;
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
			// the summary only ends: back to the scan
			if (a_key == kEnter || a_key == kBack) return Scan(), 1;
			return 1;
		case View::kSettings: return OptionsKey(a_key);
		default: return 0;
		}
	}

	// ---- mouse ----

	PhoneMouse::Targets App::Targets() const
	{
		std::lock_guard lk(m_drawLock);
		return m_targets;
	}

	Prompts App::Named(Prompts a_prompts) const
	{
		for (auto& [key, label] : a_prompts) key = PhoneMouse::PromptName(key, m_mouse, German());
		return a_prompts;
	}

	void App::Point()
	{
		if (!m_shown) return;
		const int at = Targets().At(m_mouseX, m_mouseY);
		if (at == m_hover) return;
		m_hover = at;
		if (PointAt(at, false)) Redraw();
	}

	// As in the phone's own apps: the cursor passing over a button, an option or a part of a game selects it, a click takes it
	// at once; a click on nothing does nothing.
	bool App::PointAt(int a_id, bool a_click)
	{
		switch (m_view) {
		case View::kTarget:
			if (a_id < kTargetButton || a_id > kTargetButton + 2) return false;
			m_button = a_id - kTargetButton;
			return true;
		case View::kNoTarget:
		case View::kBlocked: return a_id == kTargetButton + 2;
		case View::kPlay:
			if (!m_mini || m_intro || a_id < kMiniTarget || a_id >= PhoneMouse::Targets::kEnter || !m_mini->PointAt(a_id, a_click, Clock())) return false;
			m_lastKeyAt = m_host.Millis();
			return true;
		case View::kSettings: {
			const int n = int(Nfo().options.size());
			if (a_id >= kTargetOption && a_id < kTargetOption + n) {
				m_optSel = a_id - kTargetOption, m_optPast = false;
				return true;
			}
			if (a_id < kTargetValue || a_id >= kTargetValue + n * 10) return false;
			m_optSel = (a_id - kTargetValue) / 10, m_optPast = false;
			if (!a_click) return true;
			const int v = (a_id - kTargetValue) % 10;
			if (m_optSel == 0) m_set.effects = v == 1;
			else if (m_optSel == 1) m_set.language = v;
			else m_set.scanStyle = v;
			SaveSettings();
			m_host.Sound("move");
			return false;
		}
		default: return false;
		}
	}

	int App::Click(float a_x, float a_y)
	{
		using PM = PhoneMouse::Targets;
		const int at = Targets().At(a_x, a_y);
		if (at == PM::kBack) return m_host.PressBack(), 1;
		if (at == PM::kLeft || at == PM::kRight) return Key(at == PM::kLeft ? Hack::kLeft : Hack::kRight), 1;
		if (at == PM::kEnter || PointAt(at, true)) return Key(Hack::kEnter), 1;
		Redraw();
		return 1;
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
		case kKeyEvent: return ev.click ? Click(ev.x, ev.y) : Key(ev.key);
		case kPointer:
			m_mouseX = ev.x, m_mouseY = ev.y;
			Point();
			return 0;
		case kMouse:
			if (m_mouse != (ev.value != 0)) {
				m_mouse = ev.value != 0;
				if (m_shown) Redraw();
			}
			return 0;
		case kLanguage:
			if (m_shown) Redraw();
			return 0;
		case kLink:
			if (t.rfind("fx:", 0) == 0) m_set.effects = t == "fx:1";
			else if (t.rfind("lang:", 0) == 0) m_set.language = std::clamp(std::atoi(t.c_str() + 5), 0, 2);
			else if (t.rfind("scan:", 0) == 0) m_set.scanStyle = std::clamp(std::atoi(t.c_str() + 5), 0, 3);
			else if (t == "settings-back") {
				Scan();
				return 0;
			}
			SaveSettings();
			if (m_view == View::kSettings) Redraw();
			return 0;
		case kDialog:
			if (t == "disconnect" && ev.value == 0 && m_view == View::kPlay && m_mini) Finish(true);
			return 0;
		case kTimer:
			if (t == "fx" && m_shown) Tick();
			return 0;
		default: return 0;
		}
	}

	// ---- drawing ----

	void App::Show()
	{
		m_hover = PhoneMouse::Targets::kNone;
		if (!m_canvasPage) {
			m_host.SetPage("{ \"id\": \"hack\", \"canvas\": \"mem:screen\", \"blocks\": [] }");
			m_canvasPage = true;
		}
		Ticks();
		Redraw();
	}

	void App::Redraw()
	{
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
			s.rows.push_back({ T("KOSTEN", "COST"), !m_set.digipicks ? T("Keine", "None") : T("1 Digipick / Versuch", "1 digipick / try") });
			s.rows.push_back({ "DIGIPICKS", m_picks < 0 ? T("unbekannt", "unknown") : std::to_string(m_picks) });
			mini->Start(m_target.level, true, 1);
			s.rows.push_back({ T("ZEIT", "TIME"), m_set.timeLimit ? std::to_string(mini->TimeMs() / 1000) + " s" : T("ohne Limit", "no limit") });
			s.buttonOff = (m_set.digipicks && m_picks == 0) || !PickAllowed();
			if (!PickAllowed()) {
				const std::string r = std::to_string(m_target.level);
				s.warn = T("Sicherheit Rang ", "Security rank ") + r + T(" nötig.\nManuelle Überbrückung notwendig.", " needed.\nManual override required.");
				s.warnIcon = true;
			} else if (s.buttonOff) s.warn = T("Keine Digipicks im Inventar. Manuell geht es ohne.", "No digipicks in your inventory. The manual way needs none.");
			s.button = T("HACK STARTEN", "START HACK");
			s.button2 = T("MANUELL", "MANUAL");
			s.selected = m_button;
			s.prompts = { { "←→", T("Auswahl", "Choose") }, { "Enter", m_button == 2 ? T("Optionen", "Options") : T("Starten", "Start") },
				{ BackKey(), T("Zurück", "Back") } };
			s.lockAge = int(m_host.Millis() - m_lockAt);
			if (s.lockAge < kLockOnMs) s.panelRight = T("ZIEL ERFASST", "TARGET ACQUIRED");
			s.live = T("LIVE-SCAN AKTIV", "LIVE SCAN ON");
			s.kind = m_target.kind;
			for (int i = 0; i < 3; ++i) s.size[i] = m_target.sizeM[i];
			s.round = m_target.kind == Kind::kDoor && RoundDoor(m_target.model, m_target.sizeM);
			s.modelTitle = T("MODELL · LIVE", "MODEL · LIVE");
			if (s.size[0] > 0) {
				char dims[96];
				std::snprintf(dims, sizeof(dims), de ? "B %.1f · H %.1f · T %.1f M" : "W %.1f · H %.1f · D %.1f M", double(s.size[0]), double(s.size[1]),
					double(s.size[2]));
				s.sizeText = dims;
				if (de) std::replace(s.sizeText.begin(), s.sizeText.end(), '.', ',');
			} else s.sizeText = T("MASSE UNBEKANNT", "SIZE UNKNOWN");
			s.prompts = Named(s.prompts);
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
				s.text = T("Schau aus der Nähe auf eine verschlossene Tür, ein Terminal oder einen Container.",
					"Look closely at a locked door, terminal or container.");
				s.scanLabel = T("SCANNE BLICKFELD", "SCANNING VIEW");
				s.lines = { T("Reichweite bis 2,5 m", "Range up to 2.5 m") };
				if (m_picks >= 0) s.lines.push_back("Digipicks " + std::to_string(m_picks));
				s.panelRight = T("SUCHE SCHLOSS", "LOOKING FOR A LOCK");
				s.modelTitle = T("MODELL · SUCHE", "MODEL · SEARCH");
				s.patterns = { T("MUSTER: TÜR", "PATTERN: DOOR"), T("MUSTER: CONTAINER", "PATTERN: CONTAINER"), T("MUSTER: TERMINAL", "PATTERN: TERMINAL") };
				s.openAge = int(m_host.Millis() - m_screenStart);
				s.lostAge = int(m_host.Millis() - m_lostAt);
				s.lostKind = m_lost.kind;
				for (int i = 0; i < 3; ++i) s.lostSize[i] = m_lost.sizeM[i];
				s.lostRound = m_lost.kind == Kind::kDoor && RoundDoor(m_lost.model, m_lost.sizeM);
				s.lostTitle = T("ZIEL VERLOREN", "TARGET LOST");
				s.lostLabel = T("VERBINDUNG ABGEBROCHEN", "LINK DROPPED");
				s.lostSignal = T("SIGNAL VERLOREN", "SIGNAL LOST");
				s.scanStyle = m_hasAmb ? m_set.scanStyle : 0;
				s.amb = m_amb;
				s.excite = m_excite;
				s.invalid = T("UNGÜLTIGES ZIEL", "INVALID TARGET");
				s.ambHist = m_ambHist;
				s.ambRows = m_ambRows;
				s.bandNames = German() ? std::vector<std::string>{ "TÜR", "CONTAINER", "TERMINAL", "MÖBEL", "STRUKTUR", "PERSON", "MECHANIK", "SIGNAL ZU SCHWACH" } :
				                         std::vector<std::string>{ "DOOR", "CONTAINER", "TERMINAL", "FURNITURE", "STRUCTURE", "PERSON", "MECHANISM", "SIGNAL TOO WEAK" };
				s.noLock = T("KEIN SCHLOSS", "NO LOCK");
				s.noEcho = T("KEIN ECHO", "NO ECHO");
				if (s.scanStyle > 0) {
					static const char* kTitles[2][4] = { { "", "MODELL · FREQUENZ", "MODELL · WASSERFALL", "MODELL · RINGSPEKTRUM" },
						{ "", "MODEL · SPECTRUM", "MODEL · WATERFALL", "MODEL · RING SPECTRUM" } };
					s.modelTitle = kTitles[German() ? 0 : 1][s.scanStyle];
				}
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
			}
			s.prompts = { { "Enter", T("Optionen", "Options") }, { BackKey(), T("Zurück", "Back") } };
			s.gear = s.gearSel = true;
			s.lockAge = int(m_host.Millis() - m_lockAt);
			s.live = T("LIVE-SCAN AKTIV", "LIVE SCAN ON");
			s.prompts = Named(s.prompts);
			draw = [s, w, h]() { return DrawMessage(s, w, h); };
			break;
		}
		case View::kOutro:
		case View::kPlay: {
			if (!m_mini) return;
			PlayScene s;
			s.head = head;
			s.fx = fx;
			// the manual way's alarm: shown in the game, between its strip and its panel
			if (m_manual) m_mini->SetAlarm({ m_alarmRaised ? 1.0f : AlarmNow(), m_view == View::kPlay && !m_won ? AlarmFill(m_target.level) : 0, m_alarmRaised, de });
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
			s.prompts = Named(s.prompts);
			draw = [s, w, h]() { return DrawPlay(s, w, h); };
			break;
		}
		case View::kSettings: {
			NfoScene s = Nfo();
			s.head = head;
			s.head.target = "Override \xC2\xB7 " + T("Optionen", "Options");
			s.head.chip.clear();
			s.fx = fx;
			const std::string updown = "↑↓", leftright = "←→";
			if (m_optSel >= 0) s.prompts = { { updown, T("Wählen", "Choose") }, { leftright, T("Ändern", "Change") }, { BackKey(), T("Zurück", "Back") } };
			else s.prompts = { { updown, T("Blättern", "Scroll") }, { BackKey(), T("Zurück", "Back") } };
			s.prompts = Named(s.prompts);
			draw = [s, w, h]() { return DrawNfo(s, w, h); };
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
			if (s.won) s.title = KindName(m_target.kind) + T(" entsperrt", " unlocked");
			else if (m_won) s.title = T("Schloss nicht geöffnet", "Lock not opened");
			else s.title = T("Hack fehlgeschlagen", "Hack failed");
			if (m_won && !m_unlocked) s.sub = Shorten(m_unlockWhy, 60);
			else if (!m_mini->Summary(de).empty()) s.sub = m_mini->Summary(de);
			else {
				const int left = m_mini->TimeMs() > 0 ? m_mini->TimeLeftMs() : 1;
				s.sub = std::to_string(s.buffer.size()) + T(" von ", " of ") + std::to_string(s.bufferMax) + T(" Pufferplätzen", " buffer slots") +
				        (left == 0 ? T(" · Zeit abgelaufen", " · time is up") : std::string());
			}
			if (m_alarmRaised)
				s.sub = m_alarmPeople > 0 ? T("Alarm ausgelöst · ", "Alarm raised · ") + std::to_string(m_alarmPeople) + T(" Personen in der Nähe alarmiert", " people nearby alerted") :
				                            T("Alarm ausgelöst · niemand in der Nähe", "Alarm raised · nobody nearby");
			s.sub = Upper(s.sub);
			s.prompts = { { "Enter", T("Beenden", "Finish") } };
			s.prompts = Named(s.prompts);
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
				std::lock_guard lk(m_drawLock);
				m_targets = img.targets;
			}
		});
	}
}
