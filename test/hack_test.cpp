// Tests for the hacking core: the code grid's rules and the app driven through a fake phone and a fake game.
//
//   HackTest <scratch folder> [font file]
//
// Pictures of every view are written to the scratch folder (hack_*.png). Exit code 0 = all passed.

#include "core/app.h"
#include "core/codegrid.h"
#include "core/datastream.h"
#include "core/memdump.h"
#include "core/pipes.h"

#include <bit>
#include "core/util.h"
#include "core/wire.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if __has_include(<stb_image_write.h>)
#	include <stb_image_write.h>
#else
#	include <stb/stb_image_write.h>
#endif

#include <cstdio>
#include <filesystem>
#include <map>
#include <random>
#include <string>

using namespace Hack;

namespace
{
	int g_failed = 0, g_checks = 0;

#define CHECK(cond)                                                       \
	do {                                                                  \
		++g_checks;                                                       \
		if (!(cond)) {                                                    \
			++g_failed;                                                   \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                                 \
	} while (0)

	std::filesystem::path g_scratch;

	void Save(const Image& im, const std::string& name)
	{
		if (im.Empty()) return;
		const auto p = Utf8(g_scratch / ("hack_" + name + ".png"));
		stbi_write_png(p.c_str(), im.w, im.h, 4, im.rgba.data(), im.w * 4);
	}

	struct FakeHost : Host
	{
		std::string                        page, dialogTag, lastSound, lastAction, lastArgs, fetched;
		std::map<std::string, std::string> store[2];
		std::map<std::string, uint32_t>    timers;
		int64_t                            now = 100000;
		int                                w = 636, h = 566;
		Image                              screen;
		int                                images = 0;
		bool                               german = true;

		void SetPage(const std::string& a_json) override { page = a_json; }
		void SetImage(const std::string& a_name, const Image* a_image) override
		{
			if (a_name == "screen" && a_image) screen = *a_image, ++images;
		}
		bool StoreGet(int s, const std::string& k, std::string& v) override
		{
			const auto it = store[s].find(k);
			if (it == store[s].end()) return false;
			v = it->second;
			return true;
		}
		bool StoreSet(int s, const std::string& k, const std::string* v) override
		{
			if (v) store[s][k] = *v;
			else store[s].erase(k);
			return true;
		}
		void SetTimer(const std::string& t, uint32_t ms, bool) override { timers[t] = ms; }
		void Dialog(const std::string& t, const std::string&, const std::string&, const std::string&, const std::string&) override { dialogTag = t; }
		void Sound(const std::string& n) override { lastSound = n; }
		int  vibrations = 0;
		void Vibrate(float, float) override { ++vibrations; }
		bool PreferGerman() override { return german; }
		int64_t Millis() override { return now; }
		void Post(Job j) override
		{
			if (auto then = j()) then();
		}
		void Log(const std::string& t) override { std::printf("  log: %s\n", t.c_str()); }
		void CanvasSize(int& a_w, int& a_h) override { a_w = w, a_h = h; }
		bool Fetch(const std::string& k, const std::string&) override
		{
			fetched = k;
			return true;
		}
		int Action(const std::string& a, const std::string& args, const std::string&) override
		{
			lastAction = a, lastArgs = args;
			return 0;
		}
	};

	struct FakeGame : Game
	{
		Target   target;
		bool     locked = true;
		uint32_t unlockedId = 0;
		int      picks = 3, taken = 0;
		int      Digipicks() override { return picks; }
		int      rank = -1;
		int      SecurityRank() override { return rank; }
		int      alarms = 0;
		uint32_t alarmedId = 0;
		int      RaiseAlarm(uint32_t id) override
		{
			++alarms, alarmedId = id;
			return 2;
		}
		Ambient  amb;
		bool     hasAmb = false;
		bool     GetAmbient(Ambient& a) override
		{
			if (!hasAmb) return false;
			a = amb;
			return true;
		}
		bool     TakeDigipick(std::string& why) override
		{
			if (picks <= 0) {
				why = "none";
				return false;
			}
			--picks, ++taken;
			return true;
		}
		bool FindTarget(Target& t) override
		{
			t = target;
			return target.found;
		}
		bool Unlock(uint32_t id, std::string& why) override
		{
			if (id != target.formId) {
				why = "gone";
				return false;
			}
			locked = false;
			unlockedId = id;
			return true;
		}
	};

	// moves the cursor to a cell and takes it
	bool PickCell(CodeGrid& g, CodeGrid::Cell cell)
	{
		for (int i = 0; i < g.Size() && (g.Cursor().r != cell.r || g.Cursor().c != cell.c); ++i) g.Move(1);
		if (g.Cursor().r != cell.r || g.Cursor().c != cell.c) return false;
		return g.Pick();
	}

	void TestGrid()
	{
		std::printf("grid\n");
		for (int level = 0; level <= 3; ++level) {
			for (uint64_t seed = 1; seed <= 300; ++seed) {
				CodeGrid g;
				g.Generate(CodeGridFor(level, true), seed * 7919 + uint64_t(level));
				CHECK(int(g.SolutionPath().size()) == g.BufferMax());
				CHECK(g.Goals().size() >= 2);
				CHECK(g.RowMode() && g.Line() == 0);
				// no runs like 1E 1E 1E: no code twice in a row, in the sequences and along the way
				for (const auto& goal : g.Goals())
					for (std::size_t i = 1; i < goal.codes.size(); ++i) CHECK(goal.codes[i] != goal.codes[i - 1]);
				const auto path = g.SolutionPath();
				for (std::size_t i = 1; i < path.size(); ++i) CHECK(g.At(path[i].r, path[i].c) != g.At(path[i - 1].r, path[i - 1].c));
				// harder levels: longer sequences
				CHECK(int(g.Goals()[1].codes.size()) >= 3 + (level >= 2 ? 1 : 0));
				bool ok = true;
				for (const auto& cell : g.SolutionPath()) {
					if (g.Over()) break;
					ok = ok && PickCell(g, cell);
				}
				CHECK(ok);
				CHECK(g.Won());
				CHECK(g.Goals()[1].state == CodeGrid::GoalState::kDone);
				CHECK(g.Over());
			}
		}
		// the rules: row, then column of the picked cell, then its row ...
		CodeGrid g;
		g.Generate(CodeGridFor(1, true), 42);
		g.Move(1), g.Move(1);
		const auto c1 = g.Cursor();
		CHECK(c1.r == 0 && c1.c == 2);
		CHECK(g.Pick());
		CHECK(!g.RowMode() && g.Line() == 2);
		CHECK(g.Used(0, 2));
		CHECK(g.Cursor().r == 0 && g.Cursor().c == 2);  // the cursor stays on the picked cell
		CHECK(!g.Pick());                                // which cannot be taken twice
		g.Move(1);
		const auto c2 = g.Cursor();
		CHECK(c2.c == 2);
		CHECK(g.Pick());
		CHECK(g.RowMode() && g.Line() == c2.r);
		// time runs out: the game ends, open goals fail
		CodeGrid t;
		t.Generate(CodeGridFor(0, true), 5);
		t.Elapse(t.TimeMs() - 1);
		CHECK(!t.Over());
		t.Elapse(5);
		CHECK(t.Over() && !t.Won());
		CHECK(t.Goals()[0].state == CodeGrid::GoalState::kFailed);
		// lock levels as stored by the game (Creation Kit wiki: GetLockLevel / SetLockLevel)
		CHECK(LevelFromRaw(0) == kNovice && LevelFromRaw(1) == kNovice && LevelFromRaw(25) == kNovice);
		CHECK(LevelFromRaw(26) == kAdvanced && LevelFromRaw(50) == kAdvanced && LevelFromRaw(51) == kExpert && LevelFromRaw(75) == kExpert);
		CHECK(LevelFromRaw(76) == kMaster && LevelFromRaw(100) == kMaster && LevelFromRaw(101) == kBarred);
		CHECK(LevelFromRaw(255) == kRequiresKey && LevelFromRaw(-1) == kRequiresKey && LevelFromRaw(253) == kTerminalControlled);
		CHECK(LevelFromRaw(254) == kInaccessible && LevelFromRaw(252) == kChained);
		// no time limit
		CodeGrid n;
		n.Generate(CodeGridFor(3, false), 9);
		n.Elapse(10'000'000);
		CHECK(!n.Over());
		CHECK(n.Size() == 6);
	}

	void Key(App& app, int key) { app.OnEvent(Event{ kKeyEvent, "", key, 0, "" }); }
	void Tick(App& app, FakeHost& host, int ms)
	{
		for (int t = 0; t < ms; t += 80) {
			host.now += 80;
			app.OnEvent(Event{ kTimer, "fx", 0, 0, "" });
		}
	}

	// a won game first shows the way through, then the summary
	void Settle(App& app, FakeHost& host, const char* a_shot = nullptr)
	{
		CHECK(app.CurrentView() == App::View::kOutro);
		if (a_shot) {
			Tick(app, host, 160);
			Save(host.screen, std::string(a_shot) + "a");
			Tick(app, host, 560);
			Save(host.screen, std::string(a_shot) + "b");
		}
		for (int i = 0; i < 40 && app.CurrentView() == App::View::kOutro; ++i) Tick(app, host, 80);
	}

	// the scanner's echo: the three spectrum looks follow the surroundings
	void TestEcho()
	{
		std::printf("echo\n");
		FakeHost host;
		FakeGame game;
		App      app(host, game);
		app.Start();
		game.hasAmb = true;
		game.amb.strength[kBandDoor] = 0.55f, game.amb.bearing[kBandDoor] = -0.4f;
		game.amb.strength[kBandContainer] = 0.3f, game.amb.bearing[kBandContainer] = 0.5f;
		game.amb.strength[kBandStatic] = 0.25f;
		game.amb.strength[kBandLockedFar] = 0.7f, game.amb.bearing[kBandLockedFar] = 0.1f;
		const char* names[4] = { "", "spectrum", "waterfall", "ring" };
		for (int style = 1; style <= 3; ++style) {
			app.OnEvent(Event{ kOpen, "", 0, 0, "" });
			app.OnEvent(Event{ kLink, "scan:" + std::to_string(style), 0, 0, "" });
			app.OnEvent(Event{ kLink, "settings-back", 0, 0, "" });
			CHECK(app.CurrentView() == App::View::kNoTarget);
			game.amb.aimed = -1;
			Tick(app, host, 3000);
			Save(host.screen, std::string("1e_echo_") + names[style]);
			// the strongest echo is the far lock: never a find
			CHECK(app.CurrentView() == App::View::kNoTarget);
			// looking straight at a cabinet that has no lock: loud, but an invalid target
			game.amb.aimed = kBandFurniture, game.amb.aimedDist = 1.4f;
			Tick(app, host, 1500);
			Save(host.screen, std::string("1f_aimed_") + names[style]);
			CHECK(app.CurrentView() == App::View::kNoTarget);
		}
	}

	void TestApp()
	{
		std::printf("app\n");
		FakeHost host;
		FakeGame game;
		App      app(host, game);
		app.Start();

		// nothing in sight
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kNoTarget);
		CHECK(host.page.find("mem:screen") != std::string::npos);
		for (int f : { 150, 250, 300, 400 }) {  // the scan screen opens
			Tick(app, host, f);
			Save(host.screen, "1a_open_" + std::to_string(f));
		}
		Tick(app, host, 600);
		Save(host.screen, "1_no_target");
		Tick(app, host, 1300);
		Save(host.screen, "1b_search");

		// a door that needs a key
		// the running scan finds it without a key
		game.target = { true, 0x0012ABCD, "Tresortür · Brücke", Kind::kDoor, kRequiresKey, 2.1f };
		Tick(app, host, 480);
		CHECK(app.CurrentView() == App::View::kBlocked);
		Save(host.screen, "2_blocked");
		Key(app, kEnter);  // Enter opens the options (the cog is the only button), nothing starts
		CHECK(app.CurrentView() == App::View::kSettings);
		app.OnEvent(Event{ kLink, "settings-back", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kBlocked);
		// a short glance aside keeps it, a longer one loses it
		game.target = {};
		Tick(app, host, 400);  // one miss
		CHECK(app.CurrentView() == App::View::kBlocked);
		Tick(app, host, 500);
		CHECK(app.CurrentView() == App::View::kNoTarget);

		// a locked terminal at advanced level, three digipicks
		game.target = { true, 0x0004F2A1, "Laborschrank", Kind::kContainer, kAdvanced, 2.4f };
		Tick(app, host, 480);
		CHECK(app.CurrentView() == App::View::kTarget);
		CHECK(app.Digipicks() == 3);
		Save(host.screen, "3a_lock_on");
		Tick(app, host, 160);
		Save(host.screen, "3b_lock_on");
		for (int f = 0; f < 5; ++f) {  // the view builds up
			Tick(app, host, 240);
			Save(host.screen, "3c_build_" + std::to_string(f));
		}
		Tick(app, host, 900);
		Save(host.screen, "3_target");
		// the same target again: no new lock-on
		const int vib = host.vibrations;
		Tick(app, host, 900);
		CHECK(host.vibrations == vib);

		// a look aside: the target is lost, its model breaks up, the scan comes back in the same frame
		{
			const Target keep = game.target;
			game.target = {};
			Tick(app, host, 900);
			CHECK(app.CurrentView() == App::View::kNoTarget);
			for (int f : { 0, 250, 300, 500 }) {
				Tick(app, host, f);
				Save(host.screen, "3d_lost_" + std::to_string(f));
			}
			game.target = keep;
			Tick(app, host, 480);
			CHECK(app.CurrentView() == App::View::kTarget);
			Tick(app, host, 2000);
		}

		// start: the intro, keys wait for it
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kPlay);
		CHECK(host.timers["fx"] == 80);
		Tick(app, host, 320);
		Save(host.screen, "4_intro");
		Tick(app, host, 800);
		Save(host.screen, "4b_build");
		Key(app, kRight);  // still building: keys wait
		Tick(app, host, 1000);
		Save(host.screen, "5_play");
		// two picks along the winning path, then a picture
		auto keys = app.Mini()->WinningKeys();
		std::size_t k = 0, enters = 0;
		while (k < keys.size() && enters < 2) {
			if (keys[k] == kEnter) ++enters;
			Key(app, keys[k++]);
		}
		Tick(app, host, 1700);  // past the burst after the pick, on to a glitch moment
		Save(host.screen, "6_play_picks");
		host.now += 60;
		Tick(app, host, 80);
		Save(host.screen, "6b_play_glitch");
		while (k < keys.size() && app.CurrentView() == App::View::kPlay) Key(app, keys[k++]);
		Settle(app, host, "6c_unlock");
		CHECK(app.CurrentView() == App::View::kResult);
		CHECK(game.unlockedId == 0x0004F2A1);
		CHECK(app.Unlocked());
		CHECK(game.taken == 0 && host.lastAction.empty());  // the bonus keeps the digipick; no app permission used
		Tick(app, host, 300);
		Save(host.screen, "7_result_won");

		// a lost round: disconnect at once, the digipick is used
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kEnter);
		Tick(app, host, 1000);
		Key(app, kBack);
		CHECK(host.dialogTag == "disconnect");
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kResult);
		CHECK(game.taken == 1 && host.lastAction.empty());
		CHECK(app.Digipicks() == 2);
		Tick(app, host, 300);
		Save(host.screen, "8_result_lost");

		// time runs out
		Key(app, kEnter);
		Key(app, kEnter);
		Tick(app, host, 1000);
		while (app.CurrentView() == App::View::kPlay && host.now < 400000) Tick(app, host, 80);
		// the security system fights back, then the summary
		CHECK(app.CurrentView() == App::View::kOutro);
		Key(app, kEnter);  // keys wait
		CHECK(app.CurrentView() == App::View::kOutro);
		Tick(app, host, 240);
		Save(host.screen, "8a_breach_alarm");
		Tick(app, host, 560);
		Save(host.screen, "8b_breach_warning");
		Tick(app, host, 640);
		Save(host.screen, "8c_breach_collapse");
		Tick(app, host, 600);
		CHECK(app.CurrentView() == App::View::kResult);
		Save(host.screen, "8d_result_timeout");
		CHECK(!app.Unlocked());

		// no digipicks: Enter does not start
		Key(app, kEnter);
		game.picks = 0;
		Tick(app, host, 480);
		CHECK(app.Digipicks() == 0);
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kTarget);
		Save(host.screen, "9_no_picks");

		// settings through the cog: effects off, English
		Key(app, kRight);
		Key(app, kRight);
		Tick(app, host, 160);
		Save(host.screen, "9b_cog");
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kSettings);
		CHECK(host.page.find("mem:screen") != std::string::npos);
		Save(host.screen, "9c_options");
		app.OnEvent(Event{ kLink, "fx:0", 0, 0, "" });
		app.OnEvent(Event{ kLink, "lang:2", 0, 0, "" });
		CHECK(!app.Options().effects && app.Options().language == 2);
		CHECK(host.store[kGlobal]["fx"] == "0");
		game.picks = 3;  // digipicks are always used now: some in the inventory to start
		app.OnEvent(Event{ kLink, "settings-back", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kTarget);
		CHECK(host.timers["fx"] == 40);  // no effects: the scan and the turning model still run
		Save(host.screen, "10_target_en_nofx");
		Key(app, kEnter);
		CHECK(host.timers["fx"] == 80);  // the build-up runs smooth
		Tick(app, host, 2500);
		CHECK(host.timers["fx"] == 250);
		Save(host.screen, "11_play_en_nofx");

		// other canvas sizes
		app.OnEvent(Event{ kLink, "fx:1", 0, 0, "" });
		app.OnEvent(Event{ kLink, "lang:1", 0, 0, "" });
		app.OnEvent(Event{ kLink, "settings-back", 0, 0, "" });
		game.target = { true, 0x000A0B0C, "Waffenkiste", Kind::kContainer, kMaster, 1.6f };
		game.picks = 5;
		Key(app, kEnter);
		Tick(app, host, 1200);
		host.w = 1332, host.h = 990;
		app.Redraw();
		Save(host.screen, "12_play_master_1332x990");
		host.w = 756, host.h = 1240;
		app.Redraw();
		Save(host.screen, "13_play_master_portrait");
		host.w = 636, host.h = 566;
		app.Redraw();
		Save(host.screen, "14_play_master");
		// putting the phone away pauses the game
		app.OnEvent(Event{ kClose, "", 0, 0, "" });
		CHECK(host.timers["fx"] == 0);
		const int left = app.Mini()->TimeLeftMs();
		host.now += 30000;
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kPlay);
		Tick(app, host, 1200);
		CHECK(app.Mini()->TimeLeftMs() > left - 1000);
	}

	// moves the cursor onto a cell (row first, then along the row)
	bool GoTo(MemDump& d, int a_line, int a_x)
	{
		for (int i = 0; i < MemDump::kRows && d.CursorLine() % MemDump::kRows != a_line % MemDump::kRows; ++i) d.MoveV(1);
		for (int i = 0; i < 64; ++i) {
			const auto s = d.Selection();
			if (s.line == a_line && a_x >= s.x0 && a_x <= s.x1) return true;
			d.MoveH(1);
		}
		return false;
	}

	void TestDump()
	{
		std::printf("memdump\n");
		for (bool de : { true, false })
			for (int lvl = 0; lvl < 4; ++lvl) {
				const auto cfg = MemDumpFor(lvl, true);
				CHECK(int(DumpWords(cfg.wordLen, de).size()) >= cfg.words + 4);
			}
		for (int lvl = 0; lvl < 4; ++lvl)
			for (uint64_t seed = 1; seed <= 300; ++seed) {
				const auto cfg = MemDumpFor(lvl, true);
				MemDump    d;
				d.Generate(cfg, seed * 7919 + uint64_t(lvl), seed % 2 == 0);
				CHECK(int(d.Words().size()) == cfg.words);
				std::vector<int> lines;
				for (std::size_t i = 0; i < d.Words().size(); ++i) {
					const auto& w = d.Words()[i];
					CHECK(int(w.text.size()) == cfg.wordLen);
					CHECK(std::find(lines.begin(), lines.end(), w.line) == lines.end());
					lines.push_back(w.line);
					for (std::size_t k = 0; k < w.text.size(); ++k) CHECK(d.At(w.line, w.x + int(k)) == w.text[k]);
					CHECK(d.WordAt(w.line, w.x) == int(i));
				}
				int pairs = 0;
				for (int l = 0; l < MemDump::kLines; ++l)
					for (int x = 0; x < MemDump::kWidth; ++x)
						if (d.BracketEnd(l, x) > 0) ++pairs;
				CHECK(pairs >= cfg.brackets);
				// the keys win
				auto g = MakeMiniGameById("memdump");
				g->Start(lvl, true, seed * 7919 + uint64_t(lvl));
				for (int k : g->WinningKeys()) g->Key(k, 0);
				CHECK(g->Over() && g->Won());
				CHECK(g->Goals(true)[0].state == GoalInfo::kDone && g->Goals(true)[1].state == GoalInfo::kDone);
			}
		// a wrong word: one attempt less, the hint, no second try on it
		MemDump d;
		d.Generate(MemDumpFor(1, true), 77, true);
		const int other = d.PasswordIndex() == 0 ? 1 : 0;
		const auto& ow = d.Words()[std::size_t(other)];
		CHECK(GoTo(d, ow.line, ow.x));
		CHECK(d.Enter() == MemDump::Result::kWrong);
		CHECK(d.AttemptsLeft() == 3 && d.Wrong() == 1);
		CHECK(d.Words()[std::size_t(other)].likeness == MemDump::Likeness(ow.text, d.Password()));
		CHECK(d.Guesses().size() == 1);
		CHECK(d.Enter() == MemDump::Result::kRepeat);
		CHECK(d.AttemptsLeft() == 3);
		// a bracket pair: a decoy goes or the attempts come back; used once
		int bl = -1, bx = -1;
		for (int l = 0; l < MemDump::kLines && bl < 0; ++l)
			for (int x = 0; x < MemDump::kWidth; ++x)
				if (d.BracketEnd(l, x) > 0) {
					bl = l, bx = x;
					break;
				}
		CHECK(bl >= 0 && GoTo(d, bl, bx));
		CHECK(d.Selection().bracket);
		const auto r = d.Enter();
		CHECK(r == MemDump::Result::kDudRemoved || r == MemDump::Result::kRefilled);
		if (r == MemDump::Result::kDudRemoved) {
			CHECK(d.LastRemoved() >= 0 && d.LastRemoved() != d.PasswordIndex());
			CHECK(d.Words()[std::size_t(d.LastRemoved())].dud);
		} else CHECK(d.AttemptsLeft() == 4);
		CHECK(!d.Selection().bracket);
		// four wrong words: locked out
		MemDump e;
		e.Generate(MemDumpFor(3, true), 5, false);
		int tries = 0;
		for (std::size_t i = 0; i < e.Words().size() && tries < 4; ++i) {
			if (int(i) == e.PasswordIndex()) continue;
			CHECK(GoTo(e, e.Words()[i].line, e.Words()[i].x));
			e.Enter();
			++tries;
		}
		CHECK(e.Over() && !e.Won());
		CHECK(e.Log().back().kind == MemDump::LogKind::kBad);
		// the time runs out
		MemDump t;
		t.Generate(MemDumpFor(0, true), 3, true);
		t.Elapse(t.TimeMs() - 1);
		CHECK(!t.Over());
		t.Elapse(2);
		CHECK(t.Over() && !t.Won());
		// the kinds get their games
		CHECK(MakeMiniGame(Kind::kTerminal)->Id() == "memdump");
		CHECK(MakeMiniGame(Kind::kDoor)->Id() == "pipes" && MakeMiniGame(Kind::kContainer)->Id() == "codegrid");
	}

	void TestPipes()
	{
		std::printf("pipes\n");
		for (int lvl = 0; lvl < 4; ++lvl)
			for (uint64_t seed = 1; seed <= 400; ++seed) {
				const auto cfg = PipesFor(lvl, true);
				Pipes      p;
				p.Generate(cfg, seed * 31 + uint64_t(lvl));
				CHECK(p.Rows() == cfg.rows && p.Cols() == cfg.cols);
				CHECK(int(p.Sinks().size()) == cfg.sinks);
				CHECK(p.Source().c == 0 && p.Source().side == Pipes::kW);
				CHECK(!p.Over());
				int turns = 0;
				for (int k : p.SolutionTurns()) turns += k;
				CHECK(turns > 0 && p.Par() == turns + cfg.slack);
				// no tile is empty
				for (int r = 0; r < p.Rows(); ++r)
					for (int c = 0; c < p.Cols(); ++c) CHECK(std::popcount(unsigned(p.At(r, c))) >= 2);
				auto g = MakeMiniGameById("pipes");
				g->Start(lvl, true, seed * 31 + uint64_t(lvl));
				for (int k : g->WinningKeys()) g->Key(k, 0);
				CHECK(g->Over() && g->Won());
				CHECK(g->Goals(true)[0].state == GoalInfo::kDone && g->Goals(true)[1].state == GoalInfo::kDone);
			}
		// turning: four turns bring a tile back
		Pipes p;
		p.Generate(PipesFor(0, true), 11);
		const uint8_t t0 = p.At(p.CursorR(), p.CursorC());
		for (int i = 0; i < 4 && !p.Over(); ++i) p.Turn();
		if (!p.Over()) CHECK(p.At(p.CursorR(), p.CursorC()) == t0 && p.Turns() == 4);
		CHECK(Pipes::Rotate(Pipes::kN) == Pipes::kE && Pipes::Rotate(Pipes::kW) == Pipes::kN);
		// the time runs out
		Pipes q;
		q.Generate(PipesFor(3, true), 5);
		q.Elapse(q.TimeMs());
		CHECK(q.Over() && !q.Won());
	}

	// the options: the .nfo page on the canvas
	void TestOptions()
	{
		std::printf("options\n");
		FakeHost host;
		FakeGame game;
		App      app(host, game);
		app.Start();
		app.OnEvent(Event{ kOpen, "settings", 0, 0, "" });  // from the phone's app settings
		CHECK(app.CurrentView() == App::View::kSettings);
		CHECK(host.page.find("mem:screen") != std::string::npos);
		Save(host.screen, "70_options_top");
		Key(app, kDown);  // the options come first: ↓ chooses the first one
		Save(host.screen, "70b_options_first");
		Key(app, kDown);
		Key(app, kDown);
		Save(host.screen, "71_options_scanner");
		Key(app, kRight);
		CHECK(app.Options().scanStyle == 2 && host.store[kGlobal]["scan"] == "2");
		Key(app, kUp);
		Key(app, kUp);
		Save(host.screen, "72_options_effects");
		Key(app, kRight);
		CHECK(!app.Options().effects && host.store[kGlobal]["fx"] == "0");
		Key(app, kEnter);
		CHECK(app.Options().effects);
		Key(app, kDown);
		Key(app, kLeft);  // AUTO -> ENGLISH (it wraps)
		CHECK(app.Options().language == 2);
		Save(host.screen, "73_options_english");
		Key(app, kRight);
		CHECK(app.Options().language == 0);
		// read on past the options to the end of the page and back
		for (int i = 0; i < 40; ++i) Key(app, kDown);
		Save(host.screen, "75_options_end");
		Key(app, kLeft);  // nothing chosen: no change
		CHECK(app.Options().scanStyle == 2 && app.Options().language == 0);
		for (int i = 0; i < 40; ++i) Key(app, kUp);
		Save(host.screen, "76_options_back_top");
		host.w = 1272, host.h = 1132;
		app.Redraw();
		Save(host.screen, "74_options_2x");
		host.w = 636, host.h = 566;
		Key(app, kBack);
		CHECK(app.CurrentView() == App::View::kNoTarget);
	}

	void TestGames()
	{
		std::printf("games on real targets\n");
		FakeHost host;
		FakeGame game;
		App      app(host, game);
		app.Start();
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kNoTarget);
		Key(app, kUp);  // the test menu is gone: ↑ does nothing
		CHECK(app.CurrentView() == App::View::kNoTarget);
		// an expert terminal gets the memory dump
		game.target = { true, 0x00051A20, "Laborterminal", Kind::kTerminal, kExpert, 1.8f };
		Tick(app, host, 480);
		Tick(app, host, 1000);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kPlay && !app.ManualRound());
		CHECK(app.Mini() && app.Mini()->Id() == "memdump");
		Tick(app, host, 1300);
		Save(host.screen, "22a_dump_build");
		Tick(app, host, 1000);
		Save(host.screen, "22_dump_play");
		// walk and enter until a word was taken (wrong, most likely)
		for (int i = 0; i < 120 && app.Mini()->Buffer().empty(); ++i) {
			Key(app, i % 9 == 8 ? kDown : kRight);
			Key(app, kEnter);
		}
		CHECK(!app.Mini()->Buffer().empty());
		Tick(app, host, 160);
		Save(host.screen, "23_dump_entered");
		Tick(app, host, 1200);
		Save(host.screen, "24_dump_after");
		if (app.CurrentView() == App::View::kPlay)
			for (int k : app.Mini()->WinningKeys()) Key(app, k);
		Settle(app, host);
		CHECK(app.CurrentView() == App::View::kResult);
		CHECK(app.Unlocked() && game.unlockedId == 0x00051A20);
		CHECK(host.lastAction.empty());
		Tick(app, host, 300);
		Save(host.screen, "25_dump_result");
		game.target = {};
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kNoTarget);
		// a terminal in sight gets the memory dump
		game.target = { true, 0x00051A2B, "Sicherheitsterminal", Kind::kTerminal, kNovice, 1.8f };
		Tick(app, host, 480);
		CHECK(app.CurrentView() == App::View::kTarget);
		Tick(app, host, 1000);
		Save(host.screen, "26_terminal_target");
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "memdump" && !app.ManualRound());
		for (int k : app.Mini()->WinningKeys()) Key(app, k);
		Tick(app, host, 2200);
		for (int k : app.Mini()->WinningKeys()) Key(app, k);
		Settle(app, host);
		CHECK(app.CurrentView() == App::View::kResult && game.unlockedId == 0x00051A2B);
		// the summary is not kept: the phone put away and taken out again shows the scan
		app.OnEvent(Event{ kClose, "", 0, 0, "" });
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kTarget);

		// a master door gets the conduit grid
		game.target = { true, 0x00051A30, "Schott", Kind::kDoor, kMaster, 2.0f };
		Tick(app, host, 480);
		Tick(app, host, 1000);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "pipes" && !app.ManualRound());
		Tick(app, host, 1300);
		Save(host.screen, "31_pipes_build");
		Tick(app, host, 1200);
		Save(host.screen, "32_pipes_play");
		{
			auto keys = app.Mini()->WinningKeys();
			std::size_t half = keys.size() / 2;
			for (std::size_t i = 0; i < half; ++i) Key(app, keys[i]);
			Tick(app, host, 80);
			Save(host.screen, "33_pipes_turning");
			Tick(app, host, 400);
			Save(host.screen, "34_pipes_half");
			for (int k : app.Mini()->WinningKeys()) Key(app, k);
		}
		Settle(app, host);
		CHECK(app.CurrentView() == App::View::kResult && app.Unlocked());
		Tick(app, host, 300);
		Save(host.screen, "35_pipes_result");
		game.target = {};
		Key(app, kBack);  // Back ends the summary too: back to the scan
		CHECK(app.CurrentView() == App::View::kNoTarget);

		// the Security skill: rank 1 is not enough for an expert lock; the digipick way is off, the manual way is chosen
		CHECK(SkillAllows(kNovice, 0) && !SkillAllows(kAdvanced, 0) && SkillAllows(kExpert, 2) && !SkillAllows(kMaster, 2) && SkillAllows(kMaster, -1));
		game.rank = 1;
		game.target = { true, 0x00051A40, "Waffenschrank", Kind::kContainer, kExpert, 1.4f };
		Tick(app, host, 480);
		Tick(app, host, 1000);
		CHECK(app.CurrentView() == App::View::kTarget);
		Tick(app, host, 900);
		Save(host.screen, "37_skill_too_low");
		Key(app, kLeft);  // to the digipick button: Enter does nothing
		Key(app, kEnter);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kRight);
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "datastream" && app.ManualRound());
		Key(app, kBack);
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		for (int i = 0; i < 30 && app.CurrentView() != App::View::kResult; ++i) Tick(app, host, 100);
		// that was a failed manual try on an expert lock: the alarm is half full (it shows in the hack only)
		Key(app, kEnter);
		Tick(app, host, 1500);
		CHECK(app.CurrentView() == App::View::kTarget && game.alarms == 0);
		Save(host.screen, "38_alarm_half");
		// more failed tries fill it (it drains a little in between): the people near the lock are alarmed
		for (int t = 0; t < 3 && game.alarms == 0; ++t) {
			if (t > 0) {
				Key(app, kEnter);
				Tick(app, host, 1500);
			}
			Key(app, kEnter);
			CHECK(app.ManualRound());
			Tick(app, host, 2500);
			if (t == 0) Save(host.screen, "38b_alarm_play");
			Key(app, kBack);
			app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
			for (int i = 0; i < 30 && app.CurrentView() != App::View::kResult; ++i) Tick(app, host, 100);
		}
		CHECK(game.alarms == 1 && game.alarmedId == 0x00051A40);
		Tick(app, host, 300);
		Save(host.screen, "39_alarm_result");
		// rank 2: the digipick way is open again
		game.rank = 2;
		Key(app, kEnter);
		Tick(app, host, 1500);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "codegrid" && !app.ManualRound());
		Key(app, kBack);
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		for (int i = 0; i < 30 && app.CurrentView() != App::View::kResult; ++i) Tick(app, host, 100);
		game.rank = -1;
		game.target = {};
		Key(app, kEnter);
		Tick(app, host, 600);
		// the radar, a moment later
		Tick(app, host, 1200);
		Save(host.screen, "36_scan_radar");
	}
	// plays one data stream round through the game's keys; a_waits: time passes between the grabs
	void PlayStream(MiniGame& g, uint64_t seed, bool a_waits)
	{
		std::mt19937 rng{ static_cast<uint32_t>(seed) };
		for (int grab = 0; grab < 3 && !g.Over(); ++grab) {
			if (a_waits) g.Elapse(int(rng() % 2500));
			for (int k : g.WinningKeys()) {
				g.Key(k, 0);
				if (k == kEnter) break;
			}
		}
	}

	void TestStream()
	{
		std::printf("data stream\n");
		for (int lvl = 0; lvl < 4; ++lvl)
			for (uint64_t seed = 1; seed <= 300; ++seed) {
				const auto cfg = StreamFor(lvl, true);
				// the wanted fragment is always on screen (one row in three holds it), whenever one looks
				DataStream d;
				d.Start(cfg, seed);
				for (int t = 0; t < 40; ++t) {
					for (int k = 0; k < 3; ++k) {
						bool seen = false;
						for (long r = d.FirstRow(); r < d.FirstRow() + 8; ++r)
							for (int c = 0; c < 3; ++c) {
								const auto card = d.CardAt(r, c);
								const float y = d.RowY(r);
								if (card.target == k && !card.decoy && y >= DataStream::kTop && y <= DataStream::kBottom - DataStream::kCardH * 0.5f) seen = true;
							}
						CHECK(seen);
					}
					d.Elapse(int(seed % 7) * 97 + 211);
				}
				// no card shows a slot mark, look-alikes differ from the wanted card
				for (long r = 0; r < 12; ++r)
					for (int c = 0; c < 3; ++c) {
						const auto card = d.CardAt(r, c);
						for (const auto& l : d.CardLines(card)) CHECK(l.find('$') == std::string::npos);
						if (card.decoy) {
							DataStream::Card w;
							w.target = card.target;
							CHECK(card.tag != d.TargetTag(card.target));
							CHECK(d.CardLines(card) != d.CardLines(w));
						}
					}

				auto g = MakeMiniGameById("datastream");
				g->SetLanguage(seed % 2 == 0);
				g->Start(lvl, true, seed);
				PlayStream(*g, seed, seed % 3 != 0);
				CHECK(!g->Over());
				CHECK(g->Goals(true)[0].state == GoalInfo::kDone);
				g->Elapse(DataStream::kMorphMs);
				const auto keys = g->WinningKeys();
				CHECK(!keys.empty());
				for (int k : keys) g->Key(k, 0);
				CHECK(!g->Over() && g->Animating());
				g->Elapse(DataStream::kEndMs);
				CHECK(g->Over() && g->Won());
				CHECK(g->Goals(true)[1].state == GoalInfo::kDone);
			}

		// the program as found does not open the lock; the rights limit the changes
		{
			DataStream d;
			d.Start(StreamFor(3, false), 77);
			for (int k = 0; k < 3; ++k) {
				long row = -1;
				int  col = 0;
				for (long r = d.FirstRow(); r < d.FirstRow() + 8 && row < 0; ++r)
					for (int c = 0; c < 3; ++c)
						if (d.CardAt(r, c).target == k && !d.CardAt(r, c).decoy && d.RowY(r) >= DataStream::kTop && row < 0) row = r, col = c;
				while (d.SelRow() < row) d.MoveWindow(1, 0);
				while (d.SelRow() > row) d.MoveWindow(-1, 0);
				while (d.SelCol() != col) d.MoveWindow(0, col > d.SelCol() ? 1 : -1);
				CHECK(d.TakeCard() == DataStream::kHit);
			}
			CHECK(d.Stage() == DataStream::kMorph);
			CHECK(!d.Enter());  // keys wait for the change
			d.Elapse(DataStream::kMorphMs);
			CHECK(d.Stage() == DataStream::kRewrite);
			while (d.Cursor() != int(d.Slots().size())) d.Step(1);
			CHECK(d.Enter());
			CHECK(d.Ran() && !(d.GoalState(0) == 1 && d.GoalState(1) == 1 && d.GoalState(2) == 1));
			CHECK(d.RunsLeft() == d.Runs() - 1 && !d.Over());
			// change every word until the rights are spent
			int refused = 0;
			for (std::size_t i = 0; i < d.Slots().size(); ++i) {
				while (d.Cursor() != int(i)) d.Step(1);
				d.Enter();
				d.PopupStep(1);
				if (!d.Enter()) ++refused, d.ClosePopup();
			}
			CHECK(d.Changed() == d.Rights());
			CHECK(refused == int(d.Slots().size()) - d.Rights());
			// the last run that fails ends the game
			while (d.Cursor() != int(d.Slots().size())) d.Step(1);
			while (d.RunsLeft() > 0 && d.Stage() == DataStream::kRewrite) d.Enter();
			d.Elapse(DataStream::kEndMs);
			if (!d.Won()) CHECK(d.Over());
		}
		// ICE and wrong grabs cost attempts; the last one ends the round
		{
			DataStream d;
			d.Start(StreamFor(2, true), 9);
			int wrong = 0;
			for (long r = 0; r < 60 && !d.Over() && d.Stage() == DataStream::kStream; ++r) {
				for (int c = 0; c < 3; ++c) {
					const auto card = d.CardAt(d.SelRow(), c);
					if (card.ice || (card.target != d.Found()) || card.decoy) {
						while (d.SelCol() != c) d.MoveWindow(0, c > d.SelCol() ? 1 : -1);
						const auto g = d.TakeCard();
						CHECK(g == (card.ice ? DataStream::kIce : DataStream::kWrong));
						++wrong;
						break;
					}
				}
				if (d.AttemptsLeft() == 0) break;
				d.Elapse(int(DataStream::kPitch / StreamFor(2, true).speed) + 5);
			}
			CHECK(wrong >= 3 && d.AttemptsLeft() == 0);
			CHECK(d.Stage() == DataStream::kEnding);
			d.Elapse(DataStream::kLostMs);
			CHECK(d.Over() && !d.Won());
		}
		// the time runs out
		{
			DataStream d;
			d.Start(StreamFor(1, true), 4);
			d.Elapse(StreamFor(1, true).time1Ms - 1);
			CHECK(!d.Over());
			d.Elapse(2);
			CHECK(d.Over() && !d.Won());
		}
	}

	void TestStreamApp()
	{
		std::printf("data stream in the app\n");
		FakeHost host;
		FakeGame game;
		App      app(host, game);
		app.Start();
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		// the manual way plays two levels above the lock, at most master
		CHECK(ManualLevel(kNovice, true) == kExpert && ManualLevel(kAdvanced, true) == kMaster);
		CHECK(ManualLevel(kExpert, true) == kMaster && ManualLevel(kMaster, true) == kMaster);
		CHECK(ManualLevel(kNovice, false) == kNovice && ManualLevel(kExpert, false) == kExpert);
		// a novice lock, the manual way: the data stream at expert
		game.target = { true, 0x00077A00, "Spind", Kind::kContainer, kNovice, 1.5f };
		Tick(app, host, 480);
		Tick(app, host, 1000);
		CHECK(app.CurrentView() == App::View::kTarget);
		Key(app, kRight);
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "datastream" && app.ManualRound());
		{
			auto ref = MakeMiniGameById("datastream");
			ref->Start(kExpert, app.Options().timeLimit, 1);
			CHECK(app.Mini()->TimeMs() == ref->TimeMs());
		}
		Tick(app, host, 1100);
		Save(host.screen, "41_stream_build");
		Tick(app, host, 1300);
		Save(host.screen, "42_stream_play");
		CHECK(host.timers["fx"] == 40);
		// one grab
		for (int k : app.Mini()->WinningKeys()) {
			Key(app, k);
			if (k == kEnter) break;
		}
		Tick(app, host, 160);
		Save(host.screen, "43_stream_grab");
		Tick(app, host, 1500);
		for (int i = 0; i < 2; ++i)
			for (int k : app.Mini()->WinningKeys()) {
				Key(app, k);
				if (k == kEnter) break;
			}
		for (int t : { 240, 400, 400, 400, 320, 320, 400 }) {
			Tick(app, host, t);
			static int n = 0;
			Save(host.screen, "44_morph_" + std::to_string(n++));
		}
		Tick(app, host, 600);
		Save(host.screen, "45_rewrite");
		// the choice for the first word
		Key(app, kEnter);
		Key(app, kDown);
		Tick(app, host, 80);
		Save(host.screen, "46_rewrite_choice");
		Key(app, kLeft);
		// a run with the program as found
		auto keys = app.Mini()->WinningKeys();
		const int n = int(keys.size());
		Key(app, kLeft);
		Key(app, kEnter);
		Tick(app, host, 1400);
		Save(host.screen, "47_rewrite_run_failed");
		(void)n;
		for (int k : app.Mini()->WinningKeys()) Key(app, k);
		Tick(app, host, 480);
		Save(host.screen, "48_rewrite_run_won");
		for (int i = 0; i < 30 && app.CurrentView() == App::View::kPlay; ++i) Tick(app, host, 80);
		Settle(app, host, "49_stream_outro");
		CHECK(app.CurrentView() == App::View::kResult && app.Unlocked());
		Tick(app, host, 300);
		Save(host.screen, "50_stream_result");
		game.target = {};
		Key(app, kBack);
		CHECK(app.CurrentView() == App::View::kNoTarget);

		// the manual way from the target view: → starts the data stream and costs no digipick
		game.target = { true, 0x00077A01, "Frachtcontainer", Kind::kContainer, kAdvanced, 2.1f, { 1.4f, 0.8f, 0.7f } };
		Tick(app, host, 480);
		Tick(app, host, 1000);
		CHECK(app.CurrentView() == App::View::kTarget);
		Save(host.screen, "51_target_manual");
		const int taken = game.taken;
		Key(app, kRight);
		Tick(app, host, 160);
		Save(host.screen, "51b_target_manual_chosen");
		Key(app, kEnter);
		CHECK(app.Mini() && app.Mini()->Id() == "datastream" && app.ManualRound());
		Tick(app, host, 2000);
		for (int i = 0; i < 3; ++i)
			for (int k : app.Mini()->WinningKeys()) {
				Key(app, k);
				if (k == kEnter) break;
			}
		Tick(app, host, DataStream::kMorphMs + 200);
		for (int k : app.Mini()->WinningKeys()) Key(app, k);
		for (int i = 0; i < 30 && app.CurrentView() == App::View::kPlay; ++i) Tick(app, host, 80);
		Settle(app, host);
		CHECK(app.CurrentView() == App::View::kResult && game.unlockedId == 0x00077A01);
		CHECK(game.taken == taken);
		// Enter starts the digipick way as before
		Key(app, kEnter);
		Tick(app, host, 1500);
		if (app.CurrentView() == App::View::kTarget) {
			Key(app, kLeft);
			Key(app, kEnter);
			CHECK(app.Mini() && app.Mini()->Id() == "codegrid" && !app.ManualRound());
		}

		// the wireframe of a door and of a terminal: it builds when the target is found, then turns
		Key(app, kBack);
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		Key(app, kEnter);
		game.target = { true, 0x00088B02, "Schleuse Frachtdeck", Kind::kDoor, kExpert, 2.4f, { 2.0f, 2.6f, 0.35f } };
		Tick(app, host, 480);
		CHECK(app.CurrentView() == App::View::kTarget);
		Tick(app, host, 400);
		Save(host.screen, "60_wire_door_build");
		Tick(app, host, 1600);
		Save(host.screen, "61_wire_door");
		game.target = { true, 0x00088B05, "Luftschleuse", Kind::kDoor, kAdvanced, 2.0f, { 2.4f, 2.4f, 0.5f }, "Doors/Ship/AirlockHatch01.nif" };
		Tick(app, host, 2400);
		Save(host.screen, "61b_wire_hatch");
		CHECK(RoundDoor("Doors/Ship/AirlockHatch01.nif", game.target.sizeM));
		const float tall[3] = { 2.0f, 2.6f, 0.3f };
		CHECK(!RoundDoor("", tall));
		game.target = { true, 0x00099C03, "Sicherheitsterminal", Kind::kTerminal, kMaster, 1.6f, { 0.9f, 1.4f, 0.6f } };
		Tick(app, host, 2400);
		Save(host.screen, "62_wire_terminal");
		game.target = { true, 0x00099C04, "Spind", Kind::kOther, kNovice, 1.2f };
		Tick(app, host, 2400);
		Save(host.screen, "63_wire_other");
	}
}

