#pragma once

#include <GalaxyEggbert/Game/FocusNavigator.hpp>
#include <GalaxyEggbert/Input/State.hpp>

#include <algorithm>
#include <deque>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace GalaxyEggbert::Game
{
    // Mobile MODERN InputPad.cpp:274-330,456-575 supplies the behavior, not copied code.
    // Galaxy's owner: centre circle, radius 11% of the smaller side, kHoldTicks recorded ticks.
    // Keys fire on a fresh press, never on drag/release/repeat. The opening press is consumed.
    class CheatKeyboard
    {
    public:
        using Key = Input::Key;
        using KeyboardState = Input::KeyboardState;
        static constexpr Key kHoldKey = Key::Backslash; // LT; unused by play, menus and demo filters
        static constexpr int kHoldTicks = 60; // one second (the owner, 2026-11-13; was two)
        struct Pointer { int id; float x, y; bool claimed = false; }; // active only; mouse id -2
        struct KeyCap { Key code; QuadBatch::Rect rect; };
        struct Output { bool capture = false; Key key = Key::None; };

        void Layout(int w, int h)
        {
            keys_.clear();
            const float gap = std::max(2.0f, std::min(w, h) / 120.0f);
            const float unit = (w - 2.0f * gap) / 10.0f;
            const float height = std::min(unit - gap, h * 0.125f); // >=43px at 800x360
            const auto key = [&](Key code, float col, int row, float units = 1.0f) {
                const float x = gap + col * unit, y = gap + row * (height + gap);
                keys_.push_back({code, {x,y,x + units * unit - gap,y + height}});
            };
            // The top row in the keys' own order (the owner, 2026-11-13): F1 (controls help), F3 (first/
            // third person), F4-F8 (speeds), Tab (slower), F2 (the `step` cheat's key, 2026-11-14, in what
            // was the gap), F12 (cheat menu) at the right as in the original. The close key (Key::None)
            // is two units wide with a word (Cancel), never a lone "X" that reads as the letter X, at the
            // end of the bottom row (the top row is full).
            const Key top[] = {Key::F1, Key::F3, Key::F4, Key::F5, Key::F6, Key::F7, Key::F8, Key::Tab,
                                Key::F2};
            for (int col = 0; col < int(std::size(top)); ++col) key(top[col], float(col), 0);
            key(Key::F12,9,0);
            const char* rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
            for (int row = 0; row < 3; ++row)
                for (int col = 0; rows[row][col]; ++col)
                    key(static_cast<Key>(int(Key::A) + rows[row][col] - 'a'), col + row * 0.5f, row + 1);
            key(Key::None,8,3,2.0f);
        }
        [[nodiscard]] const std::vector<KeyCap>& KeysOnScreen() const { return keys_; }
        [[nodiscard]] bool Visible() const { return visible_; }
        [[nodiscard]] int Focused() const { return focus_.Focused(); }
        [[nodiscard]] int KeyAt(float x, float y) const
        {
            for (std::size_t i = 0; i < keys_.size(); ++i)
            {
                const auto& r = keys_[i].rect;
                if (x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1) return int(i);
            }
            return -1;
        }
        void Close() { visible_ = false; focus_.Reset(); }
        void Reset() { *this = CheatKeyboard{}; }

        Output Update(bool allowed, int w, int h, const KeyboardState& keyboard,
                      const std::vector<Pointer>& pointers)
        {
            Layout(w,h);
            Output out;
            out.capture = visible_;
            unsigned now = 0;
            const Key nav[] = {Key::Up,Key::Down,Key::Left,Key::Right,Key::Enter,Key::LeftControl,
                                Key::Space,Key::Escape,kHoldKey};
            for (unsigned i = 0; i < std::size(nav); ++i) if (keyboard.IsDown(nav[i])) now |= 1u << i;
            const unsigned pressed = now & ~previousKeys_;
            previousKeys_ = now;
            if (!allowed) { Close(); pendingKeys_.clear(); }
            const bool wasVisible = visible_;
            const bool hold = keyboard.IsDown(kHoldKey);
            if (!hold) { triggerTicks_ = 0; triggerConsumed_ = false; }
            else if (!allowed) { triggerTicks_ = 0; triggerConsumed_ = true; }
            else if (!triggerConsumed_ && ++triggerTicks_ >= kHoldTicks)
            {
                triggerConsumed_ = true;
                if (visible_) Close(); else visible_ = true;
            }
            std::set<int> seen;
            for (const auto& p : pointers)
            {
                seen.insert(p.id);
                auto [it, fresh] = pointers_.try_emplace(p.id, Hold{});
                auto& state = it->second;
                const float dx = p.x - w * 0.5f, dy = p.y - h * 0.5f;
                const float radius = std::min(w,h) * 0.11f;
                if (!allowed || p.claimed || dx*dx + dy*dy > radius*radius || wasVisible)
                { state.blocked = true; state.ticks = 0; }
                if (!visible_ && !state.blocked && ++state.ticks >= kHoldTicks)
                {
                    visible_ = true;
                    state.blocked = true;
                }
                if (wasVisible && fresh && allowed)
                {
                    const int at = KeyAt(p.x,p.y);
                    if (at >= 0) Fire(at);
                }
            }
            for (auto it = pointers_.begin(); it != pointers_.end();)
                if (!seen.contains(it->first)) it = pointers_.erase(it); else ++it;
            if (wasVisible && allowed)
            {
                if ((pressed & ((1u << 6) | (1u << 7))) != 0) Close(); // B/X, Escape/Pause
                else if (visible_)
                {
                    std::vector<QuadBatch::Rect> rects;
                    for (const auto& k : keys_) rects.push_back(k.rect);
                    FocusNavigator::Input in;
                    in.up = pressed & 1u; in.down = pressed & 2u;
                    in.left = pressed & 4u; in.right = pressed & 8u;
                    in.confirm = pressed & ((1u << 4) | (1u << 5)); // Enter/A
                    in.pointer = !pointers.empty();
                    const auto focus = focus_.Update(rects,in);
                    if (focus.pressed) Fire(focus.focused);
                }
            }
            if (allowed && !pendingKeys_.empty())
            {
                out.key = pendingKeys_.front();
                pendingKeys_.pop_front();
            }
            out.capture = out.capture || visible_;
            // Retain suppression through release after closing (A must not become a jump).
            if (out.capture) suppressed_ |= now & 0x7fu;
            suppressed_ &= now;
            return out;
        }

        // Merge simultaneous physical and screen letters without dropping either or changing order.
        // Physical event order is already recorded. Snapshot devices retain their rising-edge order.
        int OrderedLetter(int physical, Key virtualKey, const KeyboardState& keyboard)
        {
            unsigned letters = 0;
            for (int i = 0; i < 26; ++i)
                if (keyboard.IsDown(static_cast<Key>(int(Key::A) + i))) letters |= 1u << i;
            const unsigned rising = letters & ~physicalLetters_;
            physicalLetters_ = letters;
            const bool virtualLetter = int(virtualKey) >= int(Key::A) && int(virtualKey) <= int(Key::Z);
            if (pendingLetters_.empty() && !virtualLetter) return physical;
            if (physical > 0) pendingLetters_.push_back(physical);
            else if (physical < 0)
                for (int i = 0; i < 26; ++i) if (rising & (1u << i)) pendingLetters_.push_back('a' + i);
            if (virtualLetter) pendingLetters_.push_back('a' + int(virtualKey) - int(Key::A));
            const int letter = pendingLetters_.empty() ? 0 : pendingLetters_.front();
            if (!pendingLetters_.empty()) pendingLetters_.pop_front();
            return letter;
        }

        [[nodiscard]] KeyboardState FilterGameplay(const KeyboardState& keyboard) const
        {
            KeyboardState result = keyboard;
            const Key nav[] = {Key::Up,Key::Down,Key::Left,Key::Right,Key::Enter,Key::LeftControl,Key::Space};
            for (unsigned i = 0; i < std::size(nav); ++i)
                if (visible_ || (suppressed_ & (1u << i))) result.Release(nav[i]);
            return result;
        }
        [[nodiscard]] std::string StateSignature() const
        {
            std::ostringstream out;
            for (const auto key : pendingKeys_) out << int(key) << ',';
            out << '|';
            out << physicalLetters_ << ':';
            for (const auto letter : pendingLetters_) out << letter << ',';
            out << '|';
            out << visible_ << ' ' << triggerTicks_ << ' ' << triggerConsumed_ << ' ' << previousKeys_ << ' ' << suppressed_;
            for (const auto& [id, hold] : pointers_) out << ' ' << id << ':' << hold.ticks << ':' << hold.blocked;
            out << '|' << focus_.StateSignature();
            return out.str();
        }

    private:
        struct Hold { int ticks = 0; bool blocked = false; };
        void Fire(int at)
        {
            const auto code = keys_[at].code;
            if (code == Key::None || code == Key::F12) Close();
            if (code != Key::None) pendingKeys_.push_back(code);
        }
        bool visible_ = false, triggerConsumed_ = false;
        int triggerTicks_ = 0;
        unsigned physicalLetters_ = 0;
        std::deque<int> pendingLetters_;
        std::deque<Key> pendingKeys_;
        unsigned previousKeys_ = 0, suppressed_ = 0;
        std::map<int,Hold> pointers_;
        std::vector<KeyCap> keys_;
        FocusNavigator focus_;
    };
}
