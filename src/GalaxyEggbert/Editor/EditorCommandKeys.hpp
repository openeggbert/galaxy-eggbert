#pragma once

#include <GalaxyEggbert/Input/State.hpp>
#include <deque>

namespace GalaxyEggbert::Editor
{
    // Retain native variant/turn commands between updates, in arrival order.
    // Separate queued presses with a release tick for the editor's edge handling.
    class EditorCommandKeys
    {
    public:
        void Record(Input::Key key)
        {
            using Input::Key;
            if ((key == Key::V || key == Key::O || key == Key::Delete || key == Key::Backspace) && pending_.size() < 256) pending_.push_back(key);
        }
        void Reset() noexcept { pending_.clear(); releaseNext_ = true; }

        [[nodiscard]] Input::KeyboardState Next(
            const Input::KeyboardState& physical)
        {
            using namespace Input;
            KeyboardState keys = physical;
            keys.Release(Key::V);
            keys.Release(Key::O);
            keys.Release(Key::Delete);
            keys.Release(Key::Backspace);
            if (releaseNext_) releaseNext_ = false;
            else if (!pending_.empty())
            {
                keys.Press(pending_.front());
                pending_.pop_front();
                releaseNext_ = true;
            }
            return keys;
        }

    private:
        std::deque<Input::Key> pending_;
        bool releaseNext_ = false;
    };
}
