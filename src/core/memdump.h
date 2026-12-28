// The memory dump: a password hides among words of equal length in a dump of symbols. A wrong word tells how many
// letters sit in the right place; a bracket pair in one line ([..], (..), {..}, <..>) removes a wrong word or refills
// the attempts. The terminal's game. No drawing here (see memdump_game.cpp).
#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace Hack
{
	struct MemDumpConfig
	{
		int wordLen = 5;
		int words = 8;
		int brackets = 5;  // bracket pairs planted (the noise may add more)
		int attempts = 4;
		int timeMs = 0;    // 0 = no limit
	};

	// lock level 0 (novice) .. 3 (master)
	MemDumpConfig MemDumpFor(int a_level, bool a_timeLimit);

	// the word list for a length and language (upper case, A-Z only)
	std::vector<std::string> DumpWords(int a_len, bool a_de);

	class MemDump
	{
	public:
		static constexpr int kCols = 2, kRows = 16, kWidth = 12, kLines = kCols * kRows;
		static constexpr int kMaxWrong = 2;  // the bonus: found with at most this many wrong words

		struct Word
		{
			int         line = 0, x = 0;
			std::string text;
			bool        dud = false;    // removed by a bracket pair
			bool        tried = false;  // entered, wrong
			int         likeness = -1;
		};
		struct Sel
		{
			int  line = 0, x0 = 0, x1 = 0;
			int  word = -1;
			bool bracket = false;
		};
		enum class LogKind { kInfo, kBad, kGood, kInput, kHint, kMiss };
		struct LogEntry
		{
			std::string text;
			LogKind     kind = LogKind::kInfo;
		};
		enum class Result { kNone, kRepeat, kWrong, kWon, kDudRemoved, kRefilled, kLockout, kInvalid };

		void Generate(const MemDumpConfig& a_cfg, uint64_t a_seed, bool a_de);

		void   MoveH(int a_dir);
		void   MoveV(int a_dir);
		bool   MoveTo(int a_line, int a_x);
		Result Enter();
		void   Elapse(int a_ms);
		void   Stop();

		bool Over() const { return m_over; }
		bool Won() const { return m_won; }
		int  TimeMs() const { return m_cfg.timeMs; }
		int  TimeLeftMs() const { return m_left; }
		int  AttemptsLeft() const { return m_attempts; }
		int  AttemptsMax() const { return m_cfg.attempts; }
		int  Wrong() const { return m_wrong; }
		int  WordLen() const { return m_cfg.wordLen; }
		int  CursorLine() const { return m_line; }
		int  CursorX() const { return m_x; }
		int  PasswordIndex() const { return m_password; }
		int  LastRemoved() const { return m_lastRemoved; }  // the word the last bracket pair removed, -1 none

		const std::string&           Password() const { return m_words[std::size_t(m_password)].text; }
		const std::vector<Word>&     Words() const { return m_words; }
		const std::vector<LogEntry>& Log() const { return m_log; }
		int                          LogTotal() const { return m_logTotal; }  // entries ever written (the log keeps the last 40)
		const std::vector<std::string>& Guesses() const { return m_guesses; }  // "2/7" per entered word
		char                         At(int a_line, int a_x) const { return m_chars[std::size_t(a_line * kWidth + a_x)]; }
		int                          WordAt(int a_line, int a_x) const;  // -1 none (a removed word is no word)
		bool                         BracketUsed(int a_line, int a_x) const;
		int                          BracketEnd(int a_line, int a_x) const;  // the matching closer of an opener, -1 none
		unsigned                     Address(int a_line) const { return m_base + unsigned(a_line * kWidth); }
		Sel                          Selection() const;
		std::string                  SelectedText() const;

		static int Likeness(const std::string& a, const std::string& b);

	private:
		void Add(const std::string& a_text, LogKind a_kind);

		MemDumpConfig         m_cfg;
		bool                  m_de = true;
		std::mt19937_64       m_rng;
		std::string           m_chars;
		std::vector<int>      m_owner;  // word index per cell, -1 none
		std::vector<Word>     m_words;
		std::vector<int>      m_usedBrackets;  // cells of used openers
		std::vector<LogEntry> m_log;
		std::vector<std::string> m_guesses;
		int                   m_password = 0;
		int                   m_line = 0, m_x = 0;
		int                   m_attempts = 4, m_wrong = 0, m_left = 0;
		int                   m_lastRemoved = -1;
		int                   m_logTotal = 0;
		unsigned              m_base = 0xF000;
		bool                  m_over = false, m_won = false;
	};
}
