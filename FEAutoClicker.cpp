// FEAutoClicker.cpp - single-file Win32 build of FE Auto Clicker v1.00
//
// Build (MSVC):   cl /std:c++17 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS FEAutoClicker.cpp ^
//                    /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib uxtheme.lib
// Build (MinGW):  g++ -std=c++17 -O2 FEAutoClicker.cpp -o FEAutoClicker.exe ^
//                    -mwindows -static -luser32 -lgdi32 -lwinmm -luxtheme
//
// Icon: add app_icon.ico to the project's resource (.rc) file with ID 101 (IDI_ICON1).
// If no resource icon is found, an app_icon.ico next to the exe is used instead.
#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")
#endif
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <mmsystem.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

// ============================================================================
// common
// ============================================================================
namespace dme {

    constexpr const wchar_t* APP_NAME = L"FE Auto Clicker";
    constexpr const wchar_t* APP_VERSION = L"v1.00";

    enum class Mode { Normal, Loop, Hold };
    enum class Action { Left, Right, Key };
    enum class StopReason { User, Timer, Error, Count };
    enum class Joke { Letter, Minus, Zero, ZeroDelay, ZeroCps };

    // These strings are also what config.json stores, so old Python configs still load.
    constexpr const wchar_t* MODE_NAMES[3] = { L"Normal Click", L"Loop Macro Mode", L"Hold Mode" };
    constexpr const wchar_t* ACTION_NAMES[3] = { L"Left Click", L"Right Click", L"Keyboard Key" };
    constexpr const wchar_t* POLLING_NAMES[5] = {
        L"1 \u00b7 Lowest CPU", L"2 \u00b7 Light", L"3 \u00b7 Balanced", L"4 \u00b7 High", L"5 \u00b7 Max" };

    constexpr double SAFETY_MAX_CPS = 100.0;
    constexpr double SAFETY_MIN_DELAY = 0.01;
    constexpr double MIN_DELAY = 0.00005;

    // Polling level -> spin window in seconds. Negative = busy-wait short delays (level 5).
    inline double pollingSpin(int level) {
        static constexpr double spin[] = { 0.0, 0.0005, 0.002, 0.005, -1.0 };
        return spin[std::clamp(level, 1, 5) - 1];
    }

    inline const std::vector<std::wstring>& jokes(Joke j) {
        static const std::vector<std::wstring> all[] = {
            { L"That's a letter. This box only eats digits, and it's very picky about it.",
              L"Error 404: number not found. Try again with an actual number.",
              L"I asked for a number, not your life story.",
              L"This field has exactly one job, and you just handed it a vowel.",
              L"Nice word. Terrible number.",
              L"The clicker can count to a billion, but it cannot read. Digits only.",
              L"That's not a number, that's a typo with confidence.",
              L"Even autocorrect would give up on that one. Numbers only, please.",
              L"Shakespeare would be proud, but this box wants digits.",
              L"Letters? In this economy? Digits only." },
            { L"Negative delay? The clicker can't click before you press start. Physics says no.",
              L"Minus sign detected. This box only accepts positive vibes.",
              L"Time travel isn't a feature yet. Positive numbers only.",
              L"Negative clicks would be un-clicking, and we don't do refunds.",
              L"Going below zero works for temperatures and bank accounts, not here.",
              L"You can't wait minus 5 seconds. Trust me, I've tried.",
              L"A negative number walked into this box and got bounced.",
              L"That minus sign is the only thing here with a bad attitude.",
              L"Subtracting from nothing? Bold. Rejected.",
              L"Only the X/Y boxes take minus signs, and they have a good reason." },
            { L"Zero? That's the autoclicker version of a nap. Changed to 1.",
              L"Zero is a great score in golf, not here. Changed to 1.",
              L"I can do nothing for free. Setting this to 1 instead.",
              L"Zero detected. Bumping it to 1 before the clicker files for unemployment.",
              L"Dividing by zero is how universes end. Using 1, just in case.",
              L"Zero seconds of action is just a screensaver. Changed to 1.",
              L"That's not a setting, that's a shrug. Changed to 1.",
              L"Congrats, you invented the world's laziest macro. Reset to 1.",
              L"A zero here would take until the heat death of the universe. Using 1.",
              L"Zero is a very fancy way to do nothing. Changed to 1." },
            { L"All zeros? The clicker needs at least a millisecond to work with. Set a delay first.",
              L"A click delay of nothing isn't a speed, it's a glitch. Set a time first.",
              L"Zero delay means zero patience. Pick a time and try again.",
              L"Even the fastest clicker needs a tiny gap between clicks. Set a delay first.",
              L"Mins, secs and milliseconds are all zero. That's a lot of nothing. Not starting." },
            { L"Zero clicks per second is just standing still. Set a speed first.",
              L"0 CPS? That's not an autoclicker, that's a paperweight. Set a speed first.",
              L"Zero clicks per second would take forever to click once. Set a speed first.",
              L"I can't click zero times per second. Not starting.",
              L"CPS of zero detected. The clicker refuses to do nothing on purpose." } };
        return all[(int)j];
    }

    inline std::wstring trim(const std::wstring& s) {
        size_t a = s.find_first_not_of(L" \t\r\n");
        return a == std::wstring::npos ? L"" : s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
    }
    inline std::wstring lower(std::wstring s) { for (wchar_t& c : s) c = (wchar_t)std::towlower(c); return s; }
    inline std::wstring upper(std::wstring s) { for (wchar_t& c : s) c = (wchar_t)std::towupper(c); return s; }

