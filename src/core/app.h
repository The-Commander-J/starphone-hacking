// The hacking app: finds the locked object the player looks at, starts the mini game for its kind, and opens the
// lock when the game is won. It talks to the phone only through Host and to the game only through Game, so the tests
// can drive it without either.
//
// Threads: every App function runs under the caller's lock (the plugin holds one mutex for events). Pictures are
// drawn on the worker (Host::Post); the newest picture wins.
#pragma once

#include "core/draw.h"
#include "core/minigame.h"
#include "core/target.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Hack
{
	inline constexpr const char* kAppId = "commanderj.hacking";
	inline constexpr const char* kVersion = "0.9.0";
	inline constexpr int         kAmbRowMs = 90;    // the scanner's waterfall: a row every ... ms
	inline constexpr int         kScanMs = 400;     // the running search, every ... ms
	inline constexpr int         kLockOnMs = 800;   // the lock-on animation
	inline constexpr int         kTargetBuildMs = 1800;  // the target view builds up after the lock-on

	// the phone's event numbers (StarPhoneAPI.h)
	enum EventType { kOpen = 1, kClose = 2, kLink = 3, kKeyEvent = 4, kLanguage = 5, kPhone = 6, kText = 7, kDialog = 8, kTimer = 9, kFetch = 10, kAction = 11,
		kPointer = 100,  // ours: the mouse cursor is at x, y of the canvas
		kMouse = 101 };  // ours: value 1 the mouse was used last, 0 the keys: the prompts name what is in use
	enum Scope { kGlobal = 0, kCharacter = 1 };

	struct Event
	{
		int         type = 0;
		std::string target;
		int         key = 0;
		int         value = 0;
		std::string text;
		bool        mouse = false;  // kKeyEvent: from the mouse
		bool        click = false;  // kKeyEvent, Enter: the left mouse button at x, y
		float       x = 0, y = 0;
	};

	using Job = std::function<std::function<void()>()>;

	class Host
	{
	public:
		virtual ~Host() = default;
		virtual void    SetPage(const std::string& a_json) = 0;
		virtual void    SetImage(const std::string& a_name, const Image* a_image) = 0;  // any thread
		virtual bool    StoreGet(int a_scope, const std::string& a_key, std::string& a_value) = 0;
		virtual bool    StoreSet(int a_scope, const std::string& a_key, const std::string* a_value) = 0;
		virtual void    SetTimer(const std::string& a_tag, uint32_t a_ms, bool a_repeat) = 0;  // 0 ms stops it
		virtual void    Dialog(const std::string& a_tag, const std::string& a_title, const std::string& a_text, const std::string& a_button0,
			   const std::string& a_button1) = 0;
		virtual void    Sound(const std::string& a_name) = 0;
		virtual void    Vibrate(float a_strength, float a_seconds) = 0;
		virtual void PressBack() {}  // as if the right mouse button was pressed: the phone sends Back (or leaves the app)
		virtual bool    PreferGerman() = 0;
		virtual int64_t Millis() = 0;  // a steady clock in milliseconds
		virtual void    Post(Job a_job) = 0;
		virtual void    Log(const std::string& a_text) = 0;
		virtual void    CanvasSize(int& a_w, int& a_h) = 0;
		virtual bool    Fetch(const std::string& a_key, const std::string& a_tag) = 0;
		// 0 started, -1 unknown, -2 not allowed
		virtual int     Action(const std::string& a_action, const std::string& a_args, const std::string& a_tag) = 0;
	};

	struct Settings
	{
		bool effects = true;    // scanlines and glitches (redraws the picture several times a second)
		int  scanStyle = 1;     // the model box while searching: 0 ghost models, 1 spectrum, 2 waterfall, 3 ring spectrum
		bool timeLimit = true;  // always on (no longer an option)
		bool digipicks = true;  // a try costs a digipick (kept with the bonus); always on
		int  language = 0;      // 0 automatic, 1 German, 2 English
	};

	class App
	{
	public:
		App(Host& a_host, Hack::Game& a_game);
		~App();

		void Start();
		int  OnEvent(const Event& a_ev);  // the return value of key events: 1 = used
		void OnGameLoad();

		// for the tests
		enum class View { kTarget, kNoTarget, kBlocked, kPlay, kResult, kSettings, kOutro };
		View              CurrentView() const { return m_view; }
		const Target&     CurrentTarget() const { return m_target; }
		MiniGame*         Mini() const { return m_mini.get(); }
		const Settings&   Options() const { return m_set; }
		bool              Unlocked() const { return m_unlocked; }
		bool              ManualRound() const { return m_manual; }
		int               Digipicks() const { return m_picks; }
		void              Redraw();
		PhoneMouse::Targets Targets() const;  // of the picture drawn last

	private:
		bool        German() const;
		std::string T(const char* a_de, const char* a_en) const { return German() ? a_de : a_en; }
		std::string LevelName(int a_level) const;
		Rgb         LevelColor(int a_level) const;
		std::string KindName(Kind a_kind) const;
		std::string BackKey() const { return T("Rücktaste", "Backspace"); }
		int         Clock() const;  // ms since the current screen came up
		HeadInfo    Head() const;

		void Scan();    // a fresh search (opening the app, after a result)
		void Rescan();  // the running search while the app is open: follows what the player looks at
		void StartGame(const std::string& a_id = "");
		void Finish(bool a_userStop = false);
		void TakeDigipick();
		void Show();
		void ShowSettings();
		NfoScene Nfo() const;
		int  OptionsKey(int a_key);
		void Ticks();
		void Tick();
		int  Key(int a_key);
		int  Click(float a_x, float a_y);
		void Point();                          // chooses what is under the mouse cursor
		bool PointAt(int a_id, bool a_click);  // true: chosen, a click goes on with Enter
		Prompts Named(Prompts a_prompts) const;
		void LoadSettings();
		void SaveSettings();
		void FetchPicks();

		Host&                     m_host;
		Hack::Game&               m_gameIf;
		Settings                  m_set;
		View                      m_view = View::kNoTarget;
		Target                    m_target;
		std::unique_ptr<MiniGame> m_mini;
		bool                      m_shown = false;
		bool                      m_canvasPage = false;
		int64_t                   m_screenStart = 0;
		int64_t                   m_lastTick = 0;
		int                       m_lastSecond = -1;
		int                       m_tickMs = 0;
		bool                      m_intro = false;
		int                       m_picks = -1;  // digipicks carried, -1 not known
		int                       m_rank = -1;   // the player's Security rank, -1 not known
		bool                      PickAllowed() const { return SkillAllows(m_target.level, m_rank); }
		int                       m_button = 0;  // the target view's buttons: 0 start (digipick), 1 manual
		bool                      m_won = false, m_unlocked = false, m_keptPick = false, m_tookPick = false;
		std::string               m_unlockWhy;
		int                       m_sessionMs = 0;
		int64_t                   m_lastScan = 0;
		Ambient                   m_amb, m_ambWant;  // the scanner's echo: shown (gliding) and the newest reading
		std::vector<Ambient>      m_ambHist;         // the waterfall's rows, oldest first
		int64_t                   m_ambRowAt = 0;
		int                       m_ambRows = 0;
		float                     m_excite = 0;      // 0 nothing aimed at .. 1 an object in the line of sight     // rows made so far (each keeps its own noise)
		bool                      m_hasAmb = false;
		void                      StepAmbient(int64_t a_now, int a_dt);
		Target                    m_lost;                // the target that was just lost (its model breaks up)
		int64_t                   m_lostAt = -100000;
		int64_t                   m_lockAt = -100000;  // when the current target was found (the lock-on animation)
		int                       m_misses = 0;
		int64_t                   m_lastKeyAt = -100000;  // the last key in a game (short animations after it)
		bool                      m_manual = false;  // the manual way (data stream): costs no digipick
		int                       m_playLevel = 0;
		struct AlarmState
		{
			float   level = 0;  // 0..1 when it was set
			int64_t at = 0;
		};
		AlarmState                m_alarm;  // the manual way's alarm, for every lock (it drains over time)
		bool                      m_alarmRaised = false;
		int                       m_alarmPeople = 0;
		float                     AlarmNow() const;
		int                       m_optSel = -1;     // the options page: the chosen option, -1 while reading
		bool                      m_optPast = false; // the options page: read on past the options
		float                     m_optScroll = 0;   // the options page: how far it is scrolled (design units)   // the level the running game plays at (the manual way: harder than the lock)

		bool                      m_mouse = false;    // the prompts name the mouse buttons
		float                     m_mouseX = -1, m_mouseY = -1;
		int                       m_hover = PhoneMouse::Targets::kNone;

		mutable std::mutex        m_drawLock;
		PhoneMouse::Targets       m_targets;  // of the picture shown (m_drawLock)
		std::function<Image()>    m_nextDraw;
		bool                      m_drawQueued = false;
	};
}
