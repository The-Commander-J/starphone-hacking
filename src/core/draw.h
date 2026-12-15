// The app's screens as pictures: the target, messages, the running game (the mini game paints its part) and the
// result. Each scene is a copy of what to show, drawn on the worker thread.
#pragma once

#include "core/image.h"
#include "core/minigame.h"
#include "core/style.h"

#include <string>
#include <vector>

namespace Hack
{
	struct HeadInfo
	{
		std::string micro1, micro2, target, chip;
		Rgb         chipCol = kGold;
	};

	struct Effects
	{
		int   tMs = 0;       // time since the screen came up (animations)
		float strength = 1;  // 0 = no effects
	};

	struct TargetScene
	{
		HeadInfo                                         head;
		std::string                                      panelTitle, panelRight;
		std::string                                      name, sub;  // the target card
		std::vector<std::pair<std::string, std::string>> rows;       // label, value
		std::string                                      button, button2;  // start (digipick) and the manual way
		int                                              selected = 0;     // the chosen button
		bool                                             buttonOff = false;  // start not possible (no digipicks)
		std::string                                      warn;       // red line (no digipicks ...)
		int                                              lockAge = -1;  // ms since the target was found (lock-on), -1 none
		std::string                                      live;          // the running search, bottom left
		Prompts                                          prompts;
		Effects                                          fx;
		// the model on the right
		Kind                                             kind = Kind::kOther;
		float                                            size[3] = { 0, 0, 0 };  // metres; 0 = not known (a typical size is drawn)
		std::string                                      modelTitle, sizeText;
		bool                                             round = false;  // a round door (hatch)
	};

	inline constexpr int kLostMs = 900;  // a lost target's model breaks up

	struct MessageScene
	{
		HeadInfo    head;
		std::string panelTitle, title, text;
		bool        bad = false;
		std::vector<std::string> lines;  // a short list under the text
		bool        scanning = false;     // the running search: a radar sweep in the mark
		int         lockAge = -1;         // ms since a blocked target was found
		std::string live, scanLabel;      // the running search: the mark bottom left, the status label
		int         openAge = -1;         // the running search: ms since the scan screen opened (-1: no opening)
		std::string panelRight, modelTitle;  // the running search: the panel's right label, the model box's title
		std::vector<std::string> patterns;  // the running search: the kinds the model box tries ("TÜR", ...)
		int                      scanStyle = 0;  // the model box: 0 ghost models, 1 spectrum, 2 waterfall, 3 ring spectrum
		Ambient                  amb;            // the echo of the surroundings (styles 1..3)
		std::vector<Ambient>     ambHist;        // the waterfall's rows, oldest first
		int                      ambRows = 0;    // rows made so far
		std::vector<std::string> bandNames;      // per band (kBands)
		std::string              noLock, noEcho, invalid;
		float                    excite = 0;
		int                      lostAge = -1;   // ms since the target was lost (the model breaks up), -1 none
		Kind                     lostKind = Kind::kOther;
		float                    lostSize[3] = { 0, 0, 0 };
		bool                     lostRound = false;
		std::string              lostTitle, lostLabel, lostSignal;  // "ZIEL VERLOREN" ...
		bool                     gear = false, gearSel = false;   // the options button (a cog) at the right of the button row     // 0 nothing aimed at .. 1 an object in the line of sight (not hackable)
		Prompts     prompts;
		Effects     fx;
	};

	struct PlayScene
	{
		HeadInfo           head;
		MiniGame::Painter  paint;
		Prompts            prompts;
		Effects            fx;
		int                burstAge = -1;  // ms since the last pick (a short glitch), -1 none
		std::string        introTitle, introSub;
		bool               intro = true;
		int                breachAge = -1;  // ms since the game ended (the outro), -1 none
		bool               breachWon = false;  // the outro of a won game (the way through) or a lost one (the defence)
		std::string        breachTitle, breachSub;
	};

	struct ResultScene
	{
		HeadInfo                 head;
		bool                     won = false;
		std::string              panelTitle, panelRight, title, sub;
		std::vector<GoalInfo>    goals;
		std::vector<std::string> goalStates;  // the text on the right of each goal
		std::vector<std::string> buffer;
		int                      bufferMax = 0;
		std::string              bufferLabel;
		Prompts                  prompts;
		Effects                  fx;
	};

	// the test menu: a list of games and the lock level
	struct MenuScene
	{
		HeadInfo                                         head;
		std::string                                      panelTitle, panelRight;
		std::vector<std::pair<std::string, std::string>> items;  // name, small line
		int                                              selected = 0;
		std::string                                      levelLabel;
		std::vector<std::string>                         levels;
		std::vector<Rgb>                                 levelCols;
		int                                              level = 0;
		std::string                                      note;
		Prompts                                          prompts;
		Effects                                          fx;
	};

	Image DrawMenu(const MenuScene& a_s, int a_w, int a_h);
	Image DrawTarget(const TargetScene& a_s, int a_w, int a_h);
	Image DrawMessage(const MessageScene& a_s, int a_w, int a_h);
	Image DrawPlay(const PlayScene& a_s, int a_w, int a_h);
	Image DrawResult(const ResultScene& a_s, int a_w, int a_h);

	namespace Draw
	{
		// one goal row: number strip, label, state, codes (matched ones bright, the next one framed when a_showNext)
		void GoalRow(Canvas& c, const Layout& L, float x, float y, float w, int a_number, const GoalInfo& a_goal,
			const std::string& a_stateText, bool a_showNext);
	}
}
