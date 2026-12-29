#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/system_param.h>
#include <stdlib.h>
#include <string.h>
#include "input.h"
#include "log.h"

#define N_CTRL_PORTS 4
#define ANALOG_CENTER 128
#define ANALOG_THRESHOLD 64

// a touch longer than this is not a tap (microseconds)
#define TOUCH_TAP_MAX_TIME 600000ull
// a finger that moves farther than this is not a tap (touch state units, half of the panel resolution)
#define TOUCH_TAP_MAX_MOVE 32
// how often to look for a DualShock 4 while the touchpad press is required (microseconds)
#define DS4_CHECK_INTERVAL 1000000ull

uint32_t EnterButton = SCE_CTRL_CROSS;

std::atomic<bool> Emu4VitaPlus::Input::_ds4_in_use{false};
std::atomic<bool> Emu4VitaPlus::Input::_ds4_connected{false};
std::atomic<uint64_t> Emu4VitaPlus::Input::_ds4_check_time{0};

const int16_t Emu4VitaPlus::Input::_analog_map_table[0x100] = {
    -32767, -32510, -32253, -31996, -31739, -31482, -31225, -30968, -30711, -30454, -30197, -29940, -29683, -29426, -29169, -28912,
    -28655, -28398, -28141, -27884, -27627, -27370, -27113, -26856, -26599, -26342, -26085, -25828, -25571, -25314, -25057, -24800,
    -24543, -24286, -24029, -23772, -23515, -23258, -23001, -22744, -22487, -22230, -21973, -21716, -21459, -21202, -20945, -20688,
    -20431, -20174, -19917, -19660, -19403, -19146, -18889, -18632, -18375, -18118, -17861, -17604, -17347, -17090, -16833, -16576,
    -16319, -16062, -15805, -15548, -15291, -15034, -14777, -14520, -14263, -14006, -13749, -13492, -13235, -12978, -12721, -12464,
    -12207, -11950, -11693, -11436, -11179, -10922, -10665, -10408, -10151, -9894, -9637, -9380, -9123, -8866, -8609, -8352,
    -8095, -7838, -7581, -7324, -7067, -6810, -6553, -6296, -6039, -5782, -5525, -5268, -5011, -4754, -4497, -4240,
    -3983, -3726, -3469, -3212, -2955, -2698, -2441, -2184, -1927, -1670, -1413, -1156, -899, -642, -385, -128,
    128, 385, 642, 899, 1156, 1413, 1670, 1927, 2184, 2441, 2698, 2955, 3212, 3469, 3726, 3983,
    4240, 4497, 4754, 5011, 5268, 5525, 5782, 6039, 6296, 6553, 6810, 7067, 7324, 7581, 7838, 8095,
    8352, 8609, 8866, 9123, 9380, 9637, 9894, 10151, 10408, 10665, 10922, 11179, 11436, 11693, 11950, 12207,
    12464, 12721, 12978, 13235, 13492, 13749, 14006, 14263, 14520, 14777, 15034, 15291, 15548, 15805, 16062, 16319,
    16576, 16833, 17090, 17347, 17604, 17861, 18118, 18375, 18632, 18889, 19146, 19403, 19660, 19917, 20174, 20431,
    20688, 20945, 21202, 21459, 21716, 21973, 22230, 22487, 22744, 23001, 23258, 23515, 23772, 24029, 24286, 24543,
    24800, 25057, 25314, 25571, 25828, 26085, 26342, 26599, 26856, 27113, 27370, 27627, 27884, 28141, 28398, 28655,
    28912, 29169, 29426, 29683, 29940, 30197, 30454, 30711, 30968, 31225, 31482, 31739, 31996, 32253, 32510, 32767};

void SwapEnterButton(bool swap)
{
    static uint32_t enter_button = 0;
    if (enter_button == 0)
    {
        int config;
        sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &config);
        enter_button = config == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS;
    }

    if (swap)
    {
        EnterButton = enter_button == SCE_CTRL_CIRCLE ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
    }
    else
    {
        EnterButton = enter_button;
    }
}

