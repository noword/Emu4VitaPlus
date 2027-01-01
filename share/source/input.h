#pragma once
#include <stdint.h>
#include <atomic>
#include <functional>
#include <vector>
#include <stack>
#include <psp2/ctrl.h>
#include "rect.h"
#include "touch.h"

const uint32_t SCE_CTRL_LSTICK_UP = 0x00400000;
const uint32_t SCE_CTRL_LSTICK_RIGHT = 0x00800000;
const uint32_t SCE_CTRL_LSTICK_DOWN = 0x01000000;
const uint32_t SCE_CTRL_LSTICK_LEFT = 0x02000000;
const uint32_t SCE_CTRL_RSTICK_UP = 0x04000000;
const uint32_t SCE_CTRL_RSTICK_RIGHT = 0x08000000;
const uint32_t SCE_CTRL_RSTICK_DOWN = 0x10000000;
const uint32_t SCE_CTRL_RSTICK_LEFT = 0x20000000;

// Virtual keys made from taps on the front touch screen, so that they can be bound as hotkeys.
// sceCtrl does not report these bits to applications, and Input::Poll clears them from the real buttons.
const uint32_t SCE_CTRL_TOUCH_TOP_LEFT = 0x00020000;
const uint32_t SCE_CTRL_TOUCH_TOP_RIGHT = 0x00040000;
const uint32_t SCE_CTRL_TOUCH_BOTTOM_LEFT = 0x00100000;
const uint32_t SCE_CTRL_TOUCH_BOTTOM_RIGHT = 0x00200000;
const uint32_t SCE_CTRL_TOUCH_TWO_FINGERS = 0x40000000;
const uint32_t SCE_CTRL_TOUCH_KEYS = SCE_CTRL_TOUCH_TOP_LEFT |
                                     SCE_CTRL_TOUCH_TOP_RIGHT |
                                     SCE_CTRL_TOUCH_BOTTOM_LEFT |
                                     SCE_CTRL_TOUCH_BOTTOM_RIGHT |
                                     SCE_CTRL_TOUCH_TWO_FINGERS;

// ds34vita reports a press of the DualShock 4 touchpad with this bit (Ext2 reads only).
// It is the same value as SCE_CTRL_RSTICK_UP, so Input::Poll takes it out of the real buttons before it adds the stick keys.
const uint32_t SCE_CTRL_DS4_TOUCHPAD = 0x04000000;

// from https://shinmera.github.io/promptfont/
#define BUTTON_LEFT "↞"
#define BUTTON_UP "↟"
#define BUTTON_RIGHT "↠"
#define BUTTON_DOWN "↡"
#define BUTTON_A "⇓"
#define BUTTON_B "⇒"
#define BUTTON_X "⇐"
#define BUTTON_Y "⇑"
#define BUTTON_L "↜"
#define BUTTON_R "↝"
#define BUTTON_L1 "↰"
#define BUTTON_R1 "↱"
#define BUTTON_L2 "↲"
#define BUTTON_R2 "↳"
#define BUTTON_L3 "⇋"
#define BUTTON_R3 "⇌"
#define BUTTON_SELECT "⇷"
#define BUTTON_START "⇸"
#define BUTTON_HOME ""
#define BUTTON_LEFT_ANALOG_LEFT "↼"
#define BUTTON_LEFT_ANALOG_UP "↾"
#define BUTTON_LEFT_ANALOG_RIGHT "⇀"
#define BUTTON_LEFT_ANALOG_DOWN "⇂"
#define BUTTON_RIGHT_ANALOG_LEFT "↽"
#define BUTTON_RIGHT_ANALOG_UP "↿"
#define BUTTON_RIGHT_ANALOG_RIGHT "⇁"
#define BUTTON_RIGHT_ANALOG_DOWN "⇃"
#define BUTTON_CROSS "⇣"
#define BUTTON_CIRCLE "⇢"
#define BUTTON_SQUARE "⇠"
#define BUTTON_TRIANGLE "⇡"
#define BUTTON_RIGHT_ANALOG_LEFT_RIGHT "⇆"
#define BUTTON_LEFT_DOWN "↴"
#define BUTTON_RIGHT_UP "↵"
#define BUTTON_RIGHT_DOWN "⇞"
#define BUTTON_LEFT_UP "⇟"
#define BUTTON_EMPTY_DPAD "⇎"

#define DEFAULT_TURBO_START_TIME 100000ull
#define DEFAULT_TURBO_INTERVAL 50000ull

#define TEST_KEY(KEY, KEYS) (((KEY) & (KEYS)) == (KEY))
#define ANALOG_PSV_TO_RETRO(X) (-32767 + ((int32_t)(X) * 65534) / 255)

extern uint32_t EnterButton;
#define CancelButton (EnterButton == SCE_CTRL_CIRCLE ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE)

extern void SwapEnterButton(bool swap);

namespace Emu4VitaPlus
{
    class Input;
}

using InputFunc = std::function<void(Emu4VitaPlus::Input *)>;

