#include <GalaxyEggbert/Input/InputDevices.hpp>

#include <GalaxyEggbert/Platform/Window.hpp>
#include <GalaxyEggbert/Render/ScreenLayout.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace GalaxyEggbert::Input
{
    namespace
    {
        // The dead zones of Microsoft's gamepads (XInput), which the game was tuned with.
        constexpr float kLeftStickDeadZone = 7849.0f;   // of 32767
        constexpr float kRightStickDeadZone = 8689.0f;  // of 32767
        constexpr float kTriggerDeadZone = 30.0f;       // of 255

        float WithoutDeadZone(float value, float deadZone, float most)
        {
            if (std::fabs(value) <= deadZone)
            {
                return 0.0f;
            }
            const float beyond = value < 0.0f ? value + deadZone : value - deadZone;
            return std::clamp(beyond / (most - deadZone), -1.0f, 1.0f);
        }

        float StickAxis(int value, float deadZone)
        {
            // SDL counts -32768 to 32767.
            return WithoutDeadZone(static_cast<float>(std::max(value, -32767)), deadZone, 32767.0f);
        }

        // These systems report where the mouse is on the desktop, also outside the window while a button
        // is held; elsewhere only its place in the window is known.
        bool KnowsDesktopMouse()
        {
            const char* driver = SDL_GetCurrentVideoDriver();
            const std::string_view name = driver != nullptr ? driver : "";
            return name == "x11" || name == "windows" || name == "cocoa";
        }

        std::string SdlError()
        {
            return SDL_GetError();
        }
    }

    float LeftStickAxis(int value)
    {
        return StickAxis(value, kLeftStickDeadZone);
    }

    float RightStickAxis(int value)
    {
        return StickAxis(value, kRightStickDeadZone);
    }

    float TriggerAxis(int value)
    {
        const float pushed = std::clamp(static_cast<float>(value) / 32767.0f, 0.0f, 1.0f);
        return WithoutDeadZone(std::trunc(pushed * 255.0f), kTriggerDeadZone, 255.0f);
    }

    InputDevices::InputDevices(Platform::Window& window) : window_(window)
    {
        // Without these the game is still played with the keyboard.
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        SDL_InitSubSystem(SDL_INIT_SENSOR);
    }

    InputDevices::~InputDevices()
    {
        StopAccelerometer();
        for (SDL_Gamepad* gamepad : gamepads_)
        {
            SDL_CloseGamepad(gamepad);
        }
        SDL_QuitSubSystem(SDL_INIT_SENSOR);
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }

    Math::Vec2 InputDevices::ToPicture(float clientX, float clientY) const
    {
        const Platform::Window::Size client = window_.ClientSize();
        const Platform::Window::Size pixels = window_.PixelSize();
        if (client.width <= 0 || client.height <= 0)
        {
            return {clientX, clientY};
        }
        const float x = clientX * static_cast<float>(pixels.width) / static_cast<float>(client.width);
        const float y = clientY * static_cast<float>(pixels.height) / static_cast<float>(client.height);
        return Render::WindowToScreen(x, y, Render::ScreenArea(pixels.width, pixels.height));
    }

    void InputDevices::ReadText(Text text)
    {
        if (text == text_)
        {
            return;
        }
        text_ = text;
        SDL_StopTextInput(window_.Handle());
        if (text == Text::None)
        {
            return;
        }
        const SDL_PropertiesID how = SDL_CreateProperties();
        SDL_SetNumberProperty(how, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                              text == Text::Password ? SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN : SDL_TEXTINPUT_TYPE_TEXT_USERNAME);
        SDL_SetNumberProperty(how, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
        SDL_SetBooleanProperty(how, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
        SDL_StartTextInputWithProperties(window_.Handle(), how);
        SDL_DestroyProperties(how);
    }

    void InputDevices::HandleEvent(const SDL_Event& event)
    {
        switch (event.type)
        {
            case SDL_EVENT_KEY_DOWN:
            {
                if (event.key.repeat)
                {
                    break;
                }
                backButton_ |= event.key.key == SDLK_AC_BACK;
                const Key key = KeyFromSdl(event.key.key);
                if (key != Key::None && onKeyDown)
                {
                    onKeyDown(key);
                }
                break;
            }
            case SDL_EVENT_TEXT_INPUT:
                if (onText)
                {
                    onText(event.text.text);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
            {
                // A fine wheel or a touchpad turns by parts of a notch.
                const double turned = wheelCarry_ + static_cast<double>(event.wheel.y) * 120.0;
                const double whole = std::floor(turned + 0.5);
                wheelCarry_ = turned - whole;
                mouse_.wheel += static_cast<int>(whole);
                break;
            }
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            {
                const auto [finger, isNew] = fingers_.try_emplace(event.tfinger.fingerID);
                if (isNew)
                {
                    finger->second.id = nextFingerId_++;
                }
                const Platform::Window::Size client = window_.ClientSize();
                const Math::Vec2 at = ToPicture(event.tfinger.x * static_cast<float>(client.width),
                                                event.tfinger.y * static_cast<float>(client.height));
                finger->second.x = at.x;
                finger->second.y = at.y;
                everTouched_ = true;
                break;
            }
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                fingers_.erase(event.tfinger.fingerID);
                break;
            case SDL_EVENT_SENSOR_UPDATE:
                if (accelerometer_ != nullptr && event.sensor.which == SDL_GetSensorID(accelerometer_))
                {
                    const float x = event.sensor.data[0] / SDL_STANDARD_GRAVITY;
                    const float y = event.sensor.data[1] / SDL_STANDARD_GRAVITY;
                    const float z = event.sensor.data[2] / SDL_STANDARD_GRAVITY;
#if defined(__ANDROID__)
                    // The sensor stays with the device, whose long side runs across when the game is played.
                    const SDL_DisplayOrientation turned =
                        SDL_GetCurrentDisplayOrientation(SDL_GetDisplayForWindow(window_.Handle()));
                    acceleration_ = turned == SDL_ORIENTATION_LANDSCAPE_FLIPPED ? Math::Vec3{y, -x, z}
                                                                                : Math::Vec3{-y, x, z};
#else
                    acceleration_ = Math::Vec3{x, y, z};
#endif
                }
                break;
            default: break;
        }
    }

    void InputDevices::Update()
    {
        UpdateKeyboard();
        UpdateMouse();
        UpdateGamepads();
    }

    void InputDevices::UpdateKeyboard()
    {
        keyboard_ = {};
        if (std::exchange(backButton_, false))
        {
            keyboard_.Press(Key::Escape); // it may already be up again: held for one frame
        }
        // By what the keys type on the player's own keyboard, not by where they are.
        int count = 0;
        const bool* down = SDL_GetKeyboardState(&count);
        for (int scancode = 0; scancode < count; ++scancode)
        {
            if (down[scancode])
            {
                const Key key =
                    KeyFromSdl(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(scancode), SDL_KMOD_NONE, false));
                if (key != Key::None)
                {
                    keyboard_.Press(key);
                }
            }
        }
    }

    void InputDevices::UpdateMouse()
    {
        float x = 0.0f;
        float y = 0.0f;
        SDL_MouseButtonFlags buttons = SDL_GetMouseState(&x, &y);
        int windowX = 0;
        int windowY = 0;
        if (KnowsDesktopMouse() && SDL_GetWindowPosition(window_.Handle(), &windowX, &windowY))
        {
            buttons = SDL_GetGlobalMouseState(&x, &y);
            x -= static_cast<float>(windowX);
            y -= static_cast<float>(windowY);
        }
        const Math::Vec2 at = ToPicture(std::trunc(x), std::trunc(y));
        mouse_.x = static_cast<int>(at.x);
        mouse_.y = static_cast<int>(at.y);
        mouse_.left = (buttons & SDL_BUTTON_LMASK) != 0;
        mouse_.middle = (buttons & SDL_BUTTON_MMASK) != 0;
        mouse_.right = (buttons & SDL_BUTTON_RMASK) != 0;
        mouse_.side1 = (buttons & SDL_BUTTON_X1MASK) != 0;
        mouse_.side2 = (buttons & SDL_BUTTON_X2MASK) != 0;
        if (mouseCaptured_)
        {
            float dx = 0.0f;
            float dy = 0.0f;
            SDL_GetRelativeMouseState(&dx, &dy);
            movedX_ += dx;
            movedY_ += dy;
        }
    }

    MouseState InputDevices::ReadMouse()
    {
        MouseState mouse = mouse_;
        if (mouseCaptured_)
        {
            mouse.x = static_cast<int>(movedX_);
            mouse.y = static_cast<int>(movedY_);
            movedX_ -= static_cast<float>(mouse.x);
            movedY_ -= static_cast<float>(mouse.y);
        }
        return mouse;
    }

    void InputDevices::CaptureMouse(bool on)
    {
        if (on == mouseCaptured_)
        {
            return;
        }
        SDL_CaptureMouse(on);
        if (!SDL_SetWindowRelativeMouseMode(window_.Handle(), on))
        {
            SDL_CaptureMouse(false);
            return; // a display without it: the mouse stays as it is
        }
        mouseCaptured_ = on;
        SDL_GetRelativeMouseState(nullptr, nullptr); // forget how it moved until now
        movedX_ = 0.0f;
        movedY_ = 0.0f;
    }

    std::vector<Touch> InputDevices::Touches() const
    {
        std::vector<Touch> touches;
        for (const auto& [finger, touch] : fingers_)
        {
            touches.push_back(touch);
        }
        std::ranges::sort(touches, {}, &Touch::id);
        constexpr std::size_t kMost = 8;
        if (touches.size() > kMost)
        {
            touches.resize(kMost);
        }
        return touches;
    }

    bool InputDevices::HasTouchScreen() const
    {
        if (everTouched_)
        {
            return true;
        }
        int count = 0;
        SDL_free(SDL_GetTouchDevices(&count));
        return count > 0;
    }

    void InputDevices::UpdateGamepads()
    {
        std::erase_if(gamepads_,
                      [](SDL_Gamepad* gamepad)
                      {
                          if (SDL_GamepadConnected(gamepad))
                          {
                              return false;
                          }
                          SDL_CloseGamepad(gamepad);
                          return true;
                      });
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        for (int i = 0; i < count; ++i)
        {
            if (SDL_GetGamepadFromID(ids[i]) == nullptr)
            {
                if (SDL_Gamepad* gamepad = SDL_OpenGamepad(ids[i]))
                {
                    gamepads_.push_back(gamepad);
                }
            }
        }
        SDL_free(ids);

        gamepad_ = {};
        if (gamepads_.empty())
        {
            return;
        }
        SDL_Gamepad* gamepad = gamepads_.front();
        const auto axis = [&](SDL_GamepadAxis which) { return static_cast<int>(SDL_GetGamepadAxis(gamepad, which)); };
        const auto down = [&](SDL_GamepadButton which) { return SDL_GetGamepadButton(gamepad, which); };
        gamepad_.connected = true;
        // SDL's sticks count downwards.
        gamepad_.leftX = LeftStickAxis(axis(SDL_GAMEPAD_AXIS_LEFTX));
        gamepad_.leftY = LeftStickAxis(-axis(SDL_GAMEPAD_AXIS_LEFTY));
        gamepad_.rightX = RightStickAxis(axis(SDL_GAMEPAD_AXIS_RIGHTX));
        gamepad_.rightY = RightStickAxis(-axis(SDL_GAMEPAD_AXIS_RIGHTY));
        gamepad_.leftTrigger = TriggerAxis(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
        gamepad_.rightTrigger = TriggerAxis(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
        gamepad_.dpadUp = down(SDL_GAMEPAD_BUTTON_DPAD_UP);
        gamepad_.dpadDown = down(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        gamepad_.dpadLeft = down(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        gamepad_.dpadRight = down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        // By their place: the lowest button is A whatever is printed on it.
        gamepad_.a = down(SDL_GAMEPAD_BUTTON_SOUTH);
        gamepad_.b = down(SDL_GAMEPAD_BUTTON_EAST);
        gamepad_.x = down(SDL_GAMEPAD_BUTTON_WEST);
        gamepad_.y = down(SDL_GAMEPAD_BUTTON_NORTH);
        gamepad_.leftShoulder = down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        gamepad_.rightShoulder = down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        gamepad_.start = down(SDL_GAMEPAD_BUTTON_START);
        gamepad_.back = down(SDL_GAMEPAD_BUTTON_BACK);
    }

    bool InputDevices::HasAccelerometer() const
    {
#if defined(__EMSCRIPTEN__)
        // A browser says there is one on every computer and may give a phone's only after asking the
        // player: the web version has never offered it.
        return false;
#else
        int count = 0;
        SDL_SensorID* ids = SDL_GetSensors(&count);
        const bool found =
            std::any_of(ids, ids + count, [](SDL_SensorID id) { return SDL_GetSensorTypeForID(id) == SDL_SENSOR_ACCEL; });
        SDL_free(ids);
        return found;
#endif
    }

    void InputDevices::StartAccelerometer()
    {
        if (accelerometer_ != nullptr)
        {
            return;
        }
        int count = 0;
        SDL_SensorID* ids = SDL_GetSensors(&count);
        for (int i = 0; i < count && accelerometer_ == nullptr; ++i)
        {
            if (SDL_GetSensorTypeForID(ids[i]) == SDL_SENSOR_ACCEL)
            {
                accelerometer_ = SDL_OpenSensor(ids[i]);
            }
        }
        SDL_free(ids);
        if (accelerometer_ == nullptr)
        {
            throw std::runtime_error("no accelerometer: " + SdlError());
        }
    }

    void InputDevices::StopAccelerometer()
    {
        if (accelerometer_ != nullptr)
        {
            SDL_CloseSensor(accelerometer_);
            accelerometer_ = nullptr;
        }
        acceleration_.reset();
    }

    Key KeyFromSdl(SDL_Keycode key)
    {
        const auto offset = [key](SDL_Keycode first, Key firstKey)
        { return static_cast<Key>(static_cast<int>(firstKey) + static_cast<int>(key - first)); };
        if (key >= SDLK_A && key <= SDLK_Z) return offset(SDLK_A, Key::A);
        if (key >= SDLK_0 && key <= SDLK_9) return offset(SDLK_0, Key::D0);
        if (key >= SDLK_F1 && key <= SDLK_F12) return offset(SDLK_F1, Key::F1);
        if (key >= SDLK_F13 && key <= SDLK_F24) return offset(SDLK_F13, Key::F13);
        if (key >= SDLK_KP_1 && key <= SDLK_KP_9) return offset(SDLK_KP_1, Key::NumPad1);
        switch (key)
        {
            case SDLK_LEFT: return Key::Left;
            case SDLK_RIGHT: return Key::Right;
            case SDLK_UP: return Key::Up;
            case SDLK_DOWN: return Key::Down;
            case SDLK_PAGEUP: return Key::PageUp;
            case SDLK_PAGEDOWN: return Key::PageDown;
            case SDLK_HOME: return Key::Home;
            case SDLK_END: return Key::End;
            case SDLK_INSERT: return Key::Insert;
            case SDLK_DELETE: return Key::Delete;
            case SDLK_BACKSPACE: return Key::Backspace;
            case SDLK_TAB: return Key::Tab;
            case SDLK_SPACE: return Key::Space;
            case SDLK_RETURN:
            case SDLK_KP_ENTER: return Key::Enter;
            case SDLK_ESCAPE:
            case SDLK_AC_BACK: return Key::Escape; // Android's back button
            case SDLK_LCTRL: return Key::LeftControl;
            case SDLK_RCTRL: return Key::RightControl;
            case SDLK_LSHIFT: return Key::LeftShift;
            case SDLK_RSHIFT: return Key::RightShift;
            case SDLK_LALT: return Key::LeftAlt;
            case SDLK_RALT: return Key::RightAlt;
            case SDLK_LGUI: return Key::LeftWindows;
            case SDLK_RGUI: return Key::RightWindows;
            case SDLK_APPLICATION:
            case SDLK_MENU: return Key::Apps;
            case SDLK_CAPSLOCK: return Key::CapsLock;
            case SDLK_NUMLOCKCLEAR: return Key::NumLock;
            case SDLK_SCROLLLOCK: return Key::ScrollLock;
            case SDLK_PRINTSCREEN: return Key::PrintScreen;
            case SDLK_PAUSE: return Key::Pause;
            case SDLK_SLEEP: return Key::Sleep;
            case SDLK_VOLUMEUP: return Key::VolumeUp;
            case SDLK_VOLUMEDOWN: return Key::VolumeDown;
            case SDLK_KP_0: return Key::NumPad0;
            case SDLK_KP_MULTIPLY: return Key::Multiply;
            case SDLK_KP_PLUS: return Key::Add;
            case SDLK_KP_MINUS: return Key::Subtract;
            case SDLK_KP_DECIMAL: return Key::Decimal;
            case SDLK_KP_DIVIDE: return Key::Divide;
            case SDLK_KP_CLEAR: return Key::Clear;
            case SDLK_KP_PERIOD:
            case SDLK_PERIOD: return Key::Period;
            case SDLK_SEMICOLON:
            case 0x00F8: return Key::Semicolon; // "ø" on a Norwegian keyboard
            case SDLK_EQUALS:
            case SDLK_PLUS: return Key::Equals; // "+" is a key of its own on many European keyboards
            case SDLK_COMMA: return Key::Comma;
            case SDLK_MINUS: return Key::Minus;
            case SDLK_SLASH: return Key::Slash;
            case SDLK_GRAVE:
            case 0x00B2: return Key::Backquote; // "²" on a French keyboard
            case SDLK_LEFTBRACKET: return Key::LeftBracket;
            case SDLK_RIGHTBRACKET: return Key::RightBracket;
            case SDLK_BACKSLASH:
            case SDLK_PIPE: return Key::Backslash;
            case SDLK_APOSTROPHE:
            case 0x00E6: return Key::Quote; // "æ" on a Norwegian keyboard
            default: return Key::None;
        }
    }
}