namespace Emu4VitaPlus
{
    Input::Input() : _last_key(0ull),
                     _current_hotkey(0ull),
                     _turbo_key(0ull),
                     _turbo_start_ms(DEFAULT_TURBO_START_TIME),
                     _turbo_interval_ms(DEFAULT_TURBO_INTERVAL),
                     _enable_key_up(true),
                     _left_analog{0},
                     _right_analog{0}
    {
        LogFunctionName;
        memset(_turbo_key_states, 0, sizeof(_turbo_key_states));
    }

    Input::~Input()
    {
    }

    void Input::SetKeyDownCallback(uint32_t key, InputFunc func, bool turbo)
    {
        if (func == nullptr)
        {
            UnsetKeyDownCallback(key);
        }
        else
        {
            if (turbo)
            {
                _turbo_key |= key;
            }

            for (auto &iter : _key_down_callbacks)
            {
                if (iter.key == key)
                {
                    iter.func = func;
                    return;
                }
            }

            _key_down_callbacks.push_back({key, func});
        }
    }

    void Input::SetKeyUpCallback(uint32_t key, InputFunc func)
    {
        if (func == nullptr)
        {
            UnsetKeyUpCallback(key);
        }
        else
        {
            for (auto &iter : _key_up_callbacks)
            {
                if (iter.key == key)
                {
                    iter.func = func;
                    return;
                }
            }

            _key_up_callbacks.push_back({key, func});
        }
    }

    void Input::UnsetKeyUpCallback(uint32_t key)
    {
        for (auto iter = _key_up_callbacks.begin(); iter != _key_up_callbacks.end(); iter++)
        {
            if (iter->key == key)
            {
                _key_up_callbacks.erase(iter);
                break;
            }
        }
    }

    void Input::UnsetKeyDownCallback(uint32_t key)
    {
        for (auto iter = _key_down_callbacks.begin(); iter != _key_down_callbacks.end(); iter++)
        {
            if (iter->key == key)
            {
                _key_down_callbacks.erase(iter);
                break;
            }
        }

        _turbo_key &= ~key;
    }

    void Input::Poll(const bool waiting)
    {
        SceCtrlData ctrl_data;
        if ((waiting ? sceCtrlReadBufferPositiveExt2(0, &ctrl_data, 1) : sceCtrlPeekBufferPositiveExt2(0, &ctrl_data, 1)) > 0)
        {
            uint32_t key = ctrl_data.buttons;
            if (_touchpad_press_required.load(std::memory_order_relaxed))
            {
                _UpdateDs4InUse(key);
            }

            const bool touchpad_pressed = key & SCE_CTRL_DS4_TOUCHPAD;
            key &= ~(SCE_CTRL_HEADPHONE | SCE_CTRL_TOUCH_KEYS | SCE_CTRL_DS4_TOUCHPAD);
            if (ctrl_data.lx < (ANALOG_CENTER - ANALOG_THRESHOLD))
                key |= SCE_CTRL_LSTICK_LEFT;
            else if (ctrl_data.lx > (ANALOG_CENTER + ANALOG_THRESHOLD))
                key |= SCE_CTRL_LSTICK_RIGHT;

            if (ctrl_data.ly < (ANALOG_CENTER - ANALOG_THRESHOLD))
                key |= SCE_CTRL_LSTICK_UP;
            else if (ctrl_data.ly > (ANALOG_CENTER + ANALOG_THRESHOLD))
                key |= SCE_CTRL_LSTICK_DOWN;

            if (ctrl_data.rx < (ANALOG_CENTER - ANALOG_THRESHOLD))
                key |= SCE_CTRL_RSTICK_LEFT;
            else if (ctrl_data.rx > (ANALOG_CENTER + ANALOG_THRESHOLD))
                key |= SCE_CTRL_RSTICK_RIGHT;

            if (ctrl_data.ry < (ANALOG_CENTER - ANALOG_THRESHOLD))
                key |= SCE_CTRL_RSTICK_UP;
            else if (ctrl_data.ry > (ANALOG_CENTER + ANALOG_THRESHOLD))
                key |= SCE_CTRL_RSTICK_DOWN;

            _left_analog.x = ctrl_data.lx;
            _left_analog.y = ctrl_data.ly;
            _right_analog.x = ctrl_data.rx;
            _right_analog.y = ctrl_data.ry;

            key = _ProcTurbo(key);
            key |= _ProcTouchKeys(touchpad_pressed);
            _ProcCallbacks(key);

            _last_key = key;
        }

        _front_touch.Poll();
        _rear_touch.Poll();
    }

