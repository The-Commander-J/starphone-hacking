// StarPhone Override: the SFSE plugin. Gets the StarPhone Pro Max API (include/StarPhoneAPI.h), registers the app and
// connects the phone and the game (src/game.*) to the hacking core (src/core/app.h).
//
// Threads: the phone calls OnEvent on the game thread, so the game is only touched there. Pictures are drawn on one
// worker thread; the app itself only runs under g_lock.

#include "RE/Starfield.h"
#include "SFSE/SFSE.h"

#include "StarPhoneAPI.h"
#include "core/app.h"
#include "core/util.h"
#include "win/phonemouse.h"
#include "game.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <thread>

namespace
{
	constexpr const char* kPhoneIni = "Data\\SFSE\\Plugins\\PhoneTest.ini";

	const StarPhoneAPI* g_api = nullptr;
	int32_t             g_app = -1;
	std::mutex          g_lock;  // the app's state

	bool Has(std::size_t a_offset) { return g_api && g_api->size >= a_offset + sizeof(void*); }
#define HAS(fn) Has(offsetof(StarPhoneAPI, fn))

	// one worker thread for drawing
	class Worker
	{
	public:
		void Post(Hack::Job a_job)
		{
			{
				std::lock_guard lk(m_lock);
				m_jobs.push_back(std::move(a_job));
				if (!m_started) {
					m_started = true;
					std::thread([this]() { Run(); }).detach();
				}
			}
			m_cv.notify_one();
		}

	private:
		void Run()
		{
			while (true) {
				Hack::Job job;
				{
					std::unique_lock lk(m_lock);
					m_cv.wait(lk, [this]() { return !m_jobs.empty(); });
					job = std::move(m_jobs.front());
					m_jobs.pop_front();
				}
				try {
					auto then = job();
					if (then) {
						std::lock_guard lk(g_lock);
						then();
					}
				} catch (const std::exception& e) {
					REX::ERROR("job failed: {}", e.what());
				} catch (...) {
					REX::ERROR("job failed");
				}
			}
		}

		std::mutex              m_lock;
		std::condition_variable m_cv;
		std::deque<Hack::Job>   m_jobs;
		bool                    m_started = false;
	};

	class PhoneHost : public Hack::Host
	{
	public:
		void SetPage(const std::string& a_json) override
		{
			if (g_api->SetPage(g_app, a_json.c_str()) != 0) REX::WARN("the phone refused a page (see PhoneTest.log)");
		}

		void SetImage(const std::string& a_name, const Hack::Image* a_image) override
		{
			if (a_image && !a_image->Empty()) g_api->SetImage(g_app, a_name.c_str(), a_image->rgba.data(), a_image->w, a_image->h);
			else g_api->SetImage(g_app, a_name.c_str(), nullptr, 0, 0);
		}

		bool StoreGet(int a_scope, const std::string& a_key, std::string& a_value) override
		{
			char    buf[1024];
			int32_t n = g_api->StoreGet(g_app, a_scope, a_key.c_str(), buf, sizeof(buf));
			if (n < 0) return false;
			a_value.assign(buf);
			return true;
		}

		bool StoreSet(int a_scope, const std::string& a_key, const std::string* a_value) override
		{
			return g_api->StoreSet(g_app, a_scope, a_key.c_str(), a_value ? a_value->c_str() : nullptr) == 0;
		}

		void SetTimer(const std::string& a_tag, uint32_t a_ms, bool a_repeat) override { g_api->SetTimer(g_app, a_tag.c_str(), a_ms, a_repeat ? 1 : 0); }

		void Dialog(const std::string& a_tag, const std::string& a_title, const std::string& a_text, const std::string& a_b0, const std::string& a_b1) override
		{
			g_api->OpenDialog(g_app, a_tag.c_str(), a_title.c_str(), a_text.c_str(), a_b0.empty() ? nullptr : a_b0.c_str(),
				a_b1.empty() ? nullptr : a_b1.c_str());
		}

		void Sound(const std::string& a_name) override { g_api->Sound(g_app, a_name.c_str()); }
		void Vibrate(float a_strength, float a_seconds) override { g_api->Vibrate(g_app, a_strength, a_seconds); }

		void PressBack() override { PhoneMouse::Back(); }

		bool PreferGerman() override
		{
			if (HAS(LanguageCode)) {
				const char* code = g_api->LanguageCode();
				if (code && std::string_view(code) == "de") return true;
				if (code && *code) return false;
			}
			return false;
		}

