#pragma once

namespace GalaxyEggbert::Input
{
    // The keys the game knows. The numbers are written into recorded demos and resume files: never
    // change one. (They are Windows' virtual key codes.)
    enum class Key : int
    {
        None = 0,
        Backspace = 8, Tab = 9, Enter = 13, Pause = 19, CapsLock = 20, Escape = 27, Space = 32,
        PageUp = 33, PageDown = 34, End = 35, Home = 36, Left = 37, Up = 38, Right = 39, Down = 40,
        PrintScreen = 44, Insert = 45, Delete = 46,
        D0 = 48, D1, D2, D3, D4, D5, D6, D7, D8, D9, // the digits above the letters
        A = 65, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        LeftWindows = 91, RightWindows = 92, Apps = 93, Sleep = 95,
        NumPad0 = 96, NumPad1, NumPad2, NumPad3, NumPad4, NumPad5, NumPad6, NumPad7, NumPad8, NumPad9,
        Multiply = 106, Add = 107, Subtract = 109, Decimal = 110, Divide = 111, // of the number pad
        F1 = 112, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
        F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,
        NumLock = 144, ScrollLock = 145,
        LeftShift = 160, RightShift = 161, LeftControl = 162, RightControl = 163, LeftAlt = 164, RightAlt = 165,
        VolumeDown = 174, VolumeUp = 175,
        // By what they type on an English (US) keyboard.
        Semicolon = 186, Equals = 187, Comma = 188, Minus = 189, Period = 190, Slash = 191, Backquote = 192,
        LeftBracket = 219, Backslash = 220, RightBracket = 221, Quote = 222,
        Clear = 254,
    };
}