    /*
    Up                        ______________________                      _______________
                             |                     |                     |
             _turbo_start_ms |  _turbo_interval_ms |  _turbo_interval_ms | ......
    Down   __________________|                     |_____________________|
    */
    uint32_t Input::_ProcTurbo(uint32_t key)
    {
        if (!_turbo_key)
        {
            return key;
        }

        uint64_t current = sceKernelGetProcessTimeWide();

        for (int i = 0; i < 32; i++)
        {
            uint32_t k = 1 << i;
            if (k & _turbo_key)
            {
                TurboKeyState *state = _turbo_key_states + i;

                if (k & key)
                {
                    if ((k & ~_last_key) && state->next_change_state_time == 0ll)
                    {
                        // first keydown
                        state->next_change_state_time = current + _turbo_start_ms;
                        state->down = true;
                    }
                    else if (current >= state->next_change_state_time)
                    {
                        // change state
                        state->next_change_state_time += _turbo_interval_ms;
                        state->down = !state->down;
                    }

                    if (!state->down)
                    {
                        key &= ~k;
                    }
                }
                else if (state->next_change_state_time != 0ll)
                {
                    state->next_change_state_time = 0ll;
                    state->down = false;
                }
            }
        }

        return key;
    }

    // True when a DualShock 4 is connected. ds4vita and ds34vita report it as the type of an external port.
    static bool IsDs4Connected()
    {
        SceCtrlPortInfo info;
        if (sceCtrlGetControllerPortInfo(&info) < 0)
        {
            return false;
        }

        // port 0 is the Vita's own buttons
        for (size_t i = 1; i < sizeof(info.port); i++)
        {
            if (info.port[i] == SCE_CTRL_TYPE_DS4)
            {
                return true;
            }
        }

        return false;
    }

    /*
    ds34vita reports the buttons of the Vita and of a DualShock 4 together on port 0, and those of the DualShock 4 alone on port 1.
    The DualShock 4 is in use from a press of one of its buttons, or from when it is connected
    (or found connected when the emulator starts), until a press of one of the Vita's own buttons.
    So taps on the Vita's own screen work while a DualShock 4 is connected but put aside, after any button of the Vita is pressed.
    A button of the DualShock 4 that changes between the reads of port 0 and port 1 shows up on port 0 alone for one poll,
    so a button of the Vita counts only when it is seen in two polls in a row.
    The sticks are not used, because a stick that drifts would change the device by itself.
    Port 1 is read only while a DualShock 4 is connected (looked for once a second), and into a cleared buffer:
    some plugins, such as TurboPad, look at the buffer even when the read fails, and leftover data opened TurboPad's menu.
    `buttons` is what port 0 reports.
    */
    void Input::_UpdateDs4InUse(uint32_t buttons)
    {
        static const uint32_t not_buttons = SCE_CTRL_HEADPHONE | SCE_CTRL_PSBUTTON | SCE_CTRL_TOUCH_KEYS;

        const uint64_t now = sceKernelGetProcessTimeWide();
        if (now - _ds4_check_time.load(std::memory_order_relaxed) >= DS4_CHECK_INTERVAL)
        {
            _ds4_check_time.store(now, std::memory_order_relaxed);
            const bool connected = IsDs4Connected();
            if (connected && !_ds4_connected.exchange(connected, std::memory_order_relaxed))
            {
                // a DualShock 4 that has just been connected is the device in use
                _ds4_in_use.store(true, std::memory_order_relaxed);
            }
            else
            {
                _ds4_connected.store(connected, std::memory_order_relaxed);
            }
        }

        uint32_t ds4_buttons = 0;
        if (_ds4_connected.load(std::memory_order_relaxed))
        {
            SceCtrlData ds4_data{};
            if (sceCtrlPeekBufferPositiveExt2(1, &ds4_data, 1) > 0)
            {
                ds4_buttons = ds4_data.buttons & ~not_buttons;
            }
        }

        const uint32_t own_buttons = buttons & ~ds4_buttons & ~not_buttons;
        const uint32_t own_held = own_buttons & _last_own_buttons;
        if (own_held & ~_last_own_held)
        {
            _ds4_in_use.store(false, std::memory_order_relaxed);
        }
        else if (ds4_buttons & ~_last_ds4_buttons)
        {
            _ds4_in_use.store(true, std::memory_order_relaxed);
        }

        _last_own_buttons = own_buttons;
        _last_own_held = own_held;
        _last_ds4_buttons = ds4_buttons;
    }