		int64_t Millis() override
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		void Post(Hack::Job a_job) override { m_worker.Post(std::move(a_job)); }
		void Log(const std::string& a_text) override { REX::INFO("{}", a_text); }

		bool Fetch(const std::string& a_key, const std::string& a_tag) override
		{
			return HAS(Fetch) && g_api->Fetch(g_app, a_key.c_str(), a_tag.c_str()) == 0;
		}

		int Action(const std::string& a_action, const std::string& a_args, const std::string& a_tag) override
		{
			if (!HAS(Action)) return -1;
			return g_api->Action(g_app, a_action.c_str(), a_args.c_str(), a_tag.c_str());
		}

		// The canvas page fills the phone's screen under the status bar. Its size follows PhoneTest.ini the way the
		// phone works it out (as in StarPhone Notes / Squad Link).
		void CanvasSize(int& a_w, int& a_h) override
		{
			const auto now = std::chrono::steady_clock::now();
			if (m_sizeW > 0 && now < m_sizeUntil) {
				a_w = m_sizeW, a_h = m_sizeH;
				return;
			}
			int   rotate = 0;
			float aspect = 1.0f, inset[4] = { 0, 0, 0, 0 };  // left, top, right, bottom
			if (const auto ini = Hack::ReadFile(std::filesystem::path(kPhoneIni), 1u << 20)) {
				static constexpr const char* kInsets[4] = { "screen_inset_left=", "screen_inset_top=", "screen_inset_right=", "screen_inset_bottom=" };
				for (auto line : Hack::Split(*ini, '\n')) {
					line = Hack::Trim(line);
					if (line.rfind("screen_rotate=", 0) == 0) rotate = std::atoi(line.c_str() + 14);
					else if (line.rfind("screen_aspect=", 0) == 0) aspect = float(std::atof(line.c_str() + 14));
					for (int k = 0; k < 4; ++k) {
						const std::size_t n = std::strlen(kInsets[k]);
						if (line.rfind(kInsets[k], 0) == 0) inset[k] = std::clamp(float(std::atof(line.c_str() + n)), 0.0f, 0.45f);
					}
				}
			}
			aspect = std::clamp(aspect, 0.2f, 5.0f);
			rotate = ((rotate % 360) + 360) % 360 / 90 * 90;
			const bool sideways = rotate == 90 || rotate == 270;
			const int  cw = sideways ? 1332 : 756;
			const int  ch = std::max(16, int(std::lround(float(cw) * aspect)));
			const int  ix = std::clamp(int(float(cw) * inset[0]), 0, cw - 16), iy = std::clamp(int(float(ch) * inset[1]), 0, ch - 16);
			const int  iw = std::max(16, cw - ix - int(float(cw) * inset[2])), ih = std::max(16, ch - iy - int(float(ch) * inset[3]));
			const float H = float(ih);
			const int   statusBottom = int(H * 0.018f) + int(std::max(14.0f, H * 0.04f) * 1.45f) + 1;
			a_w = iw;
			a_h = std::max(16, ih - statusBottom);
			if (a_w != m_sizeW || a_h != m_sizeH) REX::INFO("canvas {} x {} (rotate {}, aspect {:.3f})", a_w, a_h, rotate, aspect);
			m_sizeW = a_w, m_sizeH = a_h;
			m_sizeUntil = now + std::chrono::seconds(2);
		}

	private:
		Worker                                m_worker;
		int                                   m_sizeW = 0, m_sizeH = 0;
		std::chrono::steady_clock::time_point m_sizeUntil{};
	};

	PhoneHost*               g_host = nullptr;
	GameSide::StarfieldGame* g_game = nullptr;
	Hack::App*               g_hack = nullptr;

	// whether the prompts name the mouse buttons or the keys (g_lock held)
	void TellMouse()
	{
		static bool told = false;
		const bool  mouse = PhoneMouse::Prompts();
		if (mouse == told) return;
		told = mouse;
		Hack::Event ev;
		ev.type = Hack::kMouse;
		ev.value = mouse ? 1 : 0;
		g_hack->OnEvent(ev);
	}