    inline std::string toUtf8(const std::wstring& w) {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s((size_t)n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
        return s;
    }
    inline std::wstring fromUtf8(const std::string& s) {
        if (s.empty()) return {};
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        std::wstring w((size_t)n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
        return w;
    }

    // Index of v in names, or 0 when absent.
    template <size_t N>
    size_t indexOf(const wchar_t* const (&names)[N], const std::wstring& v) {
        auto it = std::find(std::begin(names), std::end(names), v);
        return it == std::end(names) ? 0 : (size_t)(it - std::begin(names));
    }

    template <class... F> struct Overload : F... { using F::operator()...; };
    template <class... F> Overload(F...) -> Overload<F...>;

    // ============================================================================
    // input
    // ============================================================================
    namespace {
        struct Named { int vk; const wchar_t* name; };
        constexpr Named kSpecials[] = {
            { 0x20, L"space" },{ 0x09, L"tab" },{ 0x14, L"caps_lock" },{ 0x0D, L"enter" },
            { 0x1B, L"esc" },{ 0x08, L"backspace" },{ 0x26, L"up" },{ 0x28, L"down" },
            { 0x25, L"left" },{ 0x27, L"right" },{ 0x2D, L"insert" },{ 0x2E, L"delete" },
            { 0x24, L"home" },{ 0x23, L"end" },{ 0x21, L"page_up" },{ 0x22, L"page_down" },
            { 0xA0, L"shift_l" },{ 0xA1, L"shift_r" },{ 0xA2, L"ctrl_l" },{ 0xA3, L"ctrl_r" },
            { 0xA4, L"alt_l" },{ 0xA5, L"alt_r" },{ 0x13, L"pause" },{ 0x2C, L"print_screen" },
            { 0x91, L"scroll_lock" },{ 0x90, L"num_lock" },
        };

        const std::unordered_map<std::wstring, int>& vkTable() {
            static const auto table = [] {
                std::unordered_map<std::wstring, int> m;
                for (int i = 0; i < 26; ++i) m[std::wstring(1, (wchar_t)(L'a' + i))] = 'A' + i;
                for (int i = 0; i < 10; ++i) {
                    m[std::to_wstring(i)] = '0' + i;
                    m[L"num" + std::to_wstring(i)] = 0x60 + i;
                }
                for (int i = 1; i <= 12; ++i) m[L"f" + std::to_wstring(i)] = 0x6F + i;
                for (const Named& n : kSpecials) m[n.name] = n.vk;
                for (auto [name, vk] : std::initializer_list<std::pair<const wchar_t*, int>>{
                         { L"spacebar", 0x20 },{ L"shift", 0x10 },{ L"ctrl", 0x11 },{ L"control", 0x11 },
                         { L"alt", 0x12 },{ L"capslock", 0x14 },{ L"return", 0x0D },{ L"escape", 0x1B },
                         { L"pageup", 0x21 },{ L"pagedown", 0x22 } })
                         m[name] = vk;
                return m;
                }();
            return table;
        }
    }  // namespace

    std::optional<int> resolveVk(const std::wstring& name) {
        std::wstring n = lower(trim(name));
        if (n.empty()) return std::nullopt;
        if (auto it = vkTable().find(n); it != vkTable().end()) return it->second;
        if (n.size() == 1) {
            SHORT r = VkKeyScanW(n[0]);
            if (r != -1) return r & 0xFF;
        }
        return std::nullopt;
    }

    std::wstring vkName(int vk) {
        if (vk >= 'A' && vk <= 'Z') return std::wstring(1, (wchar_t)(vk - 'A' + L'a'));
        if (vk >= '0' && vk <= '9') return std::wstring(1, (wchar_t)vk);
        if (vk >= 0x70 && vk <= 0x7B) return L"f" + std::to_wstring(vk - 0x6F);
        if (vk >= 0x60 && vk <= 0x69) return L"num" + std::to_wstring(vk - 0x60);
        for (const Named& n : kSpecials)
            if (n.vk == vk) return n.name;
        UINT ch = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_CHAR) & 0x7FFFFFFF;
        return ch >= 0x21 && ch < 0x7F ? std::wstring(1, (wchar_t)std::towlower((wint_t)ch)) : L"";
    }

    // Virtual key + whether Shift is needed to type ch.
    std::optional<std::pair<int, bool>> charKeystroke(wchar_t ch) {
        SHORT r = VkKeyScanW(ch);
        if (r == -1) return std::nullopt;
        return std::make_pair(r & 0xFF, ((r >> 8) & 1) != 0);
    }

    INPUT keyInput(int vk, bool up = false) {
        static const std::unordered_set<int> extended = { 0x21, 0x22, 0x23, 0x24, 0x25, 0x26,
                                                          0x27, 0x28, 0x2D, 0x2E, 0xA3, 0xA5 };
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = (WORD)MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (extended.count(vk) ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
        return in;
    }

    INPUT mouseInput(DWORD flags) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = flags;
        return in;
    }

    DWORD mouseFlag(Action a, bool up) {
        return a == Action::Left ? (up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN)
            : (up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN);
    }

    // Sends all inputs in one atomic SendInput call.
    template <class... T>
    bool sendInput(T... in) {
        INPUT arr[] = { in... };
        return SendInput((UINT)sizeof...(T), arr, (int)sizeof(INPUT)) == sizeof...(T);
    }

    // ============================================================================
    // engine
    // ============================================================================
    struct ClickConfig {
        Mode mode = Mode::Normal;
        Action action = Action::Left;
        std::wstring key;
        std::optional<int> vk;
        std::optional<POINT> pos;  // nullopt = click wherever the cursor is
        double delay = 0.1, active = 10.0, wait = 10.0;
        bool waitFirst = false;
        double holdDur = 5.0, holdWait = 2.0;
        bool holdInfinite = false;
        double timer = 0.0;  // 0 = unlimited
        uint64_t maxClicks = 0;  // 0 = unlimited
        int pollLevel = 3;
    };

    class StopEvent {
    public:
        void set() {
            { std::lock_guard<std::mutex> lk(m_); flag_.store(true, std::memory_order_release); }
            cv_.notify_all();
        }
        bool isSet() const { return flag_.load(std::memory_order_acquire); }
        bool waitFor(double seconds) {  // true if the event is set
            if (isSet()) return true;
            if (seconds <= 0) return false;
            std::unique_lock<std::mutex> lk(m_);
            return cv_.wait_for(lk, std::chrono::duration<double>(std::min(seconds, 1.0e8)), [this] { return isSet(); });
        }
        void wait() {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait(lk, [this] { return isSet(); });
        }
    private:
        std::mutex m_;
        std::condition_variable cv_;
        std::atomic<bool> flag_{ false };
    };

    namespace {
        constexpr double KEY_HOLD = 0.003, CHAR_GAP = 0.015, REPEAT_INTERVAL = 0.03;

        double perf() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
    }  // namespace

    // One run of the click engine: owns its worker (and optional timer) thread.
    struct Run {
        using FinishedCb = std::function<void(uint64_t)>;

        uint64_t id;
        ClickConfig cfg;
        FinishedCb done;
        StopEvent stop, timerCancel;
        std::atomic<int> reason{ (int)StopReason::User };
        std::atomic<uint64_t> clicks{ 0 };
        bool held = false;  // worker thread only
        std::string error;  // written by worker before stop is set
        std::thread worker, timer;

        Run(uint64_t id, const ClickConfig& c, FinishedCb cb) : id(id), cfg(c), done(std::move(cb)) {
            if (cfg.timer > 0)
                timer = std::thread([this] {
                if (!timerCancel.waitFor(cfg.timer) && !stop.isSet()) {
                    reason.store((int)StopReason::Timer);
                    stop.set();
                }
                    });
            worker = std::thread([this] { run(); });
        }
        ~Run() { halt(true); }

        void halt(bool join) {
            stop.set();
            timerCancel.set();
            if (join)
                for (std::thread* t : { &timer, &worker })
                    if (t->joinable()) t->join();
        }

    private:
        bool mouse() const { return cfg.action != Action::Key; }
        INPUT edge(bool up) const { return mouse() ? mouseInput(mouseFlag(cfg.action, up)) : keyInput(*cfg.vk, up); }
        void moveCursor() const { if (cfg.pos) SetCursorPos(cfg.pos->x, cfg.pos->y); }

        bool sleepUntil(double target) {
            double spin = pollingSpin(cfg.pollLevel), remaining = target - perf();
            if (remaining <= 0) return !stop.isSet();
            if (spin < 0) spin = remaining <= 0.25 ? remaining : 0.05;
            if (remaining - spin > 0 && stop.waitFor(remaining - spin)) return false;
            while (perf() < target) {
                if (stop.isSet()) return false;
                YieldProcessor();
            }
            return !stop.isSet();
        }

        void typeString(const std::wstring& text) {
            for (wchar_t ch : text) {
                if (stop.isSet()) return;
                auto ks = charKeystroke(ch);
                if (!ks) continue;
                auto [vk, shift] = *ks;
                if (shift) sendInput(keyInput(VK_SHIFT));
                sendInput(keyInput(vk));
                std::this_thread::sleep_for(std::chrono::duration<double>(KEY_HOLD));
                sendInput(keyInput(vk, true));
                if (shift) sendInput(keyInput(VK_SHIFT, true));
                if (stop.waitFor(CHAR_GAP)) return;
            }
        }

        void tap() {
            moveCursor();
            if (mouse()) sendInput(edge(false), edge(true));
            else if (cfg.vk) {
                sendInput(edge(false));
                std::this_thread::sleep_for(std::chrono::duration<double>(KEY_HOLD));
                sendInput(edge(true));
            }
            else typeString(cfg.key);
            uint64_t n = clicks.fetch_add(1, std::memory_order_relaxed) + 1;
            if (cfg.maxClicks && n >= cfg.maxClicks) {  // click limit reached: stop right here
                reason.store((int)StopReason::Count);
                stop.set();
                timerCancel.set();
            }
        }

        void press() {
            moveCursor();
            if (mouse() || cfg.vk) { sendInput(edge(false)); held = true; }
            clicks.fetch_add(1, std::memory_order_relaxed);
        }

        void release() {
            if (!held) return;
            sendInput(edge(true));
            held = false;
        }

        void clickLoop(std::optional<double> until) {
            double next = perf() + cfg.delay;
            while (!stop.isSet() && !(until && next >= *until)) {
                if (!sleepUntil(next)) break;
                tap();
                next = std::max(next + cfg.delay, perf());
            }
            if (until && !stop.isSet()) stop.waitFor(std::max(0.0, *until - perf()));
        }

        void loopMacro() {
            auto phase = [&](bool active) { if (active) clickLoop(perf() + cfg.active); else stop.waitFor(cfg.wait); };
            while (!stop.isSet()) {
                phase(!cfg.waitFirst);
                if (stop.isSet()) break;
                phase(cfg.waitFirst);
            }
        }

        void holdFor(std::optional<double> duration) {
            if (mouse()) {
                if (duration) stop.waitFor(*duration); else stop.wait();
                return;
            }
            std::optional<double> end;
            if (duration) end = perf() + *duration;
            while (!stop.isSet()) {
                double timeout = REPEAT_INTERVAL;
                if (end) {
                    double remaining = *end - perf();
                    if (remaining <= 0) break;
                    timeout = std::min(timeout, remaining);
                }
                if (stop.waitFor(timeout)) break;
                if ((!end || perf() < *end) && cfg.vk) sendInput(keyInput(*cfg.vk));  // synthetic key repeat
            }
        }

        void holdMode() {
            if (!mouse() && !cfg.vk) return;
            while (!stop.isSet()) {
                press();
                holdFor(cfg.holdInfinite ? std::nullopt : std::optional<double>(cfg.holdDur));
                release();
                if (cfg.holdInfinite || stop.isSet()) break;
                stop.waitFor(cfg.holdWait);
            }
        }

        void run() {
            auto fail = [&](const char* msg) { error = msg; reason.store((int)StopReason::Error); };
            try {
                switch (cfg.mode) {
                case Mode::Normal: clickLoop(std::nullopt); break;
                case Mode::Loop: loopMacro(); break;
                case Mode::Hold: holdMode(); break;
                }
            }
            catch (const std::exception& e) { fail(e.what()); }
            catch (...) { fail("unknown error"); }
            release();
            timerCancel.set();
            stop.set();
            if (done) try { done(id); }
            catch (...) {}
        }
    };

    class ClickEngine {
    public:
        explicit ClickEngine(Run::FinishedCb cb) : cb_(std::move(cb)) {}
        ~ClickEngine() { stop(true); }
        ClickEngine(const ClickEngine&) = delete;
        ClickEngine& operator=(const ClickEngine&) = delete;

        void start(const ClickConfig& cfg) {
            if (cur_) {  // stop the old run and let it clean up on its own thread (never block the UI thread)
                cur_->halt(false);
                std::thread([old = std::move(cur_)] {}).detach();
            }
            cur_ = std::make_unique<Run>(++nextId_, cfg, cb_);
        }
        void stop(bool join = false) { if (cur_) cur_->halt(join); }

        bool running() const { return cur_ && !cur_->stop.isSet(); }
        uint64_t currentId() const { return cur_ ? cur_->id : 0; }
        uint64_t clickCount() const { return cur_ ? cur_->clicks.load() : 0; }
        StopReason reason() const { return cur_ ? (StopReason)cur_->reason.load() : StopReason::User; }
        std::string lastError() const { return cur_ ? cur_->error : std::string(); }

    private:
        Run::FinishedCb cb_;
        std::unique_ptr<Run> cur_;
        uint64_t nextId_ = 0;
    };

    // ============================================================================
    // settings
    // ============================================================================
    struct Settings {
        std::wstring clickMins = L"0", clickSecs = L"0", clickMs = L"100";
        bool useCps = false;
        std::wstring cps = L"10";
        std::wstring speedMode = MODE_NAMES[0];
        std::wstring activeTime = L"10", waitTime = L"10";
        bool loopWaitFirst = false;
        std::wstring actionType = ACTION_NAMES[0];
        std::wstring targetKey = L"1", startKey = L"f8";
        std::wstring timerSeconds = L"0";
        std::wstring maxClicks = L"0";
        std::wstring mainX = L"0", mainY = L"0";
        std::wstring holdDuration = L"5.0", holdWait = L"2.0";
        bool holdInfinite = false;
        int pollingRate = 3;
        bool darkMode = true;
        bool safetyMode = true;
    };

    namespace {
        // Maps config.json keys to Settings members, in file order. num: 0 = any text, 1 = number, 2 = signed number.
        struct Field {
            const char* key;
            std::variant<std::wstring Settings::*, bool Settings::*, int Settings::*> member;
            int num;
        };
        const Field kFields[] = {
            { "click_mins_var", &Settings::clickMins, 1 },{ "click_secs_var", &Settings::clickSecs, 1 },
            { "click_ms_var", &Settings::clickMs, 1 },{ "use_cps_var", &Settings::useCps, 0 },
            { "cps_var", &Settings::cps, 1 },{ "speed_mode_var", &Settings::speedMode, 0 },
            { "active_time_var", &Settings::activeTime, 1 },{ "wait_time_var", &Settings::waitTime, 1 },
            { "loop_wait_first", &Settings::loopWaitFirst, 0 },{ "action_type_var", &Settings::actionType, 0 },
            { "target_key_var", &Settings::targetKey, 0 },{ "start_key_var", &Settings::startKey, 0 },
            { "timer_seconds_var", &Settings::timerSeconds, 1 },{ "max_clicks_var", &Settings::maxClicks, 1 },
            { "main_x", &Settings::mainX, 2 },
            { "main_y", &Settings::mainY, 2 },{ "main_hold_duration", &Settings::holdDuration, 1 },
            { "main_hold_wait", &Settings::holdWait, 1 },{ "main_hold_infinite", &Settings::holdInfinite, 0 },
            { "polling_rate", &Settings::pollingRate, 0 },{ "dark_mode", &Settings::darkMode, 0 },
            { "safety_mode", &Settings::safetyMode, 0 },
        };

        // %APPDATA%\<folder>, or the exe's folder when APPDATA is unavailable.
        std::wstring configDirFor(const wchar_t* folder) {
            wchar_t buf[MAX_PATH * 2];
            DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, (DWORD)std::size(buf));
            std::wstring base;
            if (n > 0 && n < std::size(buf)) base = buf;
            else {
                GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
                base = buf;
                size_t p = base.find_last_of(L"\\/");
                base = p == std::wstring::npos ? L"." : base.substr(0, p);
            }
            return base + L"\\" + folder;
        }
        std::wstring configDir() { return configDirFor(L"FEAutoClicker"); }
        std::wstring configFile() { return configDir() + L"\\config.json"; }
        // Settings from the earlier "Dynamic Macro Engine" builds are still picked up on first run.
        std::wstring oldConfigFile() { return configDirFor(L"DynamicMacroEngine") + L"\\config.json"; }

        bool readFile(const std::wstring& path, std::string& out) {
            FILE* f = _wfopen(path.c_str(), L"rb");
            if (!f) return false;
            char buf[4096];
            for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) out.append(buf, n);
            fclose(f);
            return true;
        }

        struct JVal {
            enum Type { Str, Bool, Num, Null } t = Null;
            std::string s;
            bool b = false;
        };

        void appendUtf8(std::string& o, unsigned cp) {
            int n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
            if (n == 1) { o += (char)cp; return; }
            o += (char)((0xF00 >> n) | (cp >> (6 * (n - 1))));  // lead byte: n high bits set (0xC0/0xE0/0xF0)
            for (int i = n - 2; i >= 0; --i) o += (char)(0x80 | ((cp >> (6 * i)) & 0x3F));
        }

        // Minimal parser for a flat JSON object of strings / numbers / booleans / null.
        class Parser {
        public:
            explicit Parser(const std::string& s) : s_(s) {}

            bool parse(std::map<std::string, JVal>& out) {
                ws();
                if (!eat('{')) return false;
                ws();
                if (eat('}')) return true;
                for (;;) {
                    std::string key;
                    JVal v;
                    ws();
                    if (!str(key)) return false;
                    ws();
                    if (!eat(':')) return false;
                    ws();
                    if (!value(v)) return false;
                    out[key] = v;
                    ws();
                    if (!eat(',')) return eat('}');
                }
            }

        private:
            const std::string& s_;
            size_t i_ = 0;

