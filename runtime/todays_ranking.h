// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
// Today's ranking from the kept one (the Board page's "Today's ranking from kept", off by default): the CV1000 games
// keep two rankings in work RAM, the one the board keeps (from the EEPROM or the NAND flash: the test menu's ranking
// display) and today's, which the game makes from its defaults at every power on and which is the one its attract
// show and title show. With this on, today's is made the kept one's as the game has made both, so the show has the
// player's own scores and names. game.cfg says where they are, in the SH-3's addresses (hex):
//
//   todays_ranking = TODAY KEPT SIZE CRC      today's ranking, the kept one, their size, and the CRC-32 of today's
//                                             as the game makes it at power on
//
// The kept one is put in before a frame when today's is exactly the game's own (the CRC) and the kept one is other
// than it (has been read from the board's memory, and differs): so once at power on and again after a reset, never
// over a score made today, and the same however often a frame is run (run-ahead, rewind). Not in an online match, a
// replay, or after a save state is loaded (until the next reset): the board there is the match's, the replay's or
// the state's.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <zlib.h>

#include "../machine/board.h"

namespace spelunk {

class TodaysRanking {
public:
    // False: the declaration cannot be read (none: nothing to do, and true)
    bool Declare(const std::string &text) {
        m_size = 0;
        if (text.empty()) {
            return true;
        }
        std::istringstream in(text);
        std::string today, kept, size, crc;
        if (!(in >> today >> kept >> size >> crc)) {
            return false;
        }
        m_today = Hex(today) & (SH3::kRamSize - 1);
        m_kept = Hex(kept) & (SH3::kRamSize - 1);
        m_size = Hex(size);
        m_default = Hex(crc);
        if (m_size == 0 || m_size > 0x10000 || m_today + m_size > SH3::kRamSize || m_kept + m_size > SH3::kRamSize ||
            (m_today < m_kept + m_size && m_kept < m_today + m_size)) {
            m_size = 0;
            return false;
        }
        return true;
    }
    bool Any() const {
        return m_size != 0;
    }
    // Before a frame, with the feature on
    void BeforeFrame(Board &board) const {
        uint8_t *today = &board.ram[m_today];
        const uint8_t *kept = &board.ram[m_kept];
        if (std::memcmp(today, kept, m_size) == 0 || Blank(kept) ||
            static_cast<uint32_t>(crc32(0, today, static_cast<uInt>(m_size))) != m_default) {
            return;
        }
        std::memcpy(today, kept, m_size);
        // (the pages written: run-ahead's keeps, and code there translated)
        for (uint32_t at = m_today & ~0xFFFu; at < m_today + m_size; at += 0x1000) {
            board.cpu.NoteRamWrite(0x0C000000u | at);
        }
        board.cpu.NoteRamWrite(0x0C000000u | m_today, m_size);
    }

private:
    uint32_t m_today = 0, m_kept = 0, m_size = 0, m_default = 0;

    static uint32_t Hex(const std::string &s) {
        return static_cast<uint32_t>(strtoul(s.c_str(), nullptr, 16));
    }
    // (not read from the board's memory yet: all of it zero)
    bool Blank(const uint8_t *p) const {
        for (uint32_t i = 0; i < m_size; i++) {
            if (p[i]) {
                return false;
            }
        }
        return true;
    }
};

} // namespace spelunk