    /*
    A tap is reported when the last finger is lifted, as a key that is down for one poll:
      - two or more fingers at once: SCE_CTRL_TOUCH_TWO_FINGERS
      - one finger that did not move: the SCE_CTRL_TOUCH_* key of the quarter of the screen it touched
    If a press of the touchpad is required and a DualShock 4 is connected and in use (see _UpdateDs4InUse) when the touch starts,
    the touchpad must also be pressed during the touch. The press shows that the tap is meant,
    so the limits on time and movement are not used, and the quarter is taken where the finger was when the touchpad was pressed.
    Uses the touch state of the previous poll, which is at most one poll interval old.
    */
    uint32_t Input::_ProcTouchKeys(bool touchpad_pressed)
    {
        const bool reset = _touch_keys_reset.exchange(false, std::memory_order_acquire);
        const bool enabled = _touch_keys_enabled.load(std::memory_order_relaxed) && _front_touch.IsEnabled();
        if (reset || !enabled)
        {
            _touch_tap.tracking = false;
            _touch_tap.wait_release = true;
        }

        if (!enabled)
        {
            return 0;
        }

        const TouchState *state = _front_touch.Get();
        if (state->count > 0)
        {
            if (_touch_tap.wait_release)
            {
                return 0;
            }

            const TouchPoint &point = state->points[0];
            if (!_touch_tap.tracking)
            {
                _touch_tap.tracking = true;
                _touch_tap.moved = false;
                _touch_tap.max_fingers = 0;
                _touch_tap.start = point;
                _touch_tap.start_time = sceKernelGetProcessTimeWide();
                _touch_tap.need_press = _touchpad_press_required.load(std::memory_order_relaxed) &&
                                        _ds4_in_use.load(std::memory_order_relaxed) &&
                                        IsDs4Connected();
                _touch_tap.pressed = false;
            }

            if (_touch_tap.need_press && touchpad_pressed && !_touch_tap.pressed)
            {
                _touch_tap.pressed = true;
                _touch_tap.start = point;
            }

            if (state->count > _touch_tap.max_fingers)
            {
                _touch_tap.max_fingers = state->count;
            }

            if (state->count == 1 &&
                (abs(point.x - _touch_tap.start.x) > TOUCH_TAP_MAX_MOVE || abs(point.y - _touch_tap.start.y) > TOUCH_TAP_MAX_MOVE))
            {
                _touch_tap.moved = true;
            }

            return 0;
        }

        _touch_tap.wait_release = false;
        if (!_touch_tap.tracking)
        {
            return 0;
        }

        _touch_tap.tracking = false;
        if (_touch_tap.need_press)
        {
            if (!_touch_tap.pressed)
            {
                return 0;
            }
        }
        else if (sceKernelGetProcessTimeWide() - _touch_tap.start_time > TOUCH_TAP_MAX_TIME)
        {
            return 0;
        }

        if (_touch_tap.max_fingers >= 2)
        {
            return SCE_CTRL_TOUCH_TWO_FINGERS;
        }

        if (_touch_tap.moved && !_touch_tap.need_press)
        {
            return 0;
        }

        static const uint32_t keys[] = {SCE_CTRL_TOUCH_TOP_LEFT,
                                        SCE_CTRL_TOUCH_TOP_RIGHT,
                                        SCE_CTRL_TOUCH_BOTTOM_LEFT,
                                        SCE_CTRL_TOUCH_BOTTOM_RIGHT};
        const TouchAxis &center = _front_touch.GetCenter();
        return keys[(_touch_tap.start.y < center.y ? 0 : 2) | (_touch_tap.start.x < center.x ? 0 : 1)];
    }

