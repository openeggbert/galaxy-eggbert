#pragma once

#include <GalaxyEggbert/Input/Keys.hpp>

#include <bitset>
#include <cstddef>
#include <initializer_list>
#include <vector>

namespace GalaxyEggbert::Input
{
    // The keys held down at one moment.
    class KeyboardState
    {
    public:
        KeyboardState() = default;
        KeyboardState(std::initializer_list<Key> keys)
        {
            for (const Key key : keys) Press(key);
        }

        [[nodiscard]] bool IsDown(Key key) const { return down_.test(static_cast<std::size_t>(key)); }
        void Press(Key key) { down_.set(static_cast<std::size_t>(key)); }
        void Release(Key key) { down_.reset(static_cast<std::size_t>(key)); }

        // In the order of their numbers.
        [[nodiscard]] std::vector<Key> PressedKeys() const
        {
            std::vector<Key> keys;
            for (std::size_t i = 1; i < down_.size(); ++i)
            {
                if (down_.test(i)) keys.push_back(static_cast<Key>(i));
            }
            return keys;
        }

        friend bool operator==(const KeyboardState&, const KeyboardState&) = default;

    private:
        std::bitset<256> down_;
    };

    // The mouse at one moment. The place is in the game's picture (Render/ScreenLayout.hpp), or how far
    // the mouse moved since the last look while it is captured (InputDevices::CaptureMouse).
    struct MouseState
    {
        int x = 0;
        int y = 0;
        int wheel = 0; // turned so far since the start, 120 a notch, up positive
        bool left = false;
        bool middle = false;
        bool right = false;
        bool side1 = false;
        bool side2 = false;

        friend bool operator==(const MouseState&, const MouseState&) = default;
    };

    // A finger on the screen, its place in the game's picture.
    struct Touch
    {
        int id = 0; // the same as long as the finger stays down
        float x = 0.0f;
        float y = 0.0f;
    };
}