            void ws() { while (i_ < s_.size() && std::string_view(" \t\r\n").find(s_[i_]) != std::string_view::npos) ++i_; }
            bool eat(char c) { return i_ < s_.size() && s_[i_] == c && ++i_; }
            bool word(std::string_view w) { return s_.compare(i_, w.size(), w) == 0 && (i_ += w.size()); }
            bool hex4(unsigned& v) {
                auto [p, ec] = std::from_chars(s_.data() + i_, s_.data() + std::min(i_ + 4, s_.size()), v, 16);
                if (ec != std::errc() || p != s_.data() + i_ + 4) return false;
                i_ += 4;
                return true;
            }
            bool str(std::string& o) {
                static constexpr std::string_view escapes = "\"\"\\\\//b\bf\fn\nr\rt\t";  // (escape char, result) pairs
                if (!eat('"')) return false;
                while (i_ < s_.size()) {
                    char c = s_[i_++];
                    if (c == '"') return true;
                    if (c != '\\') { o += c; continue; }
                    if (i_ >= s_.size()) return false;
                    char e = s_[i_++];
                    if (e != 'u') {
                        size_t k = 0;
                        while (k < escapes.size() && escapes[k] != e) k += 2;
                        if (k >= escapes.size()) return false;
                        o += escapes[k + 1];
                        continue;
                    }
                    unsigned cp, lo;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && s_.compare(i_, 2, "\\u") == 0) {  // surrogate pair
                        size_t save = i_;
                        i_ += 2;
                        if (hex4(lo) && lo >= 0xDC00 && lo < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else i_ = save;
                    }
                    appendUtf8(o, cp);
                }
                return false;
            }
            bool value(JVal& v) {
                if (i_ >= s_.size()) return false;
                if (s_[i_] == '"') { v.t = JVal::Str; return str(v.s); }
                if (word("true")) { v.t = JVal::Bool; v.b = true; return true; }
                if (word("false")) { v.t = JVal::Bool; return true; }
                if (word("null")) return true;
                size_t st = i_;
                while (i_ < s_.size() && std::string_view("+-0123456789.eE").find(s_[i_]) != std::string_view::npos) ++i_;
                v.t = JVal::Num;
                v.s = s_.substr(st, i_ - st);
                return i_ > st;
            }
        };

        bool validNumber(const std::wstring& t, bool allowNeg) {
            size_t i = 0;
            if (!t.empty() && t[0] == L'-') {
                if (!allowNeg) return false;
                i = 1;
            }
            auto digits = [&] {
                size_t s = i;
                while (i < t.size() && t[i] >= L'0' && t[i] <= L'9') ++i;
                return i - s <= 9;
                };
            if (!digits()) return false;
            if (i < t.size() && t[i] == L'.') {
                ++i;
                if (!digits()) return false;
            }
            return i == t.size();
        }

        std::string jsonEscape(const std::string& s) {
            std::string o;
            for (unsigned char c : s) {
                if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
                else if (c == '\n') o += "\\n";
                else if (c == '\r') o += "\\r";
                else if (c == '\t') o += "\\t";
                else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
                else o += (char)c;
            }
            return o;
        }
    }  // namespace

    Settings loadSettings() {
        Settings st;
        std::string text;
        if (!readFile(configFile(), text) && !readFile(oldConfigFile(), text) &&
            !readFile(L"clicker_config.json", text)) return st;  // new, previous, then legacy name
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);  // UTF-8 BOM (Notepad adds one)
        std::map<std::string, JVal> m;
        if (!Parser(text).parse(m)) return st;

        for (const Field& f : kFields) {
            auto it = m.find(f.key);
            if (it == m.end()) continue;
            const JVal& v = it->second;
            std::visit(Overload{
                [&](std::wstring Settings::* p) {
                    std::string t = v.t == JVal::Str || v.t == JVal::Num ? v.s : v.t == JVal::Bool ? (v.b ? "True" : "False") : "None";
                    std::wstring w = fromUtf8(t);
                    if (w != L"..." && (!f.num || validNumber(w, f.num == 2))) st.*p = w;
                },
                [&](bool Settings::* p) {
                    // Old Python configs may store booleans as the strings "True"/"False".
                    st.*p = v.t == JVal::Bool ? v.b
                        : v.t == JVal::Num ? atof(v.s.c_str()) != 0
                        : v.t == JVal::Str && !v.s.empty() && lower(fromUtf8(v.s)) != L"false" && v.s != "0";
                },
                [&](int Settings::* p) { if (v.t == JVal::Num || v.t == JVal::Str) st.*p = atoi(v.s.c_str()); },
                }, f.member);
        }

        if (st.startKey.empty()) st.startKey = Settings().startKey;
        st.pollingRate = std::clamp(st.pollingRate, 1, 5);
        st.speedMode = MODE_NAMES[indexOf(MODE_NAMES, st.speedMode)];
        st.actionType = ACTION_NAMES[indexOf(ACTION_NAMES, st.actionType)];
        return st;
    }

    void saveSettings(const Settings& s) {
        std::string out = "{\n";
        for (const Field& f : kFields) {
            std::string v = std::visit(Overload{
                [&](std::wstring Settings::* p) -> std::string { return "\"" + jsonEscape(toUtf8(s.*p)) + "\""; },
                [&](bool Settings::* p) -> std::string { return s.*p ? "true" : "false"; },
                [&](int Settings::* p) -> std::string { return std::to_string(s.*p); },
                }, f.member);
            out += "    \"" + std::string(f.key) + "\": " + v + ",\n";
        }
        out.erase(out.size() - 2, 1);  // trailing comma
        out += "}";

        CreateDirectoryW(configDir().c_str(), nullptr);
        std::wstring path = configFile(), tmp = path + L".tmp";
        FILE* f = _wfopen(tmp.c_str(), L"wb");
        if (!f) return;
        bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
        fclose(f);
        if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        else DeleteFileW(tmp.c_str());
    }

}  // namespace dme

// ============================================================================
// ui - native Win32 GUI mirroring the Tk layout of the Python version.
// Custom window classes: DMEBtn (button / checkbox / read-only field), DMECombo (rounded
// dropdown with themed popup menu), DMESlider (polling slider).
// ============================================================================
namespace {
    using namespace dme;

    enum : int {
        ID_SETTINGS = 100, ID_MODE, ID_ACTION, ID_KEYBTN, ID_PICK, ID_RESET, ID_USECPS, ID_WAITFIRST,
        ID_INFINITE, ID_HOTKEY, ID_START, ID_HELP, ID_DARK, ID_SAFETY, ID_SLIDER,
        ID_EDIT_BASE = 300, ID_HELP_CLOSE = 900, ID_MENU_BASE = 1000
    };
    enum : UINT { WM_APP_KEY = WM_APP + 1, WM_APP_FINISHED, WM_APP_PICKED };
    enum : UINT_PTR { TM_TICK = 1, TM_HINT, TM_CPS, TM_FADE, TM_FLASH, TM_PICK, TM_IDLE };
    constexpr UINT SLN_CHANGE = 1, SLN_RELEASE = 2;
    constexpr UINT SLM_SETPOS = WM_USER + 1, SLM_GETPOS = WM_USER + 2;
    constexpr int CLIENT_W = 510, HEIGHT_FULL = 516, HEIGHT_COMPACT = 446;
    constexpr int APP_ICON_ID = 101;  // resource ID of app_icon.ico in the .rc file

    constexpr COLORREF FLASH_CLR = RGB(0x8e, 0x2f, 0x2f);
    constexpr COLORREF ORANGE = RGB(0xe6, 0x7e, 0x22);
    constexpr COLORREF IDLE_GRAY = RGB(0x95, 0xa5, 0xa6);

    // ---------------------------------------------------------------------- theme
    struct Theme {
        bool dark;
        COLORREF bg, fg, card, entry, btn, btnActive, border, accent;
    };
    Theme g_th{};
    HBRUSH g_brBg, g_brCard, g_brEntry, g_brFlash;

    void setTheme(bool dark) {
        g_th = dark ? Theme{ true, RGB(0x12, 0x12, 0x12), RGB(0xff, 0xff, 0xff), RGB(0x1e, 0x1e, 0x1e),
                            RGB(0x2d, 0x2d, 0x2d), RGB(0x2a, 0x2a, 0x2a), RGB(0x3a, 0x3a, 0x3a),
                            RGB(0x2c, 0x3e, 0x50), RGB(0xff, 0xff, 0xff) }
            : Theme{ false, RGB(0xf5, 0xf6, 0xfa), RGB(0x2c, 0x3e, 0x50), RGB(0xff, 0xff, 0xff),
                    RGB(0xe2, 0xe8, 0xf0), RGB(0xdc, 0xdd, 0xe1), RGB(0xb2, 0xbe, 0xc3),
                    RGB(0xdc, 0xdd, 0xe1), RGB(0x15, 0x65, 0xc0) };
        std::pair<HBRUSH*, COLORREF> brushes[] = { { &g_brBg, g_th.bg },{ &g_brCard, g_th.card },
                                                   { &g_brEntry, g_th.entry },{ &g_brFlash, FLASH_CLR } };
        for (auto& [b, c] : brushes) {
            if (*b) DeleteObject(*b);
            *b = CreateSolidBrush(c);
        }
    }

    // ------------------------------------------------------------------ app state
    struct EditInfo {
        bool allowNeg = false, allowDec = true;
        std::wstring last;
        bool busy = false, flashing = false;
        RECT cell{};
    };
    struct Card { std::wstring title; RECT r; };
    struct Picker {  // a button that captures the next key press (hotkey / target key)
        HWND btn{};
        std::wstring val;
        bool active = false;
    };

    struct App {
        HINSTANCE inst = nullptr;
        HWND hwnd = nullptr;
        int dpi = 96;
        HFONT fNormal = nullptr, fBold = nullptr, fTitle = nullptr, fItalic = nullptr;

        std::unordered_map<HWND, EditInfo> edits;
        std::unordered_set<HWND> cardLabels;  // static labels drawn on a card background
        std::vector<Card> cards;
        int nextEditId = ID_EDIT_BASE;
        int menuW = 100;  // width of the dropdown menu being shown

        HWND title{}, settingsBtn{}, modeCombo{}, computedLbl{}, minsEd{}, secsEd{}, msEd{}, minsLbl{}, secsLbl{},
            msLbl{}, cpsLbl{}, cpsEd{}, actionCombo{}, keyLbl{}, xyLbl{}, xEd{}, yEd{}, pickBtn{}, resetBtn{},
            activeLbl{}, activeEd{}, waitLbl{}, waitEd{}, waitFirstChk{}, holdLbl{}, holdEd{}, holdWaitLbl{},
            holdWaitEd{}, infiniteChk{}, infiniteLbl{}, useCpsChk{}, timerEd{}, maxClicksLbl{}, maxClicksEd{},
            startBtn{}, statusLbl{}, helpBtn{}, hintLbl{}, darkChk{}, safetyChk{}, pollLbl{}, slider{}, pollValLbl{};

        Picker hk, key;
        std::optional<int> hotkeyVk;

        std::unique_ptr<ClickEngine> engine;
        bool settingsVisible = true, closing = false, dialogOpen = false, themeReady = false, pickingLocation = false;
        HHOOK kbHook = nullptr, mouseHook = nullptr;
        std::unordered_set<int> heldKeys;
        int pollConfirmed = 3, alpha = 255;
        COLORREF statusColor = IDLE_GRAY;
        std::chrono::steady_clock::time_point runStart;
        double runTimer = 0;
        uint64_t runMax = 0;
        HWND helpWin = nullptr;
        std::mt19937 rng{ std::random_device{}() };
    } g;

    int S(int v) { return MulDiv(v, g.dpi, 96); }

