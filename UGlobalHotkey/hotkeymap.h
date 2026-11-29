#include <QtCore>

#if defined(Q_OS_WIN)
inline size_t QtKeyToWin(size_t key) {
    // TODO: other maping or full keys list

    if (key >= 0x01000030 && key <= 0x01000047) {
        return VK_F1 + (key - Qt::Key_F1);
    }

    return key;
}
#elif defined(Q_OS_LINUX) && !defined(UGLOBALHOTKEY_NO_X11)

#include "ukeysequence.h"
#include <xcb/xcb.h>

struct UKeyData {
    int key;
    int mods;
};

// X11 keysyms of the keys that have no character. The values are part of the
// X protocol; they are spelled out here to not need the Xlib headers for them.
static const struct { int qt; int keysym; } U_SPECIAL_KEYS[] = {
    { Qt::Key_Escape,    0xff1b },
    { Qt::Key_Tab,       0xff09 },
    { Qt::Key_Backspace, 0xff08 },
    { Qt::Key_Return,    0xff0d },
    { Qt::Key_Enter,     0xff8d },
    { Qt::Key_Insert,    0xff63 },
    { Qt::Key_Delete,    0xffff },
    { Qt::Key_Pause,     0xff13 },
    { Qt::Key_Print,     0xff61 },
    { Qt::Key_Home,      0xff50 },
    { Qt::Key_End,       0xff57 },
    { Qt::Key_Left,      0xff51 },
    { Qt::Key_Up,        0xff52 },
    { Qt::Key_Right,     0xff53 },
    { Qt::Key_Down,      0xff54 },
    { Qt::Key_PageUp,    0xff55 },
    { Qt::Key_PageDown,  0xff56 },
    { Qt::Key_ScrollLock, 0xff14 },
    { Qt::Key_Menu,      0xff67 },
};

inline UKeyData QtKeyToLinux(const UKeySequence &keySeq)
{
    UKeyData data = {0, 0};

    auto key = keySeq.GetSimpleKeys();
    if (key.size() > 0)
        data.key = key[0];
    else
        throw UException("Invalid hotkey");

    // Key conversion
    // Qt's F keys need conversion
    if (data.key >= Qt::Key_F1 && data.key <= Qt::Key_F35) {
        const int XK_F1_VALUE = 0xffbe;
        data.key = XK_F1_VALUE + (data.key - Qt::Key_F1);
    } else if (data.key >= Qt::Key_A && data.key <= Qt::Key_Z) {
        // Qt names letter keys by the capital, X11 has the key produce the
        // small letter
        data.key += 'a' - 'A';
    } else if (data.key >= Qt::Key_Space && data.key <= Qt::Key_QuoteLeft) {
        // conversion is not necessary, if the value in the range Qt::Key_Space - Qt::Key_QuoteLeft
    } else {
        bool found = false;
        for (const auto &special : U_SPECIAL_KEYS) {
            if (special.qt == data.key) {
                data.key = special.keysym;
                found = true;
                break;
            }
        }
        if (!found) {
            throw UException("Invalid hotkey: key conversion is not defined");
        }
    }

    // Modifiers conversion
    auto mods = keySeq.GetModifiers();

    for (auto i : mods) {
        if (i == Qt::Key_Shift)
            data.mods |= XCB_MOD_MASK_SHIFT;
        else if (i == Qt::Key_Control)
            data.mods |= XCB_MOD_MASK_CONTROL;
        else if (i == Qt::Key_Alt)
            data.mods |= XCB_MOD_MASK_1;
        else if (i == Qt::Key_Meta)
            data.mods |= XCB_MOD_MASK_4; // !
    }

    return data;
}
#elif defined(Q_OS_MAC)

#include "ukeysequence.h"
#include <Carbon/Carbon.h>
#include <unordered_map>

struct UKeyData {
    uint32_t key;
    uint32_t mods;
};

static std::unordered_map<uint32_t, uint32_t> KEY_MAP = {
    {Qt::Key_A, kVK_ANSI_A},
    {Qt::Key_B, kVK_ANSI_B},
    {Qt::Key_C, kVK_ANSI_C},
    {Qt::Key_D, kVK_ANSI_D},
    {Qt::Key_E, kVK_ANSI_E},
    {Qt::Key_F, kVK_ANSI_F},
    {Qt::Key_G, kVK_ANSI_G},
    {Qt::Key_H, kVK_ANSI_H},
    {Qt::Key_I, kVK_ANSI_I},
    {Qt::Key_J, kVK_ANSI_J},
    {Qt::Key_K, kVK_ANSI_K},
    {Qt::Key_L, kVK_ANSI_L},
    {Qt::Key_M, kVK_ANSI_M},
    {Qt::Key_N, kVK_ANSI_N},
    {Qt::Key_O, kVK_ANSI_O},
    {Qt::Key_P, kVK_ANSI_P},
    {Qt::Key_Q, kVK_ANSI_Q},
    {Qt::Key_R, kVK_ANSI_R},
    {Qt::Key_S, kVK_ANSI_S},
    {Qt::Key_T, kVK_ANSI_T},
    {Qt::Key_U, kVK_ANSI_U},
    {Qt::Key_V, kVK_ANSI_V},
    {Qt::Key_W, kVK_ANSI_W},
    {Qt::Key_X, kVK_ANSI_X},
    {Qt::Key_Y, kVK_ANSI_Y},
    {Qt::Key_Z, kVK_ANSI_Z},
    {Qt::Key_0, kVK_ANSI_0},
    {Qt::Key_1, kVK_ANSI_1},
    {Qt::Key_2, kVK_ANSI_2},
    {Qt::Key_3, kVK_ANSI_3},
    {Qt::Key_4, kVK_ANSI_4},
    {Qt::Key_5, kVK_ANSI_5},
    {Qt::Key_6, kVK_ANSI_6},
    {Qt::Key_7, kVK_ANSI_7},
    {Qt::Key_8, kVK_ANSI_8},
    {Qt::Key_9, kVK_ANSI_9},
    {Qt::Key_F1, kVK_F1},
    {Qt::Key_F2, kVK_F2},
    {Qt::Key_F3, kVK_F3},
    {Qt::Key_F4, kVK_F4},
    {Qt::Key_F5, kVK_F5},
    {Qt::Key_F6, kVK_F6},
    {Qt::Key_F7, kVK_F7},
    {Qt::Key_F8, kVK_F8},
    {Qt::Key_F9, kVK_F9},
    {Qt::Key_F10, kVK_F10},
    {Qt::Key_F11, kVK_F11},
    {Qt::Key_F12, kVK_F12},
    {Qt::Key_F13, kVK_F13},
    {Qt::Key_F14, kVK_F14},
};

static std::unordered_map<uint32_t, uint32_t> MOD_MAP = {
    {Qt::Key_Shift, shiftKey},
    {Qt::Key_Alt, optionKey},
    {Qt::Key_Control, controlKey},
    {Qt::Key_Option, optionKey},
    {Qt::Key_Meta, cmdKey},
};

inline UKeyData QtKeyToMac(const UKeySequence &keySeq) {
    UKeyData data = {0, 0};
    auto key = keySeq.GetSimpleKeys();
    auto mods = keySeq.GetModifiers();
    if (key.size() == 1 && KEY_MAP.find(key[0]) != KEY_MAP.end())
        data.key = KEY_MAP[key[0]];
    else
        throw UException("Invalid hotkey");
    for (auto&& mod: mods) {
        if (MOD_MAP.find(mod) == MOD_MAP.end())
            throw UException("Invalid hotkey");
        data.mods += MOD_MAP[mod];
    }
    return data;
}

#endif