namespace
{
	// the mouse: the cursor over a target of the picture, and a click there
	bool Mouse(App& app, int a_id, bool a_click)
	{
		Event ev;
		if (!app.Targets().Middle(a_id, ev.x, ev.y)) return false;
		ev.type = kPointer;
		app.OnEvent(ev);
		if (!a_click) return true;
		ev.type = kKeyEvent, ev.key = kEnter, ev.mouse = ev.click = true;
		app.OnEvent(ev);
		return true;
	}

	void TestMouse()
	{
		using PM = PhoneMouse::Targets;
		struct MouseHost : FakeHost
		{
			int  backs = 0;
			void PressBack() override { ++backs; }
		} host;
		FakeGame game;
		App      app(host, game);
		app.Start();
		Event on;
		on.type = kMouse, on.value = 1;
		app.OnEvent(on);
		app.OnEvent(Event{ kOpen, "", 0, 0, "" });
		Tick(app, host, 1500);
		// nothing found: the cog, the options and their values
		CHECK(app.CurrentView() == App::View::kNoTarget && Mouse(app, kTargetButton + 2, true) && app.CurrentView() == App::View::kSettings);
		CHECK(Mouse(app, kTargetValue + 20 + 3, false) && app.Options().scanStyle == 1);
		CHECK(Mouse(app, kTargetValue + 20 + 3, true) && app.Options().scanStyle == 3);
		CHECK(Mouse(app, kTargetValue, true) && !app.Options().effects && Mouse(app, kTargetOption, false));
		Save(host.screen, "70_mouse_options");
		CHECK(Mouse(app, kTargetValue + 1, true) && app.Options().effects);
		CHECK(Mouse(app, PM::kRight, true) && !app.Options().effects && Mouse(app, PM::kLeft, true) && app.Options().effects);
		CHECK(Mouse(app, PM::kBack, true) && host.backs == 1);
		Key(app, kBack);
		// the target's buttons; a click beside them does nothing
		const auto open = [&](Kind a_kind, int a_level, int a_button) {
			game.target = { true, 0x00077A00u + unsigned(a_kind) + unsigned(a_button) * 16, "Ziel", a_kind, a_level, 2.0f };
			if (app.CurrentView() == App::View::kResult) Key(app, kEnter);  // back to the scan
			if (app.CurrentView() == App::View::kSettings) Key(app, kBack);
			Tick(app, host, 500);
			Tick(app, host, 2500);
			if (app.CurrentView() != App::View::kTarget) return false;
			Event ev;
			ev.type = kKeyEvent, ev.key = kEnter, ev.click = true, ev.x = 5, ev.y = 5;
			app.OnEvent(ev);
			if (app.CurrentView() != App::View::kTarget || !Mouse(app, kTargetButton + a_button, false)) return false;
			if (a_kind == Kind::kDoor) Save(host.screen, "71_mouse_target");
			if (app.CurrentView() != App::View::kTarget || !Mouse(app, kTargetButton + a_button, true)) return false;
			if (app.CurrentView() != App::View::kPlay) return false;
			// while the screen builds, clicks wait
			Tick(app, host, 100);
			Mouse(app, kMiniTarget, true);
			for (int i = 0; i < 40; ++i) Tick(app, host, 100);
			return app.CurrentView() == App::View::kPlay;
		};
		const auto finish = [&]() {
			Settle(app, host);
			CHECK(app.CurrentView() == App::View::kResult && app.Unlocked());
			CHECK(Mouse(app, PM::kEnter, true) && app.CurrentView() != App::View::kResult);
		};
		// a game played with the mouse alone: the keys that win say which cells to click
		const auto play = [&](int a_cols, int a_rows, int a_start) {
			const auto keys = app.Mini()->WinningKeys();
			int        r = a_start / a_cols, c = a_start % a_cols;
			for (int k : keys) {
				if (k == kDown) r = (r + 1) % a_rows;
				else if (k == kRight) c = (c + 1) % a_cols;
				else if (k == kEnter) CHECK(Mouse(app, kMiniTarget + r * a_cols + c, true));
			}
		};
		// the conduit grid: every tile is one click
		CHECK(open(Kind::kDoor, kNovice, 0) && app.Mini()->Id() == "pipes");
		CHECK(Mouse(app, kMiniTarget, false));
		Save(host.screen, "72_mouse_pipes");
		const auto pc = PipesFor(kNovice, true);
		play(pc.cols, pc.rows, 0);
		finish();
		// the code grid: only the active line can be chosen
		CHECK(open(Kind::kContainer, kNovice, 0) && app.Mini()->Id() == "codegrid");
		const int size = CodeGridFor(kNovice, true).size;
		float     x = 0, y = 0;
		CHECK(app.Targets().Middle(kMiniTarget + size - 1, x, y) && !app.Targets().Middle(kMiniTarget + size, x, y));
		CHECK(Mouse(app, kMiniTarget + 1, true) && app.Mini()->Buffer().size() == 1);
		CHECK(!Mouse(app, kMiniTarget + 1, true) && !Mouse(app, kMiniTarget, true) && app.Mini()->Buffer().size() == 1);
		CHECK(Mouse(app, kMiniTarget + size + 1, true) && app.Mini()->Buffer().size() == 2);
		Save(host.screen, "73_mouse_codegrid");
		// the prompt of Back: the right button; the link is cut with the keys here
		CHECK(Mouse(app, PM::kBack, true) && host.backs == 2);
		Key(app, kBack);
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		CHECK(app.CurrentView() == App::View::kResult);
		// the memory dump: a word by any of its letters
		CHECK(open(Kind::kTerminal, kNovice, 0) && app.Mini()->Id() == "memdump");
		{
			const auto keys = app.Mini()->WinningKeys();
			for (int id = kMiniTarget; id < kMiniTarget + MemDump::kLines * MemDump::kWidth; ++id) CHECK(Mouse(app, id, false));
			CHECK(app.Mini()->Buffer().empty());
			Save(host.screen, "74_mouse_dump");
			(void)keys;
		}
		Key(app, kBack);
		app.OnEvent(Event{ kDialog, "disconnect", 0, 0, "" });
		// the data stream: the cards, the words, the choice and the run
		CHECK(open(Kind::kContainer, kNovice, 1) && app.Mini()->Id() == "datastream");
		const int cards = kMiniTarget + 1000;
		int       taken = 0;
		for (int i = 0; i < 40 && app.Mini()->WinningKeys().size() > 0 && taken < 3; ++i) {
			// the first grab the winning keys lead to: walk there with the keys, then take what the mouse finds there
			const auto keys = app.Mini()->WinningKeys();
			const auto was = app.Mini()->Goals(true)[0].matched;
			for (int k : keys) {
				Key(app, k);
				if (k == kEnter) break;
			}
			if (app.Mini()->Goals(true)[0].matched > was) ++taken;
			Tick(app, host, 100);
			if (taken == 1 && i == 0) {
				int seen = 0;
				for (int id = cards; id < cards + 3000; ++id) seen += Mouse(app, id, false);
				CHECK(seen >= 6 && seen <= 12);
				Save(host.screen, "75_mouse_stream");
			}
		}
		CHECK(taken == 3);
		for (int i = 0; i < 30; ++i) Tick(app, host, 100);
		const int word = kMiniTarget, run = kMiniTarget + 100, opt = kMiniTarget + 200;
		CHECK(Mouse(app, word + 1, true) && app.Targets().Middle(opt + 1, x, y));   // opens the choice
		CHECK(!Mouse(app, opt + 9, false) && Mouse(app, opt + 1, false));
		Save(host.screen, "76_mouse_choice");
		CHECK(Mouse(app, PM::kLeft, true) && !app.Targets().Middle(opt, x, y));     // cancel
		CHECK(Mouse(app, word + 1, true) && Mouse(app, opt, true) && !app.Targets().Middle(opt, x, y));
		CHECK(Mouse(app, run, false) && Mouse(app, run, true));
		Save(host.screen, "77_mouse_run");
	}
}

int main(int argc, char** argv)
{
	if (argc < 2) {
		std::printf("HackTest <scratch folder> [font file]\n");
		return 2;
	}
	g_scratch = std::filesystem::path(argv[1]);
	std::filesystem::create_directories(g_scratch);
	if (argc > 2) SetFontSearch({ argv[2] });
	if (argc > 3) SetMonoFontSearch({ argv[3] });
	TestGrid();
	TestApp();
	TestEcho();
	TestDump();
	TestPipes();
	TestGames();
	TestOptions();
	TestStream();
	TestStreamApp();
	TestMouse();
	std::printf("%d of %d checks failed\n", g_failed, g_checks);
	return g_failed ? 1 : 0;
}