	int32_t OnEvent(void*, const StarPhoneEvent* a_ev)
	{
		if (!a_ev || !g_hack) return 0;
		Hack::Event ev;
		ev.type = int(a_ev->type);
		ev.target = a_ev->target ? a_ev->target : "";
		ev.key = a_ev->key;
		ev.value = a_ev->value;
		if (a_ev->size >= offsetof(StarPhoneEvent, text) + sizeof(const char*) && a_ev->text) ev.text = a_ev->text;
		if (ev.type == Hack::kPhone && ev.value == 1) PhoneMouse::PhoneOut();
		else if (ev.type == Hack::kOpen) PhoneMouse::Opened(kPhoneIni);
		else if (ev.type == Hack::kClose) PhoneMouse::Closed();
		else if (ev.type == Hack::kKeyEvent) {
			const auto cause = PhoneMouse::KeyCause(ev.key == Hack::kEnter, ev.x, ev.y);
			ev.mouse = cause != PhoneMouse::Cause::kKeys;
			ev.click = cause == PhoneMouse::Cause::kClick;
		}
		std::lock_guard lk(g_lock);
		TellMouse();
		return g_hack->OnEvent(ev);
	}

	// once a frame, on the game thread: where the phone's cursor is on the page
	void OnFrame()
	{
		PhoneMouse::Frame();
		if (!g_api->IsShown(g_app)) return;
		Hack::Event ev;
		ev.type = Hack::kPointer;
		const bool      moved = PhoneMouse::Moved(ev.x, ev.y);
		std::lock_guard lk(g_lock);
		TellMouse();
		if (moved) g_hack->OnEvent(ev);
	}

	// a load ends a running hack: its world is gone
	class SaveLoadSink : public RE::BSTEventSink<RE::SaveLoadEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::SaveLoadEvent& a_event, RE::BSTEventSource<RE::SaveLoadEvent>*) override
		{
			using Op = RE::SaveLoadEvent::OpType;
			using St = RE::SaveLoadEvent::Status;
			const auto op = a_event.opType;
			const bool load = op == Op::kLoadMostRecent || op == Op::kQuickload || op == Op::kLoad || op == Op::kLoadNamedFile;
			if (load && a_event.status == St::kBegin) {
				std::lock_guard lk(g_lock);
				if (g_hack) g_hack->OnGameLoad();
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	SaveLoadSink g_saveLoadSink;

	void OnMessage(SFSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) return;
		if (a_msg->type == SFSE::MessagingInterface::kPostDataLoad) {
			if (auto* src = RE::SaveLoadEvent::GetEventSource()) {
				src->RegisterSink(&g_saveLoadSink);
				REX::INFO("saveload: listening");
			}
			return;
		}
		if (a_msg->type != SFSE::MessagingInterface::kPostLoad) return;
		const auto phone = REX::W32::GetModuleHandleW(L"PhoneTest.dll");
		const auto get = phone ? reinterpret_cast<StarPhone_GetAPI_t>(REX::W32::GetProcAddress(phone, "StarPhone_GetAPI")) : nullptr;
		g_api = get ? get(STARPHONE_API_VERSION) : nullptr;
		if (!g_api || !HAS(Action)) {
			REX::WARN("StarPhone Pro Max not found (or too old): no hacking app");
			g_api = nullptr;
			return;
		}

		StarPhoneAppDesc d{};
		d.size = sizeof(d);
		d.id = Hack::kAppId;
		d.name_zh = "Override";
		d.name_en = "Override";
		d.icon = 0xE785;  // Unlock (Segoe Fluent Icons)
		d.drain = 0.12f;
		d.dir = nullptr;
		d.on_event = OnEvent;
		d.flags = STARPHONE_APP_HAS_SETTINGS;
		g_app = g_api->RegisterApp(&d);
		if (g_app < 0) {
			REX::ERROR("the phone did not add the app (too many apps?)");
			return;
		}
		REX::INFO("registered with the phone as app {}", g_app);

		g_host = new PhoneHost();  // lives as long as the game
		g_game = new GameSide::StarfieldGame();
		PhoneMouse::Install([](const std::string& a) { REX::INFO("{}", a); });
		if (const auto* tasks = SFSE::GetTaskInterface()) tasks->AddPermanentTask(OnFrame);
		std::lock_guard lk(g_lock);
		g_hack = new Hack::App(*g_host, *g_game);
		g_hack->Start();
	}
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	SFSE::Init(a_sfse);
	if (const auto* msg = SFSE::GetMessagingInterface(); !msg || !msg->RegisterListener(OnMessage)) {
		REX::ERROR("could not register for SFSE messages");
	}
	return true;
}