struct KeyBinding
{
    uint32_t key;
    InputFunc func;
};

struct AnalogAxis
{
    uint8_t x;
    uint8_t y;
};

struct TurboKeyState
{
    bool down;
    uint64_t next_change_state_time;
};

struct TouchTapState
{
    bool tracking;
    bool wait_release;
    bool moved;
    uint8_t max_fingers;
    bool need_press;
    bool pressed;
    Emu4VitaPlus::TouchAxis start;
    uint64_t start_time;
};

namespace Emu4VitaPlus
{
    class Input
    {
    public:
        Input();
        virtual ~Input();

        void SetKeyUpCallback(uint32_t key, InputFunc func);
        void SetKeyDownCallback(uint32_t key, InputFunc func, bool turbo = false);

        void UnsetKeyUpCallback(uint32_t key);
        void UnsetKeyDownCallback(uint32_t key);

        void SetTurbo(uint32_t key);
        void UnsetTurbo(uint32_t key);

        void SetTurboInterval(uint64_t turbo_start = DEFAULT_TURBO_START_TIME, uint64_t turbo_interval = DEFAULT_TURBO_INTERVAL);

        void Poll(const bool waiting = false);

        void Reset();
        void ClearCallbacks();

        const uint32_t &GetKeyStates() const { return _last_key; };

        const AnalogAxis &GetLeftAnalogAxis() const { return _left_analog; };
        const AnalogAxis &GetRightAnalogAxis() const { return _right_analog; };

        const int16_t GetMapedLeftAnalogX() const { return _analog_map_table[_left_analog.x]; };
        const int16_t GetMapedLeftAnalogY() const { return _analog_map_table[_left_analog.y]; };
        const int16_t GetReverseMapedLeftAnalogY() const { return _analog_map_table[0xff - _left_analog.y]; };

        const int16_t GetMapedRightAnalogX() const { return _analog_map_table[_right_analog.x]; };
        const int16_t GetMapedRightAnalogY() const { return _analog_map_table[_right_analog.y]; };
        const int16_t GetReverseMapedRightAnalogY() const { return _analog_map_table[0xff - _right_analog.y]; };

        void PushCallbacks();
        void PopCallbacks();

        Touch *GetFrontTouch() { return &_front_touch; };
        Touch *GetRearTouch() { return &_rear_touch; };

        // Report taps on the front touch screen as SCE_CTRL_TOUCH_* keys.
        // After it is enabled, a touch that is already on the screen is ignored until all fingers are lifted.
        void SetTouchKeysEnabled(bool enabled)
        {
            _touch_keys_enabled.store(enabled, std::memory_order_relaxed);
            _touch_keys_reset.store(true, std::memory_order_release);
        };

        // While a DualShock 4 is in use, report a tap only if its touchpad was pressed during the touch.
        // Plugins such as ds4vita pass a finger on the touchpad as a touch on the front screen, so a light touch would be a tap.
        // The press is reported only by plugins that report SCE_CTRL_DS4_TOUCHPAD, such as ds34vita.
        // A touch on the Vita's own screen cannot be told apart from one on the touchpad,
        // so the DualShock 4 is in use only from a press of one of its buttons until a press of one of the Vita's (see _UpdateDs4InUse).
        void SetTouchpadPressRequired(bool required) { _touchpad_press_required.store(required, std::memory_order_relaxed); };

    protected:
        std::vector<KeyBinding> _key_up_callbacks;
        std::vector<KeyBinding> _key_down_callbacks;

        TurboKeyState _turbo_key_states[32];
        uint32_t _last_key;
        uint32_t _current_hotkey;
        uint32_t _turbo_key;
        uint64_t _turbo_start_ms;
        uint64_t _turbo_interval_ms;

        bool _enable_key_up;
        AnalogAxis _left_analog;
        AnalogAxis _right_analog;
        // map to retro's analog
        // -0x7fff to 0x7fff
        static const int16_t _analog_map_table[0x100];

        Touch _front_touch{SCE_TOUCH_PORT_FRONT};
        Touch _rear_touch{SCE_TOUCH_PORT_BACK};

        std::stack<std::vector<KeyBinding>> _callback_stack;

        std::atomic<bool> _touch_keys_enabled{false};
        std::atomic<bool> _touch_keys_reset{false};
        std::atomic<bool> _touchpad_press_required{false};
        TouchTapState _touch_tap{};

        // shared by all inputs, so that the menu and the game agree on the device in use
        static std::atomic<bool> _ds4_in_use;
        static std::atomic<bool> _ds4_connected;
        static std::atomic<uint64_t> _ds4_check_time;
        uint32_t _last_own_buttons{0};
        uint32_t _last_own_held{0};
        uint32_t _last_ds4_buttons{0};

        uint32_t _ProcTurbo(uint32_t key);
        void _UpdateDs4InUse(uint32_t buttons);
        uint32_t _ProcTouchKeys(bool touchpad_pressed);
        virtual void _ProcCallbacks(uint32_t key);
    };
}