    void Input::_ProcCallbacks(uint32_t key)
    {
        if (key != _last_key)
        {
            // LogDebug("key %08x", key);
            for (const auto &iter : _key_down_callbacks)
            {
                if (TEST_KEY(iter.key, key) && !TEST_KEY(iter.key, _last_key))
                {
                    // LogDebug("  call down: %08x %08x", iter.first, iter.second);
                    iter.func(this);
                    _current_hotkey |= iter.key;
                    break;
                }
            }

            if (_enable_key_up)
            {
                for (const auto &iter : _key_up_callbacks)
                {
                    // LogDebug("_key_up_callbacks %08x %08x", iter.first, _last_key);
                    if (TEST_KEY(iter.key, _last_key) && !TEST_KEY(iter.key, key) &&
                        (iter.key == _current_hotkey || !TEST_KEY(iter.key, _current_hotkey)))
                    {
                        // LogDebug("  call up: %08x %08x", iter.first, iter.second);
                        iter.func(this);
                        if (key)
                        {
                            _enable_key_up = false;
                        }
                        break;
                    }
                }
            }
            else if (key == 0)
            {
                _enable_key_up = true;
            }

            if (key == 0)
            {
                _current_hotkey = 0ull;
            }
        }
    }

    void Input::SetTurbo(uint32_t key)
    {
        _turbo_key |= key;
    }

    void Input::UnsetTurbo(uint32_t key)
    {
        _turbo_key &= ~key;
    }

    void Input::SetTurboInterval(uint64_t turbo_start, uint64_t turbo_interval)
    {
        _turbo_start_ms = turbo_start;
        _turbo_interval_ms = turbo_interval;
    }

    void Input::Reset()
    {
        _turbo_key = 0;
        _turbo_start_ms = DEFAULT_TURBO_START_TIME;
        _turbo_interval_ms = DEFAULT_TURBO_INTERVAL;
        ClearCallbacks();
    }

    void Input::ClearCallbacks()
    {
        _key_down_callbacks.clear();
        _key_up_callbacks.clear();
    }

    void Input::PushCallbacks()
    {
        LogDebug("PushCallbacks %08x", this);
        _callback_stack.push(_key_up_callbacks);
        _callback_stack.push(_key_down_callbacks);
        _key_down_callbacks.clear();
        _key_up_callbacks.clear();
    }

    void Input::PopCallbacks()
    {
        LogDebug("PopCallbacks %08x", this);
        _key_down_callbacks.clear();
        _key_up_callbacks.clear();
        if (_callback_stack.size() > 0)
        {
            _key_down_callbacks = _callback_stack.top();
            _callback_stack.pop();
        }
        else
        {
            LogWarn("_callback_stack is empty, can't pop to _key_down_callbacks");
        }

        if (_callback_stack.size() > 0)
        {
            _key_up_callbacks = _callback_stack.top();
            _callback_stack.pop();
        }
        else
        {
            LogWarn("_callback_stack is empty, can't pop to _key_up_callbacks");
        }
    }
}