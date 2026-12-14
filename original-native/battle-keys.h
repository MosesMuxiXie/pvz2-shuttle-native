/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/* Taps on the game's 1280 x 720 surface. Keypad digits keep their slot numbers. */
#ifdef __APPLE__
#define BATTLE_KEY(win, mac) kVK_##mac
#else
#define BATTLE_KEY(win, mac) win
#endif

typedef struct { int x, y; } BattlePoint;

static inline int battle_tap(unsigned key, BattlePoint *point)
{
    static const unsigned slots[] = {
        BATTLE_KEY('1', ANSI_1), BATTLE_KEY('2', ANSI_2), BATTLE_KEY('3', ANSI_3), BATTLE_KEY('4', ANSI_4),
        BATTLE_KEY('Q', ANSI_Q), BATTLE_KEY('W', ANSI_W), BATTLE_KEY('E', ANSI_E), BATTLE_KEY('R', ANSI_R),
    };
    static const unsigned keypad[] = {
        BATTLE_KEY(VK_NUMPAD1, ANSI_Keypad1), BATTLE_KEY(VK_NUMPAD2, ANSI_Keypad2),
        BATTLE_KEY(VK_NUMPAD3, ANSI_Keypad3), BATTLE_KEY(VK_NUMPAD4, ANSI_Keypad4),
        BATTLE_KEY(VK_NUMPAD5, ANSI_Keypad5), BATTLE_KEY(VK_NUMPAD6, ANSI_Keypad6),
        BATTLE_KEY(VK_NUMPAD7, ANSI_Keypad7), BATTLE_KEY(VK_NUMPAD8, ANSI_Keypad8),
    };
    for (int i = 0; i < 8; ++i) {
        if (key == slots[i] || key == keypad[i]) {
            *point = (BattlePoint){72, 113 + i * 71};
            return 1;
        }
    }
    switch (key) {
    case BATTLE_KEY('F', ANSI_F): *point = (BattlePoint){220, 680}; break;  /* Plant Food */
    case BATTLE_KEY('D', ANSI_D): *point = (BattlePoint){1202, 681}; break; /* shovel */
    case BATTLE_KEY('V', ANSI_V): *point = (BattlePoint){1164, 41}; break;  /* fast forward */
    case BATTLE_KEY(VK_SPACE, Space): *point = (BattlePoint){1236, 40}; break;
    default: return 0;
    }
    return 1;
}

#undef BATTLE_KEY