    // -------------------------------------------------------------------- helpers
    std::wstring getText(HWND h) {
        std::wstring s((size_t)GetWindowTextLengthW(h) + 1, L'\0');
        s.resize((size_t)GetWindowTextW(h, s.data(), (int)s.size()));
        return s;
    }
    void setText(HWND h, const std::wstring& s) { SetWindowTextW(h, s.c_str()); }
    void show(std::initializer_list<HWND> hs, bool on) { for (HWND h : hs) ShowWindow(h, on ? SW_SHOWNA : SW_HIDE); }
    bool checked(HWND h) { return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
    void setChecked(HWND h, bool c) { SendMessageW(h, BM_SETCHECK, c ? BST_CHECKED : BST_UNCHECKED, 0); }
    void invalidateAll() { RedrawWindow(g.hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); }

    bool tryNum(const std::wstring& t, double& out) {
        wchar_t* end = nullptr;
        double v = wcstod(t.c_str(), &end);
        if (t.empty() || end == t.c_str() || *end != L'\0') return false;
        out = v;
        return true;
    }
    double numOf(HWND ed, double def) {
        double v;
        return tryNum(getText(ed), v) ? v : def;
    }
    bool isZero(HWND ed) {
        double v;
        return tryNum(getText(ed), v) && v == 0;
    }
    std::wstring fmtCount(uint64_t n) {  // 1234567 -> "1,234,567"
        std::wstring d = std::to_wstring(n), o;
        for (size_t i = 0; i < d.size(); ++i) {
            if (i && (d.size() - i) % 3 == 0) o += L',';
            o += d[i];
        }
        return o;
    }
    std::wstring trimZeros(double v, int decimals) {
        wchar_t buf[64];
        swprintf(buf, 64, L"%.*f", decimals, v);
        std::wstring s = buf;
        if (s.find(L'.') != std::wstring::npos) {
            s.erase(s.find_last_not_of(L'0') + 1);
            if (s.back() == L'.') s.pop_back();
        }
        return s;
    }

    template <class E> E comboSel(HWND h) { return (E)std::clamp((int)SendMessageW(h, CB_GETCURSEL, 0, 0), 0, 2); }
    Mode curMode() { return comboSel<Mode>(g.modeCombo); }
    Action curAction() { return comboSel<Action>(g.actionCombo); }
    int pollLevel() { return std::clamp((int)SendMessageW(g.slider, SLM_GETPOS, 0, 0), 1, 5); }

    void showHint(const std::wstring& t, UINT ms = 4500) {
        setText(g.hintLbl, t);
        SetTimer(g.hwnd, TM_HINT, ms, nullptr);
    }
    void showJoke(Joke j) {
        const auto& v = jokes(j);
        showHint(v[g.rng() % v.size()]);
    }
    void flash(HWND ed) {
        auto it = g.edits.find(ed);
        if (it == g.edits.end()) return;
        it->second.flashing = true;
        InvalidateRect(g.hwnd, &it->second.cell, FALSE);
        InvalidateRect(ed, nullptr, TRUE);
        SetTimer(g.hwnd, TM_FLASH, 350, nullptr);
    }
    int msgBox(const std::wstring& text, const wchar_t* title, UINT flags) {
        g.dialogOpen = true;  // tell the hotkey handler to stand down
        int r = MessageBoxW(g.hwnd, text.c_str(), title, flags);
        g.dialogOpen = false;
        return r;
    }

    // ---------------------------------------------------------------- GDI helpers
    struct Brush {
        HBRUSH h;
        explicit Brush(COLORREF c) : h(CreateSolidBrush(c)) {}
        ~Brush() { DeleteObject(h); }
    };
    struct Pen {
        HPEN h;
        explicit Pen(COLORREF c, int w = 1) : h(CreatePen(PS_SOLID, w, c)) {}
        ~Pen() { DeleteObject(h); }
    };
    struct Select {  // selects an object into a DC and restores the previous one on scope exit
        HDC dc;
        HGDIOBJ old;
        Select(HDC d, HGDIOBJ o) : dc(d), old(SelectObject(d, o)) {}
        ~Select() { SelectObject(dc, old); }
    };
    struct DblBuf {  // double-buffered WM_PAINT: draw into mem, blit on scope exit
        HWND h;
        PAINTSTRUCT ps;
        HDC dc, mem;
        HBITMAP bmp;
        HGDIOBJ old;
        RECT rc;
        explicit DblBuf(HWND w) : h(w) {
            dc = BeginPaint(h, &ps);
            GetClientRect(h, &rc);
            mem = CreateCompatibleDC(dc);
            bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            old = SelectObject(mem, bmp);
        }
        ~DblBuf() {
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(h, &ps);
        }
    };

    void fillRect(HDC dc, const RECT& r, COLORREF c) { Brush b(c); FillRect(dc, &r, b.h); }
    void roundBox(HDC dc, const RECT& r, int d, HBRUSH br, HPEN pen) {
        Select sb(dc, br), sp(dc, pen);
        RoundRect(dc, r.left, r.top, r.right, r.bottom, d, d);
    }
    void drawText(HDC dc, const std::wstring& t, RECT r, UINT fmt) {
        DrawTextW(dc, t.c_str(), -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | fmt);
    }

    // Per-window state stored in GWLP_USERDATA; T is constructed from CreateWindow's lpParam.
    template <class T> T* state(HWND h) { return (T*)GetWindowLongPtrW(h, GWLP_USERDATA); }
    template <class T> LRESULT lifecycle(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR) new T(((CREATESTRUCTW*)l)->lpCreateParams));
        else { delete state<T>(h); SetWindowLongPtrW(h, GWLP_USERDATA, 0); }
        return DefWindowProcW(h, m, w, l);
    }

    // ------------------------------------------------ custom: DMEBtn (btn/check/field)
    struct BtnInit { int kind; bool onCard, bold; int radius; };  // kind: 0 button, 1 checkbox, 2 field
    struct BtnState : BtnInit {
        bool checked = false, hover = false, down = false, tracking = false;
        explicit BtnState(void* p) : BtnInit(*(BtnInit*)p) {}
    };

    void paintBtn(HWND h, const BtnState& s) {
        DblBuf b(h);
        FillRect(b.mem, &b.rc, s.onCard ? g_brCard : g_brBg);
        SetBkMode(b.mem, TRANSPARENT);
        SetTextColor(b.mem, g_th.fg);
        SelectObject(b.mem, s.bold ? g.fBold : g.fNormal);
        RECT rc = b.rc;
        if (s.kind == 1) {
            int bs = S(14), by = (rc.bottom - bs) / 2;
            Pen border(g_th.border);
            roundBox(b.mem, { 0, by, bs, by + bs }, S(4), g_brEntry, border.h);
            if (s.checked) {
                Pen mark(g_th.fg, std::max(2, S(2)));
                Select sel(b.mem, mark.h);
                MoveToEx(b.mem, S(3), by + S(7), nullptr);
                LineTo(b.mem, S(6), by + S(10));
                LineTo(b.mem, S(11), by + S(4));
            }
            drawText(b.mem, getText(h), { bs + S(6), 0, rc.right, rc.bottom }, DT_LEFT);
        }
        else {
            COLORREF fill = s.kind == 2 ? g_th.entry : (s.hover || s.down ? g_th.btnActive : g_th.btn);
            Brush br(fill);
            Pen pen(fill);
            roundBox(b.mem, rc, S(s.radius) * 2, br.h, pen.h);
            if (s.down && s.kind == 0) OffsetRect(&rc, 0, 1);
            drawText(b.mem, getText(h), rc, DT_CENTER);
        }
    }

    LRESULT CALLBACK BtnProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* s = state<BtnState>(h);
        auto redraw = [&] { InvalidateRect(h, nullptr, FALSE); };
        switch (m) {
        case WM_NCCREATE: case WM_NCDESTROY: return lifecycle<BtnState>(h, m, w, l);
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: if (s) paintBtn(h, *s); else ValidateRect(h, nullptr); return 0;
        case WM_SETTEXT: {
            LRESULT r = DefWindowProcW(h, m, w, l);
            redraw();
            return r;
        }
        case BM_GETCHECK: return s && s->checked ? BST_CHECKED : BST_UNCHECKED;
        case BM_SETCHECK: if (s) { s->checked = w == BST_CHECKED; redraw(); } return 0;
        case WM_MOUSEMOVE:
            if (s && !s->hover) {
                s->hover = true;
                if (!s->tracking) {
                    TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, h, 0 };
                    TrackMouseEvent(&t);
                    s->tracking = true;
                }
                redraw();
            }
            return 0;
        case WM_MOUSELEAVE: if (s) { s->hover = s->tracking = false; redraw(); } return 0;
        case WM_LBUTTONDOWN: if (s) { s->down = true; SetCapture(h); redraw(); } return 0;
        case WM_LBUTTONUP: {
            if (!s) return 0;
            bool was = s->down;
            s->down = false;
            if (GetCapture() == h) ReleaseCapture();
            redraw();
            RECT rc;
            GetClientRect(h, &rc);
            POINT p{ (short)LOWORD(l), (short)HIWORD(l) };
            if (was && PtInRect(&rc, p)) {
                if (s->kind == 1) s->checked = !s->checked;
                SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), BN_CLICKED), (LPARAM)h);
            }
            return 0;
        }
        case WM_CAPTURECHANGED: if (s) { s->down = false; redraw(); } return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    // ---------------------------------------------------- custom: DMECombo (dropdown)
    struct CmbInit { const wchar_t* const* items; int n; };
    struct CmbState : CmbInit {
        int sel = 0;
        explicit CmbState(void* p) : CmbInit(*(CmbInit*)p) {}
    };

    LRESULT CALLBACK ComboProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* s = state<CmbState>(h);
        switch (m) {
        case WM_NCCREATE: case WM_NCDESTROY: return lifecycle<CmbState>(h, m, w, l);
        case WM_ERASEBKGND: return 1;
        case CB_SETCURSEL:
            if (s) { s->sel = std::clamp((int)w, 0, std::max(0, s->n - 1)); InvalidateRect(h, nullptr, FALSE); }
            return s ? s->sel : -1;
        case CB_GETCURSEL: return s ? s->sel : -1;
        case WM_PAINT: {
            if (!s) { ValidateRect(h, nullptr); return 0; }
            DblBuf b(h);
            FillRect(b.mem, &b.rc, g_brCard);
            Pen border(g_th.entry);
            roundBox(b.mem, b.rc, S(12), g_brEntry, border.h);
            SetBkMode(b.mem, TRANSPARENT);
            SetTextColor(b.mem, g_th.fg);
            SelectObject(b.mem, g.fNormal);
            if (s->sel >= 0 && s->sel < s->n)
                drawText(b.mem, s->items[s->sel], { S(10), 0, b.rc.right - S(24), b.rc.bottom }, DT_LEFT);
            Brush ab(g_th.fg);
            Pen ap(g_th.fg);
            Select sb(b.mem, ab.h), sp(b.mem, ap.h);
            int ax = b.rc.right - S(12), ay = b.rc.bottom / 2;
            POINT tri[3] = { { ax - S(4), ay - S(2) },{ ax + S(4), ay - S(2) },{ ax, ay + S(3) } };
            Polygon(b.mem, tri, 3);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (!s) return 0;
            RECT wr;
            GetWindowRect(h, &wr);
            g.menuW = wr.right - wr.left;
            HMENU menu = CreatePopupMenu();
            for (int i = 0; i < s->n; ++i) AppendMenuW(menu, MF_OWNERDRAW, (UINT_PTR)(ID_MENU_BASE + i), s->items[i]);
            HWND owner = GetParent(h);
            int idx = (int)TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
                wr.left, wr.bottom, 0, owner, nullptr) - ID_MENU_BASE;
            DestroyMenu(menu);
            if (idx >= 0 && idx < s->n && idx != s->sel) {
                s->sel = idx;
                InvalidateRect(h, nullptr, FALSE);
                SendMessageW(owner, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), CBN_SELCHANGE), (LPARAM)h);
            }
            return 0;
        }
        }
        return DefWindowProcW(h, m, w, l);
    }

    // ---------------------------------------------------- custom: DMESlider
    struct SldState {
        int value = 3;
        bool drag = false;
        explicit SldState(void*) {}
    };

    int sliderValueAt(HWND h, int x) {
        RECT rc;
        GetClientRect(h, &rc);
        int x0 = S(10), x1 = rc.right - S(10);
        return std::clamp((int)std::lround((double)(x - x0) / std::max(1, x1 - x0) * 4) + 1, 1, 5);
    }

    LRESULT CALLBACK SliderProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* s = state<SldState>(h);
        auto notify = [&](UINT code) { SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), code), (LPARAM)h); };
        auto change = [&](int v) {
            s->value = v;
            InvalidateRect(h, nullptr, FALSE);
            notify(SLN_CHANGE);
            };
        switch (m) {
        case WM_NCCREATE: case WM_NCDESTROY: return lifecycle<SldState>(h, m, w, l);
        case WM_ERASEBKGND: return 1;
        case SLM_SETPOS: if (s) { s->value = std::clamp((int)w, 1, 5); InvalidateRect(h, nullptr, FALSE); } return 0;
        case SLM_GETPOS: return s ? s->value : 3;
        case WM_GETDLGCODE: return DLGC_WANTARROWS;
        case WM_PAINT: {
            if (!s) { ValidateRect(h, nullptr); return 0; }
            DblBuf b(h);
            FillRect(b.mem, &b.rc, g_brBg);
            int x0 = S(10), x1 = b.rc.right - S(10), cy = b.rc.bottom / 2;
            fillRect(b.mem, { x0, cy - S(2), x1, cy + S(2) }, g_th.entry);
            Select noPen(b.mem, GetStockObject(NULL_PEN));
            auto dot = [&](int x, int r, COLORREF c) {
                Brush br(c);
                Select sb(b.mem, br.h);
                Ellipse(b.mem, x - r, cy - r, x + r, cy + r);
                };
            for (int i = 0; i < 5; ++i) dot(x0 + (x1 - x0) * i / 4, S(3), g_th.btnActive);
            dot(x0 + (x1 - x0) * (s->value - 1) / 4, S(8), g_th.accent);
            return 0;
        }
        case WM_LBUTTONDOWN:
            if (!s) return 0;
            SetFocus(h);
            SetCapture(h);
            s->drag = true;
            change(sliderValueAt(h, (short)LOWORD(l)));
            return 0;
        case WM_MOUSEMOVE:
            if (s && s->drag) {
                int v = sliderValueAt(h, (short)LOWORD(l));
                if (v != s->value) change(v);
            }
            return 0;
        case WM_LBUTTONUP:
            if (s && s->drag) {
                s->drag = false;
                if (GetCapture() == h) ReleaseCapture();
                notify(SLN_RELEASE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (s && s->drag) { s->drag = false; notify(SLN_RELEASE); }  // capture stolen mid-drag
            return 0;
        case WM_KEYDOWN: case WM_KEYUP:
            if (s && (w == VK_LEFT || w == VK_RIGHT || w == VK_DOWN || w == VK_UP)) {
                if (m == WM_KEYUP) notify(SLN_RELEASE);
                else change(std::clamp(s->value + (w == VK_RIGHT || w == VK_UP ? 1 : -1), 1, 5));
                return 0;
            }
            break;
        }
        return DefWindowProcW(h, m, w, l);
    }

    // Edit subclass: Enter/Esc leave the box (so hotkeys / typing don't land in it).
    WNDPROC g_editOrig = nullptr;
    LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if ((m == WM_KEYDOWN || m == WM_CHAR) && (w == VK_RETURN || w == VK_ESCAPE)) {
            if (m == WM_KEYDOWN) SetFocus(GetParent(h));
            return 0;
        }
        return CallWindowProcW(g_editOrig, h, m, w, l);
    }

    // ----------------------------------------------------------- widget factories
    HWND mkLabel(const wchar_t* text, int x, int rowY, int w, bool card, HFONT f = nullptr, int h = 18) {
        HWND l = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, S(x), S(rowY + 4),
            S(w), S(h), g.hwnd, nullptr, g.inst, nullptr);
        SendMessageW(l, WM_SETFONT, (WPARAM)(f ? f : g.fNormal), TRUE);
        if (card) g.cardLabels.insert(l);
        return l;
    }
    HWND mkEdit(int x, int rowY, int w, const std::wstring& text, bool neg = false, bool dec = true) {
        int id = g.nextEditId++;
        HWND h = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL,
            S(x + 6), S(rowY + 4), S(w - 12), S(16), g.hwnd, (HMENU)(INT_PTR)id, g.inst, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)g.fNormal, TRUE);
        SendMessageW(h, EM_SETLIMITTEXT, 12, 0);
        WNDPROC old = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)EditProc);
        if (!g_editOrig) g_editOrig = old;
        g.edits[h] = { neg, dec, text, false, false, RECT{ S(x), S(rowY), S(x + w), S(rowY + 24) } };
        return h;
    }
    HWND mkCtl(int kind, int id, const wchar_t* text, int x, int y, int w, int h, bool card, bool bold, int radius) {
        BtnInit init{ kind, card, bold, radius };
        return CreateWindowExW(0, L"DMEBtn", text, WS_CHILD | WS_VISIBLE, S(x), S(y), S(w), S(h), g.hwnd,
            (HMENU)(INT_PTR)id, g.inst, &init);
    }
    HWND mkBtn(int id, const wchar_t* text, int x, int y, int w, int h, bool card, bool bold = true, int radius = 7) {
        return mkCtl(0, id, text, x, y, w, h, card, bold, radius);
    }
    HWND mkField(int id, const wchar_t* text, int x, int y, int w, int h) {  // looks like a read-only entry
        return mkCtl(2, id, text, x, y, w, h, true, false, 6);
    }
    HWND mkChk(int id, const wchar_t* text, int x, int y, int w, bool card) { return mkCtl(1, id, text, x, y, w, 22, card, false, 0); }
    template <size_t N>
    HWND mkCombo(int id, int x, int y, int w, const wchar_t* const (&items)[N]) {
        CmbInit init{ items, (int)N };
        return CreateWindowExW(0, L"DMECombo", L"", WS_CHILD | WS_VISIBLE, S(x), S(y), S(w), S(24), g.hwnd,
            (HMENU)(INT_PTR)id, g.inst, &init);
    }
    HFONT mkFont(int pt, bool bold, bool italic) {
        return CreateFontW(-MulDiv(pt, g.dpi, 72), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }

    // --------------------------------------------------------------- delay maths
    double rawTotalFromFields() {  // mins/secs/ms boxes -> seconds; unparsable input falls back to 100ms
        double v[3] = {};
        bool ok = true;
        HWND eds[] = { g.minsEd, g.secsEd, g.msEd };
        for (int i = 0; i < 3; ++i) {
            std::wstring t = getText(eds[i]);
            if (!t.empty() && !tryNum(t, v[i])) ok = false;
        }
        if (!ok) { v[0] = v[1] = 0; v[2] = 100; }
        return v[0] * 60.0 + v[1] + v[2] / 1000.0;
    }
    double rawDelaySeconds() {
        bool safe = checked(g.safetyChk);
        if (checked(g.useCpsChk)) {
            double cps = numOf(g.cpsEd, 10.0);
            if (cps <= 0) cps = 10.0;
            return 1.0 / (safe ? std::min(cps, SAFETY_MAX_CPS) : cps);
        }
        double total = rawTotalFromFields();
        return safe ? std::max(total, SAFETY_MIN_DELAY) : total;
    }

    void updateComputedDelay() {
        double total = rawDelaySeconds();
        int m = (int)(total / 60), s = (int)std::fmod(total, 60.0);
        double ms = (total - std::floor(total)) * 1000.0;
        std::wstring out;
        auto add = [&](const std::wstring& part) { out += (out.empty() ? L"" : L" ") + part; };
        if (m) add(std::to_wstring(m) + L"m");
        if (s) add(std::to_wstring(s) + L"s");
        if (ms >= 0.0005) add(trimZeros(ms, 3) + L"ms");
        setText(g.computedLbl, L"= " + (out.empty() ? L"0ms" : out) + L" per click");
    }

    // ---------------------------------------------------------- mode-dependent UI
    void applyModeUI() {
        Mode m = curMode();
        bool timed = m != Mode::Hold, cps = checked(g.useCpsChk), inf = checked(g.infiniteChk);
        show({ g.minsEd, g.secsEd, g.msEd, g.minsLbl, g.secsLbl, g.msLbl }, timed && !cps);
        show({ g.cpsLbl, g.cpsEd }, timed && cps);
        show({ g.computedLbl, g.useCpsChk }, timed);
        show({ g.activeLbl, g.activeEd, g.waitLbl, g.waitEd, g.waitFirstChk }, m == Mode::Loop);
        show({ g.infiniteChk }, m == Mode::Hold);
        show({ g.holdLbl, g.holdEd, g.holdWaitLbl, g.holdWaitEd }, m == Mode::Hold && !inf);
        show({ g.infiniteLbl }, m == Mode::Hold && inf);
        // "Use CPS instead" sits on row 3 in Loop mode and row 0 otherwise
        SetWindowPos(g.useCpsChk, nullptr, S(269), S(m == Mode::Loop ? 271 : 175), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        invalidateAll();
    }

    // Moves the X/Y row and the Pick/Reset buttons so the layout closes up when the Key row is hidden.
    void placeXY(int rowY) {
        auto mv = [](HWND h, int x, int y) {
            SetWindowPos(h, nullptr, S(x), S(y), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            };
        mv(g.xyLbl, 25, rowY + 4);
        const int xs[] = { 95, 155 };
        HWND eds[] = { g.xEd, g.yEd };
        for (int i = 0; i < 2; ++i) {
            mv(eds[i], xs[i] + 6, rowY + 4);
            g.edits[eds[i]].cell = RECT{ S(xs[i]), S(rowY), S(xs[i] + 56), S(rowY + 24) };
        }
        mv(g.pickBtn, 25, rowY + 32);
        mv(g.resetBtn, 147, rowY + 32);
    }
    void applyActionUI() {
        bool key = curAction() == Action::Key;
        show({ g.keyLbl, g.key.btn }, key);
        placeXY(key ? 238 : 206);
        invalidateAll();
    }

    // --------------------------------------------------------------- input guards
    void applyCpsClamp() {
        KillTimer(g.hwnd, TM_CPS);
        if (checked(g.safetyChk) && numOf(g.cpsEd, 0) > SAFETY_MAX_CPS) setText(g.cpsEd, L"100");
    }

    void onEditChange(HWND h) {
        EditInfo& ei = g.edits[h];
        if (ei.busy) return;
        std::wstring val = getText(h);
        std::optional<Joke> err;
        if (!val.empty()) {
            bool neg = val[0] == L'-';
            std::wstring digits = val.substr(neg);
            if (neg && !ei.allowNeg) err = Joke::Minus;
            else {
                size_t dot = digits.find(L'.');
                bool hasDot = dot != std::wstring::npos;
                if (hasDot) digits.erase(dot, 1);
                bool allDigits = std::all_of(digits.begin(), digits.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
                if ((hasDot && !ei.allowDec) || !allDigits || digits.size() > 9) err = Joke::Letter;
            }
        }
        if (err) {  // revert to the last valid text
            ei.busy = true;
            setText(h, ei.last);
            ei.busy = false;
            SendMessageW(h, EM_SETSEL, (WPARAM)ei.last.size(), (LPARAM)ei.last.size());
            flash(h);
            showJoke(*err);
        }
        else ei.last = val;
        if (h == g.minsEd || h == g.secsEd || h == g.msEd || h == g.cpsEd) updateComputedDelay();
        if (h == g.cpsEd && checked(g.safetyChk)) SetTimer(g.hwnd, TM_CPS, 600, nullptr);  // debounced clamp
    }

    // ------------------------------------------------------------- start / stop
    void updateStartLabel() {
        if (g.engine->running()) return;
        bool none = g.hk.active || g.hk.val.empty();
        setText(g.startBtn, none ? L"START" : L"START (" + upper(g.hk.val) + L")");
    }
    void setStatus(const std::wstring& t, COLORREF c) {
        g.statusColor = c;
        setText(g.statusLbl, t);
        InvalidateRect(g.statusLbl, nullptr, TRUE);
    }
    void uiIdle() {
        KillTimer(g.hwnd, TM_TICK);
        uint64_t n = g.engine->clickCount();
        setStatus(n ? L"STATUS: IDLE  (" + fmtCount(n) + L" clicks)" : L"STATUS: IDLE", IDLE_GRAY);
        updateStartLabel();
    }
    void tick() {
        if (!g.engine->running()) { uiIdle(); return; }  // run ended on its own
        std::wstring t = L"STATUS: ACTIVE  " + fmtCount(g.engine->clickCount());
        if (g.runMax > 0) t += L" / " + fmtCount(g.runMax);
        if (g.runTimer > 0) {
            double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.runStart).count();
            t += L" \u00b7 " + std::to_wstring(std::llround(std::max(0.0, g.runTimer - el))) + L"s left";
        }
        setStatus(t, g_th.accent);
        SetTimer(g.hwnd, TM_TICK, 150, nullptr);
    }

    // ----------------------------------------------------- hotkey / key capture
    void cancelPick(Picker& p) {
        p.active = false;
        setText(p.btn, p.val);
        updateStartLabel();
    }
    void cancelPicks() { for (Picker* p : { &g.hk, &g.key }) if (p->active) cancelPick(*p); }
    void startPick(Picker& p) {
        if (p.active) return;
        cancelPicks();
        SetFocus(g.hwnd);  // keystrokes must not also land in a number box
        p.active = true;
        setText(p.btn, L"...");
        updateStartLabel();
    }
    void finishPick(Picker& p, const std::wstring& name) {
        p.active = false;
        p.val = name;
        setText(p.btn, name);
        if (&p == &g.hk) g.hotkeyVk = resolveVk(name);
        updateStartLabel();
    }
    Picker* activePicker() { return g.hk.active ? &g.hk : g.key.active ? &g.key : nullptr; }

    // ---------------------------------------------------------- validate + start
    bool fixZeroFields() {
        Mode m = curMode();
        if (m != Mode::Hold) {
            if (checked(g.useCpsChk)) {
                if (isZero(g.cpsEd)) { flash(g.cpsEd); showJoke(Joke::ZeroCps); return false; }
            }
            else if (rawTotalFromFields() <= 0) {
                for (HWND e : { g.minsEd, g.secsEd, g.msEd }) flash(e);
                showJoke(Joke::ZeroDelay);
                return false;
            }
        }
        bool resetToOne = false, infiniteOn = false;
        auto zeroToOne = [&](HWND e) {
            if (!isZero(e)) return;
            flash(e);
            setText(e, L"1");
            resetToOne = true;
            };
        if (m == Mode::Loop) zeroToOne(g.activeEd);
        if (m == Mode::Hold && !checked(g.infiniteChk)) {
            zeroToOne(g.holdEd);
            if (isZero(g.holdWaitEd)) {  // a Wait of 0 means hold forever
                flash(g.holdWaitEd);
                setChecked(g.infiniteChk, true);
                setText(g.holdWaitEd, L"2.0");
                applyModeUI();
                infiniteOn = true;
            }
        }
        if (resetToOne) { showJoke(Joke::Zero); return false; }
        if (infiniteOn) {
            showHint(L"A Wait of 0 means hold forever, so \u221e Infinite is now on. Press START again.");
            return false;
        }
        return true;
    }

    bool checkSafetyBeforeStart() {
        if (!checked(g.safetyChk) || curMode() == Mode::Hold) return true;  // Hold ignores the click delay
        std::wstring what;
        bool cps = checked(g.useCpsChk);
        if (cps) {
            double v = numOf(g.cpsEd, 10.0);
            if (v > SAFETY_MAX_CPS)
                what = L"You're starting at " + trimZeros(v, 6) + L" clicks per second, above Safety Mode's 100 CPS cap.";
        }
        else if (double total = rawTotalFromFields(); total < SAFETY_MIN_DELAY)
            what = L"You're starting at a click delay of " + trimZeros(total * 1000, 3) + L"ms, under Safety Mode's 10ms minimum.";
        if (!what.empty()) {
            std::wstring body = what + L"\n\nVery high click speeds can also cause system lag, an unresponsive UI, "
                L"or performance issues in some games/programs.\n\nDisable Safety Mode and start at the " +
                (cps ? L"higher" : L"faster") + L" speed anyway?";
            if (msgBox(body, L"Safety Mode Warning", MB_YESNO | MB_ICONWARNING) != IDYES) return false;
            setChecked(g.safetyChk, false);
        }
        updateComputedDelay();
        return true;
    }

    ClickConfig snapshotConfig() {  // read every control ONCE, on the UI thread
        ClickConfig c;
        c.mode = curMode();
        c.action = curAction();
        c.key = trim(g.key.val);
        if (c.action == Action::Key) c.vk = resolveVk(c.key);
        int x = (int)std::lround(numOf(g.xEd, 0)), y = (int)std::lround(numOf(g.yEd, 0));
        if (x || y) c.pos = POINT{ x, y };  // 0,0 = click at the cursor
        c.delay = std::max(rawDelaySeconds(), MIN_DELAY);
        c.active = std::max(numOf(g.activeEd, 5.0), 0.001);
        c.wait = numOf(g.waitEd, 5.0);
        c.waitFirst = checked(g.waitFirstChk);
        c.holdDur = std::max(numOf(g.holdEd, 5.0), 0.001);
        c.holdWait = numOf(g.holdWaitEd, 2.0);
        c.holdInfinite = checked(g.infiniteChk);
        c.timer = std::max(0.0, numOf(g.timerEd, 0.0));
        c.maxClicks = (uint64_t)std::floor(std::max(0.0, numOf(g.maxClicksEd, 0.0)));
        c.pollLevel = pollLevel();
        return c;
    }

    bool conflictsWithHotkey(const ClickConfig& c) {
        if (g.hk.val.empty()) return false;
        if (c.vk) return g.hotkeyVk == c.vk;
        return g.hk.val.size() == 1 && lower(c.key).find(g.hk.val) != std::wstring::npos;
    }

    void startClicking() {
        if (g.dialogOpen) return;
        cancelPicks();  // don't start with "..." as the key
        if (!fixZeroFields() || !checkSafetyBeforeStart()) return;
        ClickConfig cfg = snapshotConfig();
        if (cfg.action == Action::Key) {
            std::wstring text, title;
            if (cfg.key.empty()) { title = L"No key set"; text = L"Enter a key to press in the Key field."; }
            else if (cfg.mode == Mode::Hold && !cfg.vk) {
                title = L"Unknown key";
                text = L"'" + cfg.key + L"' can't be held. Hold Mode needs a single known key (e.g. 'w', 'space', 'shift').";
            }
            else if (conflictsWithHotkey(cfg)) {
                title = L"Key conflict";
                text = L"The key to press is the same as the start/stop hotkey.\nPick a different hotkey or a different key.";
            }
            if (!title.empty()) { msgBox(text, title.c_str(), MB_OK | MB_ICONERROR); return; }
        }
        g.engine->start(cfg);
        g.runStart = std::chrono::steady_clock::now();
        g.runTimer = cfg.timer;
        g.runMax = cfg.mode == Mode::Hold ? 0 : cfg.maxClicks;  // click limit doesn't apply to Hold Mode
        setText(g.startBtn, L"STOP");
        tick();
    }
    void stopClicking() {
        g.engine->stop();  // worker releases any held key/button itself
        uiIdle();
    }
    void toggleClicking() { g.engine->running() ? stopClicking() : startClicking(); }

    void onFinished(uint64_t id) {
        if (id != g.engine->currentId()) return;  // stale callback from an older run
        uiIdle();
        StopReason r = g.engine->reason();
        if (r == StopReason::Timer || r == StopReason::Count)
            PlaySoundW(L"SystemExclamation", nullptr, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
        if (r == StopReason::Count) showHint(L"Reached " + fmtCount(g.runMax) + L" clicks. Stopped.", 5000);
        else if (r == StopReason::Error) showHint(L"The click engine stopped because of an error: " + fromUtf8(g.engine->lastError()), 8000);
    }

    // ----------------------------------------------------------- global hooks
    LRESULT CALLBACK KbHook(int code, WPARAM w, LPARAM l) {
        if (code == HC_ACTION) {
            auto* k = (KBDLLHOOKSTRUCT*)l;
            if (!(k->flags & LLKHF_INJECTED)) {  // ignore our own simulated presses
                int vk = (int)k->vkCode;
                if (w == WM_KEYDOWN || w == WM_SYSKEYDOWN) {
                    if (g.heldKeys.insert(vk).second)  // false = OS auto-repeat
                        PostMessageW(g.hwnd, WM_APP_KEY, (WPARAM)vk, 0);
                }
                else if (w == WM_KEYUP || w == WM_SYSKEYUP) g.heldKeys.erase(vk);
            }
        }
        return CallNextHookEx(nullptr, code, w, l);
    }

    LRESULT CALLBACK MouseHook(int code, WPARAM w, LPARAM l) {
        if (code == HC_ACTION && w == WM_LBUTTONDOWN && g.pickingLocation) {
            auto* m = (MSLLHOOKSTRUCT*)l;
            PostMessageW(g.hwnd, WM_APP_PICKED, (WPARAM)m->pt.x, (LPARAM)m->pt.y);
            return 1;  // swallow the click so it doesn't hit the window underneath
        }
        return CallNextHookEx(nullptr, code, w, l);
    }

    void endPickLocation() {
        g.pickingLocation = false;
        KillTimer(g.hwnd, TM_PICK);
        if (g.mouseHook) { UnhookWindowsHookEx(g.mouseHook); g.mouseHook = nullptr; }
        setText(g.pickBtn, L"Pick Coordinates");
        ShowWindow(g.hwnd, SW_SHOW);
        SetForegroundWindow(g.hwnd);
    }
    void startPickLocation() {
        if (g.pickingLocation) return;
        g.pickingLocation = true;
        setText(g.pickBtn, L"Click anywhere...");
        ShowWindow(g.hwnd, SW_HIDE);
        SetTimer(g.hwnd, TM_PICK, 300, nullptr);  // let the window disappear before listening
    }

    // True when the user is typing in one of our number boxes and the hotkey is a plain
    // character key, so pressing it should type into the box instead of toggling the clicker.
    bool typingConflictsWithHotkey(int vk) {
        bool character = (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || vk == VK_SPACE;
        HWND f = GetFocus();
        return character && f && g.edits.count(f);
    }

    void handleKey(int vk) {  // UI thread
        if (g.pickingLocation) { if (vk == VK_ESCAPE) endPickLocation(); return; }
        if (Picker* p = activePicker()) {
            if (vk == VK_ESCAPE) { cancelPick(*p); return; }
            std::wstring name = vkName(vk);
            if (name.empty() || resolveVk(name) != vk) {  // must round-trip to the same key
                cancelPick(*p);
                showHint(L"That key can't be used here. Try another key.");
            }
            else finishPick(*p, name);
            return;
        }
        if (g.hotkeyVk == vk && !g.dialogOpen && !typingConflictsWithHotkey(vk)) toggleClicking();
    }

    // ------------------------------------------------------------------- polling
    void updatePollingLabel() {
        setText(g.pollValLbl, POLLING_NAMES[pollLevel() - 1]);
        InvalidateRect(g.pollValLbl, nullptr, TRUE);
    }
    void onPollingRelease() {
        int lvl = pollLevel();
        if (lvl >= 4 && lvl > g.pollConfirmed) {
            std::wstring b = L"Polling Rate " + std::to_wstring(lvl) +
                L" gives more accurate click timing, but it uses a lot more CPU and can make your PC, "
                L"this window, and your games feel much laggier.\n\n"
                L"This is meant for good/high-end PCs only.\n\n"
                L"Use this polling rate anyway?";
            if (msgBox(b, L"High Polling Rate", MB_YESNO | MB_ICONWARNING) != IDYES) {
                SendMessageW(g.slider, SLM_SETPOS, (WPARAM)g.pollConfirmed, 0);
                updatePollingLabel();
                return;
            }
        }
        g.pollConfirmed = lvl;
        updatePollingLabel();
    }

    // ---------------------------------------------------------------- theme/fade
    void applyTheme() {
        auto recolor = [] {
            setTheme(checked(g.darkChk));
            updatePollingLabel();
            invalidateAll();
            if (g.helpWin) {
                SetWindowTheme(GetWindow(g.helpWin, GW_CHILD), g_th.dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
                RedrawWindow(g.helpWin, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            }
            };
        if (!g.themeReady) { g.themeReady = true; recolor(); return; }
        g.alpha = 74;  // recolor while nearly transparent, then ease back in
        SetLayeredWindowAttributes(g.hwnd, 0, (BYTE)g.alpha, LWA_ALPHA);
        recolor();
        UpdateWindow(g.hwnd);
        SetTimer(g.hwnd, TM_FADE, 15, nullptr);
    }

    void resizeWindow() {
        RECT r{ 0, 0, S(CLIENT_W), S(g.settingsVisible ? HEIGHT_FULL : HEIGHT_COMPACT) };
        AdjustWindowRectEx(&r, (DWORD)GetWindowLongPtrW(g.hwnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(g.hwnd, GWL_EXSTYLE));
        SetWindowPos(g.hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    void toggleSettings() {
        g.settingsVisible = !g.settingsVisible;
        show({ g.darkChk, g.safetyChk, g.pollLbl, g.slider, g.pollValLbl }, g.settingsVisible);
        resizeWindow();
        invalidateAll();
    }

    Settings collectSettings() {
        Settings s;
        s.clickMins = getText(g.minsEd); s.clickSecs = getText(g.secsEd); s.clickMs = getText(g.msEd);
        s.useCps = checked(g.useCpsChk); s.cps = getText(g.cpsEd);
        s.speedMode = MODE_NAMES[(int)curMode()];
        s.activeTime = getText(g.activeEd); s.waitTime = getText(g.waitEd);
        s.loopWaitFirst = checked(g.waitFirstChk);
        s.actionType = ACTION_NAMES[(int)curAction()];
        s.targetKey = g.key.val; s.startKey = g.hk.val;
        s.timerSeconds = getText(g.timerEd);
        s.maxClicks = getText(g.maxClicksEd);
        s.mainX = getText(g.xEd); s.mainY = getText(g.yEd);
        s.holdDuration = getText(g.holdEd); s.holdWait = getText(g.holdWaitEd);
        s.holdInfinite = checked(g.infiniteChk);
        s.pollingRate = pollLevel();
        s.darkMode = checked(g.darkChk); s.safetyMode = checked(g.safetyChk);
        return s;
    }

    // ---------------------------------------------------------------- help window
    const wchar_t* HELP_TEXT =
        L"FE AUTO CLICKER \u2014 HOW IT WORKS\n\n"
        L"Settings are read when you press START. Changing a value while a run is in progress does not affect "
        L"that run; stop and start again to apply it.\n\n"
        L"CLICK SPEED CONFIGURATION\n"
        L"Set the delay between clicks using mins / secs / milliseconds. The mode dropdown controls how that "
        L"delay is used:\n\n"
        L"  Normal Click \u2014 clicks repeatedly, waiting the configured delay between each click, until you stop it.\n\n"
        L"  Loop Macro Mode \u2014 clicks using the same delay, but only for the 'Active (s)' duration, then pauses "
        L"for 'Wait (s)', then repeats. Check 'Wait First' to wait before the very first burst of clicks.\n\n"
        L"  Hold Mode \u2014 presses and holds the button/key instead of clicking. 'Hold (s)' is how long it stays "
        L"held, 'Wait (s)' is the pause before it holds again. Check 'Infinite' to hold until you stop it. "
        L"Setting Wait to 0 switches to Infinite.\n\n"
        L"USE CPS INSTEAD\n"
        L"Shown in Mode Parameters for Normal Click and Loop Macro Mode. Replaces the mins/secs/milliseconds "
        L"fields with a single Clicks Per Second value. If the delay is all zeros (or CPS is 0), the "
        L"autoclicker won't start.\n\n"
        L"CLICK OPTIONS\n"
        L"Action picks what gets pressed: Left Click, Right Click, or a Keyboard Key. For Keyboard Key, click "
        L"the Key box, then press the key you want to use (like space, f5, a, up); Escape cancels. Keys the app "
        L"can't send are rejected.\n\n"
        L"X/Y are the screen coordinates clicks are sent to. Leave both at 0 to click wherever your cursor "
        L"already is. 'Pick Coordinates' lets you click anywhere to capture a position (Esc cancels). 'Reset' "
        L"sets X/Y back to 0.\n\n"
        L"HOTKEY & TIMER CONFIGURATION\n"
        L"The hotkey starts/stops clicking from anywhere, even outside this window. Click the Hotkey box, then "
        L"press the key you want; Escape cancels. Holding the hotkey down does not re-trigger it. If the hotkey "
        L"is a letter, number or space key, it is ignored while you are typing in a number box. The hotkey "
        L"cannot be the same as the key being pressed. Timer (s) stops clicking automatically after that many "
        L"seconds (0 = run until stopped) and plays an alarm when it does. Clicks (0=\u221e) stops after exactly "
        L"that many clicks (0 = no limit, not used in Hold Mode) and plays the same alarm. If both are set, "
        L"whichever is reached first wins. While running, the status line shows the click count (and the "
        L"limit) and the time remaining.\n\n"
        L"SETTINGS\n"
        L"Dark Theme switches the colour scheme.\n\n"
        L"Safety Mode caps clicking at 100 CPS / 10ms delay. You'll be asked before it is turned off if you "
        L"start above that limit. It does not apply to Hold Mode.\n\n"
        L"Polling Rate (1-5) controls how precisely the click timing is kept. Low levels mostly sleep between "
        L"clicks (light on CPU, slightly less accurate). Higher levels spend more of each delay actively "
        L"spinning.\n\n"
        L"  1 \u2014 Lowest CPU use, least accurate.\n"
        L"  2 \u2014 Light.\n"
        L"  3 \u2014 Balanced (default).\n"
        L"  4 \u2014 High accuracy, noticeably more CPU use.\n"
        L"  5 \u2014 Maximum accuracy. Busy-waits delays under 250ms, so it uses the most CPU and can make your "
        L"PC feel laggy.\n\n"
        L"Levels 4 and 5 are meant for good/high-end PCs only. Polling Rate only affects click timing; Hold Mode "
        L"is unaffected.\n\n"
        L"Your settings are saved to %APPDATA%\\FEAutoClicker\\config.json.";

    LRESULT CALLBACK HelpProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        static HWND edit = nullptr, close = nullptr;
        switch (m) {
        case WM_CREATE: {
            std::wstring t;
            for (const wchar_t* p = HELP_TEXT; *p; ++p) {
                if (*p == L'\n') t += L'\r';
                t += *p;
            }
            edit = CreateWindowExW(0, L"EDIT", t.c_str(),
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                0, 0, 10, 10, h, nullptr, g.inst, nullptr);
            SendMessageW(edit, WM_SETFONT, (WPARAM)g.fNormal, TRUE);
            SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(8), S(8)));
            SendMessageW(edit, EM_SETSEL, 0, 0);  // otherwise the whole text starts out highlighted
            SetWindowTheme(edit, g_th.dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
            BtnInit init{ 0, false, true, 7 };
            close = CreateWindowExW(0, L"DMEBtn", L"Close", WS_CHILD | WS_VISIBLE, 0, 0, S(90), S(28), h,
                (HMENU)(INT_PTR)ID_HELP_CLOSE, g.inst, &init);
            return 0;
        }
        case WM_SIZE: {
            int cw = LOWORD(l), ch = HIWORD(l);
            MoveWindow(edit, S(10), S(10), cw - S(20), ch - S(58), TRUE);
            MoveWindow(close, (cw - S(90)) / 2, ch - S(38), S(90), S(28), TRUE);
            return 0;
        }
        case WM_ERASEBKGND: {
            RECT rc;
            GetClientRect(h, &rc);
            FillRect((HDC)w, &rc, g_brBg);
            return 1;
        }
        case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT:
            SetTextColor((HDC)w, g_th.fg);
            SetBkColor((HDC)w, g_th.card);
            return (LRESULT)g_brCard;
        case WM_COMMAND: if (LOWORD(w) == ID_HELP_CLOSE) DestroyWindow(h); return 0;
        case WM_DESTROY: g.helpWin = nullptr; return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    void showHelp() {
        if (g.helpWin) { SetForegroundWindow(g.helpWin); return; }
        RECT r{ 0, 0, S(480), S(600) };
        DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
        AdjustWindowRectEx(&r, st, FALSE, 0);
        g.helpWin = CreateWindowExW(0, L"DMEHelp", L"How Everything Works", st | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
            r.right - r.left, r.bottom - r.top, g.hwnd, nullptr, g.inst, nullptr);
    }

    // --------------------------------------------------------------- build the UI
    void buildUI(const Settings& st) {
        g.fNormal = mkFont(9, false, false);
        g.fBold = mkFont(9, true, false);
        g.fTitle = mkFont(11, true, false);
        g.fItalic = mkFont(8, false, true);

        struct { const wchar_t* title; int x, y, w, h; } cards[] = {
            { L"Click Speed Configuration", 15, 44, 480, 96 },{ L"Click Options", 15, 148, 236, 150 },
            { L"Mode Parameters", 259, 148, 236, 150 },{ L"Hotkey & Timer Configuration", 15, 306, 480, 56 } };
        for (auto& c : cards)
            g.cards.push_back({ std::wstring(L" ") + c.title + L" ", RECT{ S(c.x), S(c.y), S(c.x + c.w), S(c.y + c.h) } });

        // header
        g.title = mkLabel(upper(std::wstring(APP_NAME) + L" " + APP_VERSION).c_str(), 15, 8, 380, false, g.fTitle);
        g.settingsBtn = mkBtn(ID_SETTINGS, L"\u2699 Settings", 410, 10, 85, 24, false);

        // click speed
        g.modeCombo = mkCombo(ID_MODE, 25, 69, 134, MODE_NAMES);
        g.computedLbl = mkLabel(L"", 170, 68, 320, true, g.fItalic);
        g.minsEd = mkEdit(25, 100, 44, st.clickMins);
        g.minsLbl = mkLabel(L"mins", 73, 100, 32, true);
        g.secsEd = mkEdit(107, 100, 44, st.clickSecs);
        g.secsLbl = mkLabel(L"secs", 155, 100, 30, true);
        g.msEd = mkEdit(187, 100, 56, st.clickMs);
        g.msLbl = mkLabel(L"milliseconds", 247, 100, 90, true);
        g.cpsLbl = mkLabel(L"Clicks Per Second:", 25, 100, 118, true);
        g.cpsEd = mkEdit(145, 100, 70, st.cps);

        // click options (X/Y row and buttons are repositioned by applyActionUI)
        mkLabel(L"Action:", 25, 174, 60, true);
        g.actionCombo = mkCombo(ID_ACTION, 95, 175, 130, ACTION_NAMES);
        g.keyLbl = mkLabel(L"Key:", 25, 206, 60, true);
        g.key.btn = mkField(ID_KEYBTN, st.targetKey.c_str(), 95, 206, 90, 24);
        g.xyLbl = mkLabel(L"X/Y:", 25, 238, 60, true);
        g.xEd = mkEdit(95, 238, 56, st.mainX, true, false);
        g.yEd = mkEdit(155, 238, 56, st.mainY, true, false);
        g.pickBtn = mkBtn(ID_PICK, L"Pick Coordinates", 25, 270, 118, 22, true);
        g.resetBtn = mkBtn(ID_RESET, L"Reset", 147, 270, 50, 22, true);

        // mode parameters (rows at y = 174 / 206 / 238 / 270)
        g.activeLbl = mkLabel(L"Active (s):", 269, 174, 75, true);
        g.activeEd = mkEdit(349, 174, 70, st.activeTime);
        g.waitLbl = mkLabel(L"Wait (s):", 269, 206, 75, true);
        g.waitEd = mkEdit(349, 206, 70, st.waitTime);
        g.waitFirstChk = mkChk(ID_WAITFIRST, L"Wait First", 269, 239, 200, true);
        g.holdLbl = mkLabel(L"Hold (s):", 269, 174, 75, true);
        g.holdEd = mkEdit(349, 174, 70, st.holdDuration);
        g.holdWaitLbl = mkLabel(L"Wait (s):", 269, 206, 75, true);
        g.holdWaitEd = mkEdit(349, 206, 70, st.holdWait);
        g.infiniteChk = mkChk(ID_INFINITE, L"\u221e Infinite", 269, 239, 200, true);
        g.infiniteLbl = mkLabel(L"Holding infinitely...", 269, 174, 200, true, g.fBold);
        g.useCpsChk = mkChk(ID_USECPS, L"Use CPS instead", 269, 175, 200, true);

        // hotkey + timer + click limit
        mkLabel(L"Hotkey:", 25, 330, 48, true);
        g.hk.btn = mkField(ID_HOTKEY, st.startKey.c_str(), 73, 330, 70, 24);
        mkLabel(L"Timer (s, 0=\u221e):", 150, 330, 96, true);
        g.timerEd = mkEdit(246, 330, 56, st.timerSeconds);
        g.maxClicksLbl = mkLabel(L"Clicks (0=\u221e):", 308, 330, 84, true);
        g.maxClicksEd = mkEdit(392, 330, 93, st.maxClicks, false, false);

        // start / status / help / hint
        g.startBtn = mkBtn(ID_START, L"START", 17, 372, 110, 30, false);
        g.statusLbl = mkLabel(L"STATUS: IDLE", 140, 378, 300, false, g.fBold);
        g.helpBtn = mkBtn(ID_HELP, L"?", 469, 374, 26, 26, false, true, 13);
        g.hintLbl = mkLabel(L"", 17, 406, 476, false, g.fItalic, 32);

        // settings panel
        g.darkChk = mkChk(ID_DARK, L"Dark Theme", 19, 456, 130, false);
        g.safetyChk = mkChk(ID_SAFETY, L"Safety Mode", 160, 456, 130, false);
        g.pollLbl = mkLabel(L"Polling Rate:", 19, 486, 90, false);
        g.slider = CreateWindowExW(0, L"DMESlider", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, S(112), S(486), S(160), S(24),
            g.hwnd, (HMENU)(INT_PTR)ID_SLIDER, g.inst, nullptr);
        g.pollValLbl = mkLabel(L"", 282, 486, 200, false, g.fBold);

        // restore state
        SendMessageW(g.modeCombo, CB_SETCURSEL, indexOf(MODE_NAMES, st.speedMode), 0);
        SendMessageW(g.actionCombo, CB_SETCURSEL, indexOf(ACTION_NAMES, st.actionType), 0);
        setChecked(g.useCpsChk, st.useCps);
        setChecked(g.waitFirstChk, st.loopWaitFirst);
        setChecked(g.infiniteChk, st.holdInfinite);
        setChecked(g.darkChk, st.darkMode);
        setChecked(g.safetyChk, st.safetyMode);
        SendMessageW(g.slider, SLM_SETPOS, (WPARAM)st.pollingRate, 0);
        g.pollConfirmed = st.pollingRate;
        g.key.val = st.targetKey;
        g.hk.val = st.startKey;
        g.hotkeyVk = resolveVk(st.startKey);

        applyTheme();
        applyModeUI();
        applyActionUI();
        updateComputedDelay();
        updateStartLabel();
        resizeWindow();
    }

    // ------------------------------------------------------------------ main proc
    void paintMain(HWND h) {
        DblBuf b(h);
        FillRect(b.mem, &b.rc, g_brBg);
        SetBkMode(b.mem, TRANSPARENT);

        // Cards look like Tk LabelFrames: flat 1px border running through the middle of the title.
        Brush border(g_th.border);
        {
            Select font(b.mem, g.fBold);
            for (const Card& c : g.cards) {
                FillRect(b.mem, &c.r, g_brCard);
                RECT fr = c.r;
                fr.top += S(8);
                FrameRect(b.mem, &fr, border.h);
                SetBkMode(b.mem, OPAQUE);
                SetBkColor(b.mem, g_th.card);
                SetTextColor(b.mem, g_th.accent);
                TextOutW(b.mem, c.r.left + S(8), c.r.top, c.title.c_str(), (int)c.title.size());
                SetBkMode(b.mem, TRANSPARENT);
            }
        }
        if (g.settingsVisible) {
            RECT sep{ S(15), S(446), S(495), S(447) };
            FillRect(b.mem, &sep, border.h);
        }
        for (auto& [eh, ei] : g.edits) {  // rounded cell behind each visible number box
            if (!IsWindowVisible(eh)) continue;
            RECT r = ei.cell;
            ++r.right;
            ++r.bottom;
            roundBox(b.mem, r, S(12), ei.flashing ? g_brFlash : g_brEntry, (HPEN)GetStockObject(NULL_PEN));
        }
    }

    void onClosing() {
        if (g.closing) return;
        g.closing = true;
        cancelPicks();  // don't persist the "..." placeholder
        if (g.pickingLocation) endPickLocation();
        // Unhook first: the worker's final key-up goes through our own hook, which runs on
        // this thread, and we are about to block on the worker.
        for (HHOOK* hook : { &g.kbHook, &g.mouseHook })
            if (*hook) { UnhookWindowsHookEx(*hook); *hook = nullptr; }
        g.engine->stop(true);  // worker releases held keys before we exit
        saveSettings(collectSettings());
        DestroyWindow(g.hwnd);
    }

    LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paintMain(h); return 0;
        case WM_LBUTTONDOWN: SetFocus(h); return 0;  // click empty space = leave any text box
        case WM_CTLCOLORSTATIC: {
            HWND c = (HWND)l;
            bool card = g.cardLabels.count(c) != 0;
            COLORREF fg = g_th.fg;
            if (c == g.title) fg = g_th.accent;
            else if (c == g.statusLbl) fg = g.statusColor;
            else if (c == g.hintLbl) fg = ORANGE;
            else if (c == g.pollValLbl && pollLevel() >= 4) fg = ORANGE;
            SetTextColor((HDC)w, fg);
            SetBkColor((HDC)w, card ? g_th.card : g_th.bg);
            return (LRESULT)(card ? g_brCard : g_brBg);
        }
        case WM_CTLCOLOREDIT: {
            auto it = g.edits.find((HWND)l);
            bool fl = it != g.edits.end() && it->second.flashing;
            SetTextColor((HDC)w, g_th.fg);
            SetBkColor((HDC)w, fl ? FLASH_CLR : g_th.entry);
            return (LRESULT)(fl ? g_brFlash : g_brEntry);
        }
        case WM_MEASUREITEM: {  // dropdown popup items (owner-drawn so they follow the theme)
            auto* mi = (MEASUREITEMSTRUCT*)l;
            if (mi->CtlType != ODT_MENU) break;
            auto* txt = (const wchar_t*)mi->itemData;
            HDC dc = GetDC(h);
            SIZE sz{};
            {
                Select font(dc, g.fNormal);
                GetTextExtentPoint32W(dc, txt, (int)wcslen(txt), &sz);
            }
            mi->itemWidth = (UINT)std::max(g.menuW - S(4), (int)sz.cx + S(20));
            mi->itemHeight = (UINT)S(22);
            ReleaseDC(h, dc);
            return TRUE;
        }
        case WM_DRAWITEM: {
            auto* d = (DRAWITEMSTRUCT*)l;
            if (d->CtlType != ODT_MENU) break;
            fillRect(d->hDC, d->rcItem, d->itemState & ODS_SELECTED ? g_th.btnActive : g_th.entry);
            SetBkMode(d->hDC, TRANSPARENT);
            SetTextColor(d->hDC, g_th.fg);
            Select font(d->hDC, g.fNormal);
            RECT tr = d->rcItem;
            tr.left += S(10);
            drawText(d->hDC, (const wchar_t*)d->itemData, tr, DT_LEFT);
            return TRUE;
        }
        case WM_COMMAND: {
            int id = LOWORD(w), code = HIWORD(w);
            HWND c = (HWND)l;
            if (c && g.edits.count(c)) {
                if (code == EN_CHANGE) { onEditChange(c); SetTimer(h, TM_IDLE, 15000, nullptr); }
                else if (code == EN_SETFOCUS) SetTimer(h, TM_IDLE, 15000, nullptr);
                else if (code == EN_KILLFOCUS) KillTimer(h, TM_IDLE);
                return 0;
            }
            switch (id) {
            case ID_SETTINGS: toggleSettings(); break;
            case ID_MODE: if (code == CBN_SELCHANGE) { applyModeUI(); updateComputedDelay(); } break;
            case ID_ACTION: if (code == CBN_SELCHANGE) applyActionUI(); break;
            case ID_USECPS: applyModeUI(); updateComputedDelay(); break;
            case ID_INFINITE: applyModeUI(); break;
            case ID_KEYBTN: startPick(g.key); break;
            case ID_HOTKEY: startPick(g.hk); break;
            case ID_PICK: startPickLocation(); break;
            case ID_RESET: setText(g.xEd, L"0"); setText(g.yEd, L"0"); break;
            case ID_START: toggleClicking(); break;
            case ID_HELP: showHelp(); break;
            case ID_DARK: applyTheme(); break;
            case ID_SAFETY: updateComputedDelay(); applyCpsClamp(); break;
            case ID_SLIDER:
                if (code == SLN_CHANGE) updatePollingLabel();
                else if (code == SLN_RELEASE) onPollingRelease();
                break;
            }
            return 0;
        }
        case WM_TIMER:
            if (w != TM_FADE) KillTimer(h, w);  // every other timer is one-shot
            switch (w) {
            case TM_TICK: tick(); break;
            case TM_HINT: setText(g.hintLbl, L""); break;
            case TM_CPS: applyCpsClamp(); break;
            case TM_IDLE: {  // auto-defocus after inactivity so stray keystrokes don't land in a field
                HWND f = GetFocus();
                if (f && g.edits.count(f)) SetFocus(h);
                break;
            }
            case TM_FLASH:
                for (auto& [eh, ei] : g.edits) {
                    if (!ei.flashing) continue;
                    ei.flashing = false;
                    InvalidateRect(h, &ei.cell, FALSE);
                    InvalidateRect(eh, nullptr, TRUE);
                }
                break;
            case TM_FADE:
                g.alpha = std::min(255, g.alpha + 6);  // ~74 -> 255 in ~30 steps x 15ms
                SetLayeredWindowAttributes(h, 0, (BYTE)g.alpha, LWA_ALPHA);
                if (g.alpha >= 255) KillTimer(h, TM_FADE);
                break;
            case TM_PICK:
                if (g.pickingLocation && !g.mouseHook) g.mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, g.inst, 0);
                break;
            }
            return 0;
        case WM_APP_KEY: handleKey((int)w); return 0;
        case WM_APP_FINISHED: onFinished((uint64_t)w); return 0;
        case WM_APP_PICKED:
            if (g.pickingLocation) {
                setText(g.xEd, std::to_wstring((int)w));
                setText(g.yEd, std::to_wstring((int)l));
                endPickLocation();
            }
            return 0;
        case WM_CLOSE: onClosing(); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    void enableDpiAwareness() {  // must happen before any window exists
        bool done = false;
        if (HMODULE sh = LoadLibraryW(L"shcore.dll")) {
            using Fn = HRESULT(WINAPI*)(int);
            if (auto fn = (Fn)(void*)GetProcAddress(sh, "SetProcessDpiAwareness")) done = SUCCEEDED(fn(1));
            FreeLibrary(sh);
        }
        if (!done) SetProcessDPIAware();
    }

    // Loads the app icon: first from the exe's embedded resource (ID 101), then from a loose
    // app_icon.ico next to the exe. cx/cy of 0 with LR_DEFAULTSIZE gives the system's large-icon size.
    HICON loadAppIcon(HINSTANCE inst, int cx, int cy, UINT flags) {
        HICON ic = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(APP_ICON_ID), IMAGE_ICON, cx, cy, flags);
        if (ic) return ic;
        wchar_t buf[MAX_PATH * 2];
        DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
        std::wstring path(buf, n);
        size_t p = path.find_last_of(L"\\/");
        path = (p == std::wstring::npos ? L"" : path.substr(0, p + 1)) + L"app_icon.ico";
        return (HICON)LoadImageW(nullptr, path.c_str(), IMAGE_ICON, cx, cy, flags | LR_LOADFROMFILE);
    }

}  // namespace

int WINAPI WinMain(_In_ HINSTANCE inst, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int) {
    // Only one copy at a time: two instances would both install hooks and fight over the hotkey.
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\FEAutoClicker_SingleInstance");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"FE Auto Clicker is already running.", dme::APP_NAME, MB_OK | MB_ICONINFORMATION);
        CloseHandle(single);
        return 0;
    }

    enableDpiAwareness();
    timeBeginPeriod(1);  // 1ms timer resolution for accurate click timing
    g.inst = inst;
    HDC sdc = GetDC(nullptr);
    g.dpi = std::max(96, GetDeviceCaps(sdc, LOGPIXELSX));
    ReleaseDC(nullptr, sdc);

    Settings st = loadSettings();
    setTheme(st.darkMode);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = loadAppIcon(inst, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = loadAppIcon(inst, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    for (auto [name, proc] : std::initializer_list<std::pair<const wchar_t*, WNDPROC>>{
             { L"DMEBtn", BtnProc },{ L"DMECombo", ComboProc },{ L"DMESlider", SliderProc },
             { L"DMEHelp", HelpProc },{ L"DMEMain", MainProc } }) {
        wc.lpszClassName = name;
        wc.lpfnWndProc = proc;
        RegisterClassExW(&wc);
    }

    g.engine = std::make_unique<ClickEngine>([](uint64_t id) {
        if (g.hwnd) PostMessageW(g.hwnd, WM_APP_FINISHED, (WPARAM)id, 0);  // worker -> UI thread
        });

    g.hwnd = CreateWindowExW(WS_EX_LAYERED, L"DMEMain", (std::wstring(APP_NAME) + L" " + APP_VERSION).c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, nullptr, nullptr, inst, nullptr);
    SetLayeredWindowAttributes(g.hwnd, 0, 255, LWA_ALPHA);
    buildUI(st);  // build + size + theme while hidden
    g.kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, KbHook, inst, 0);
    ShowWindow(g.hwnd, SW_SHOW);
    UpdateWindow(g.hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    timeEndPeriod(1);
    if (single) CloseHandle(single);
    return (int)msg.wParam;
}
