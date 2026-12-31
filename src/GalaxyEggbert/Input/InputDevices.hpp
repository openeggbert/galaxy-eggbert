#pragma once

#include <GalaxyEggbert/Game/GamepadInput.hpp>
#include <GalaxyEggbert/Input/State.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

#include <SDL3/SDL_events.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace GalaxyEggbert::Platform
{
    class Window;
}

namespace GalaxyEggbert::Input
{
    // The keyboard, mouse, touch screen, gamepads and the tilt sensor, as SDL reports them. App hands it
    // every event and calls Update() once a frame; what it answers holds until the next Update().
    class InputDevices
    {
    public:
        explicit InputDevices(Platform::Window& window);
        ~InputDevices();
        InputDevices(const InputDevices&) = delete;
        InputDevices& operator=(const InputDevices&) = delete;

        void HandleEvent(const SDL_Event& event);
        void Update();

        // Called for each key as it goes down, not when it repeats: a press shorter than a frame is not
        // missed. Keyboard() still answers as before the press.
        std::function<void(Key)> onKeyDown;

        // What is typed, as the keyboard's layout and the system make it of the keys, in UTF-8. Only while
        // it is read: the keys come as ever beside it. A system without a keyboard shows its own on the screen.
        enum class Text : std::uint8_t { None, Name, Password };
        void ReadText(Text text);
        std::function<void(std::string_view)> onText;

        [[nodiscard]] const KeyboardState& Keyboard() const noexcept { return keyboard_; }

        // While the mouse is captured each call answers how far it moved since the call before.
        [[nodiscard]] MouseState ReadMouse();
        // Hides the mouse and keeps it in the window: turning the view by moving it.
        void CaptureMouse(bool on);

        // The fingers down now, in the order they came, 8 at the most.
        [[nodiscard]] std::vector<Touch> Touches() const;
        // Whether there is a touch screen, so that the controls on the screen are drawn.
        [[nodiscard]] bool HasTouchScreen() const;

        // The first gamepad; not connected when there is none.
        [[nodiscard]] const Game::GamepadFrame& Gamepad() const noexcept { return gamepad_; }

        [[nodiscard]] bool HasAccelerometer() const;
        // Throws std::runtime_error when the sensor cannot be read.
        void StartAccelerometer();
        void StopAccelerometer();
        // In g, 1 being the Earth's pull. x to the device's right, y up along its long side, z out of the
        // screen; on Android as the screen is turned (landscape). Empty until the first reading comes.
        [[nodiscard]] const std::optional<Math::Vec3>& Acceleration() const noexcept { return acceleration_; }

    private:
        void UpdateKeyboard();
        void UpdateMouse();
        void UpdateGamepads();
        [[nodiscard]] Math::Vec2 ToPicture(float clientX, float clientY) const;

        Platform::Window& window_;

        KeyboardState keyboard_;
        Text text_ = Text::None;
        bool backButton_ = false; // Android's or a browser's, pressed since the last Update()

        MouseState mouse_;
        double wheelCarry_ = 0.0; // the part of a step still missing
        bool mouseCaptured_ = false;
        float movedX_ = 0.0f;
        float movedY_ = 0.0f;

        std::map<SDL_FingerID, Touch> fingers_;
        int nextFingerId_ = 1;
        bool everTouched_ = false; // some systems report the touch screen only then

        // Those open, null for a free place. A new one gets the first free place and the first one plays: the
        // player's own, pulled out and put in again, plays again although another is connected.
        std::array<SDL_Gamepad*, 4> gamepads_{};
        Game::GamepadFrame gamepad_;

        SDL_Sensor* accelerometer_ = nullptr;
        std::optional<Math::Vec3> acceleration_;
    };

    // The game's key for SDL's, Key::None for one the game does not know.
    [[nodiscard]] Key KeyFromSdl(SDL_Keycode key);

    // How far a stick or a trigger is pushed, -1 to 1 or 0 to 1, from SDL's number. Its rest is not quite
    // 0 on a real gamepad: a part around it ("dead zone") counts as 0 and the rest starts from there.
    [[nodiscard]] float LeftStickAxis(int value);
    [[nodiscard]] float RightStickAxis(int value);
    [[nodiscard]] float TriggerAxis(int value);
}
