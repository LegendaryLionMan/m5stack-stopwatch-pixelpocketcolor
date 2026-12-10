// ---------------------------------------------------------------------------
//  hw_native.cpp — Windows PC simulator HAL for PIXELPOCKET COLOR.
//
//  Talks to SDL2 only:
//    * audio  : SDL_OpenAudioDevice() + a small software mixer
//    * input  : SDL_AddEventWatch() -> hw::InputEvent
//    * clock  : SDL_GetTicks() / time()
//    * files  : stdio (hex encoded save blob, hand rolled PNG writer)
//
//  The LVGL SDL driver owns the window and the renderer.  The HAL only needs
//  them to map pointer coordinates and to grab screenshots, so both are
//  handed over through hw::set_native_window().
//
//  Input: LVGL's SDL driver runs a 5 ms timer that calls SDL_PollEvent() in
//  a loop and consumes *every* SDL event (it feeds its own mouse / keyboard
//  indevs).  Polling the queue from here as well would make the two
//  consumers steal events from each other, so this file never calls
//  SDL_PollEvent().  Instead an SDL event watcher observes every event on
//  its way into the queue, which leaves the event untouched for LVGL.
//
//  Touch: on the PC the pointer is owned by LVGL (it creates its own indev
//  for it), so the HAL does not report TouchDown / TouchMove / TouchUp.
//  The HAL reports the logical actions the game needs instead:
//  ButtonA / ButtonB / ButtonALong / ButtonBLong / Shake / Step / Key and
//  the quit flag.
//
//  NOTE: this file only builds when the SDL2 headers are reachable.  On the
//  device build (ESP32) it compiles to an empty translation unit so that
//  hw_esp32.cpp stays the single implementation of namespace hw.
// ---------------------------------------------------------------------------
#include "hw/hw_hal.h"

#if defined(__has_include)
#  if __has_include(<SDL.h>)
#    define HW_NATIVE_HAS_SDL 1
#  endif
#endif

#ifdef HW_NATIVE_HAS_SDL

// SDL_main.h would rename main() - the simulator provides its own main().
// The define may already come from the build flags, so guard it.
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <vector>

namespace hw {
namespace {

// ---------------------------------------------------------------------------
//  Configuration
// ---------------------------------------------------------------------------

/// Logical panel resolution of the round AMOLED.
constexpr int kPanelSize = 468;

/// Requested audio device format (8 bit unsigned mono is what the assets use).
constexpr uint32_t kAudioRate = 44100;
constexpr uint16_t kAudioSamples = 1024;

/// Master volume applied by begin().
constexpr uint8_t kDefaultVolume = 160;

/// Peak amplitude of a generated square wave (signed, around the mid point).
constexpr int kToneAmplitude = 64;

/// Maximum number of sources mixed at the same time.
constexpr size_t kMaxSources = 8;

/// Depth of the pending input queue.
constexpr size_t kEventQueueSize = 32;

/// Button timing: identical to the device HAL (hw_esp32.cpp) so the
/// simulator exercises the same contract the watch ships with.
constexpr uint32_t kHoldMs = 380;
constexpr uint32_t kArcadeRepeatStartMs = 160;
constexpr uint32_t kArcadeRepeatIntervalMs = 95;

/// Save blob file (hex encoded, still valid JSON because it is quoted).
constexpr const char * kSaveFile = "./sim_save.json";
constexpr const char * kBackupSaveFile = "./sim_save_backup.json";
constexpr const char * kTempSaveFile = "./sim_save.tmp";
constexpr const char * kBackupTempSaveFile = "./sim_save_backup.tmp";

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------

int hex_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

uint32_t read_blob_file(const char * path, void * buffer, uint32_t max_length) {
    if (path == nullptr || buffer == nullptr || max_length == 0) return 0;
    FILE * file = fopen(path, "rb");
    if (file == nullptr) return 0;

    uint32_t count = 0;
    int high = -1;
    int c = 0;
    while ((c = fgetc(file)) != EOF) {
        const int value = hex_value(c);
        if (value < 0) continue;
        if (high < 0) {
            high = value;
        } else {
            if (count < max_length) {
                static_cast<uint8_t *>(buffer)[count] =
                    static_cast<uint8_t>((high << 4) | value);
            }
            if (count != UINT32_MAX) ++count;
            high = -1;
        }
    }
    fclose(file);
    return count;
}

bool write_blob_file(const char * path, const void * buffer, uint32_t length) {
    if (path == nullptr || buffer == nullptr || length == 0) return false;
    FILE * file = fopen(path, "wb");
    if (file == nullptr) return false;

    bool ok = fputc('"', file) != EOF;
    const uint8_t * bytes = static_cast<const uint8_t *>(buffer);
    for (uint32_t i = 0; ok && i < length; ++i) {
        ok = fprintf(file, "%02x", bytes[i]) == 2;
    }
    if (ok) ok = fputc('"', file) != EOF;
    if (fclose(file) != 0) ok = false;
    if (!ok) std::remove(path);
    return ok;
}

bool replace_blob_file(const char * path, const char * temp_path,
                       const void * buffer, uint32_t length) {
    if (!write_blob_file(temp_path, buffer, length)) return false;
    if (std::remove(path) != 0 && errno != ENOENT) {
        std::remove(temp_path);
        return false;
    }
    if (std::rename(temp_path, path) != 0) {
        std::remove(temp_path);
        return false;
    }
    return true;
}

int clamp_int(int value, int low, int high) {
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

// ---------------------------------------------------------------------------
//  Audio
// ---------------------------------------------------------------------------

/// One playable item: either a PCM clip or a generated square wave tone.
struct Source {
    bool     done = false;
    bool     is_tone = false;
    /// PCM clip (8 bit unsigned mono, 128 = silence).
    const uint8_t * data = nullptr;
    uint32_t length = 0;
    uint32_t rate = 11025;
    double   pos = 0.0;      ///< fractional read position inside the clip
    /// Square wave tone.
    double   phase = 0.0;    ///< 0..1 within the current period
    float    frequency = 0.0f;
    uint32_t samples_left = 0;
};

/// Guards the source list (the mixer runs on the SDL audio thread).
std::mutex s_sources_mutex;
std::vector<Source> s_sources;

/// The audio device and the rate it actually runs at.
SDL_AudioDeviceID s_audio_device = 0;
uint32_t          s_device_rate = kAudioRate;

/// Master volume, 0..255.
std::atomic<uint8_t> s_volume{kDefaultVolume};

/// Software mixer: mixes every active source into the device buffer.
void SDLCALL audio_callback(void * /*userdata*/, Uint8 * stream, int len) {
    const int volume = static_cast<int>(s_volume.load());

    std::lock_guard<std::mutex> guard(s_sources_mutex);

    for (int i = 0; i < len; ++i) {
        int mixed = 0;  // signed, 0 == silence

        for (Source & src : s_sources) {
            if (src.done) {
                continue;
            }

            if (src.is_tone) {
                src.phase += static_cast<double>(src.frequency) /
                             static_cast<double>(s_device_rate);
                while (src.phase >= 1.0) {
                    src.phase -= 1.0;
                }
                mixed += (src.phase < 0.5) ? kToneAmplitude : -kToneAmplitude;
                if (src.samples_left > 0) {
                    --src.samples_left;
                    if (src.samples_left == 0) {
                        src.done = true;
                    }
                }
                continue;
            }

            const uint32_t index = static_cast<uint32_t>(src.pos);
            if (index >= src.length) {
                src.done = true;
                continue;
            }
            mixed += static_cast<int>(src.data[index]) - 128;

            // Nearest neighbour resampling from the clip rate to the device
            // rate.
            src.pos += static_cast<double>(src.rate) /
                       static_cast<double>(s_device_rate);
        }

        int scaled = (mixed * volume) / 255;
        scaled = clamp_int(scaled, -128, 127);
        stream[i] = static_cast<Uint8>(scaled + 128);
    }

    // Drop finished sources (compacting in place, no allocation).
    size_t keep = 0;
    for (size_t i = 0; i < s_sources.size(); ++i) {
        if (!s_sources[i].done) {
            if (keep != i) {
                s_sources[keep] = s_sources[i];
            }
            ++keep;
        }
    }
    s_sources.resize(keep);
}

/// Append a source to the mix queue, dropping the oldest one when full.
void queue_source(const Source & src) {
    std::lock_guard<std::mutex> guard(s_sources_mutex);
    if (s_sources.size() >= kMaxSources) {
        s_sources.erase(s_sources.begin());
    }
    s_sources.push_back(src);
}

// ---------------------------------------------------------------------------
//  Input
// ---------------------------------------------------------------------------

/// Pending input events - poll_input() returns one event per call.
struct EventQueue {
    InputEvent items[kEventQueueSize];
    size_t head = 0;
    size_t count = 0;

    void push(const InputEvent & ev) {
        if (count >= kEventQueueSize) {
            // Full: drop the oldest event, the newest one matters more.
            head = (head + 1) % kEventQueueSize;
            --count;
        }
        items[(head + count) % kEventQueueSize] = ev;
        ++count;
    }

    bool pop(InputEvent * out) {
        if (count == 0 || out == nullptr) {
            return false;
        }
        *out = items[head];
        head = (head + 1) % kEventQueueSize;
        --count;
        return true;
    }
};

/// Protects the event queue (the SDL event watcher runs on the SDL thread).
std::mutex s_queue_mutex;
EventQueue s_queue;

/// The window / renderer handed over by the application.
SDL_Window * s_window = nullptr;
SDL_Renderer * s_renderer = nullptr;
bool s_screenshot_blank = false;  // last save_screenshot() saw a black frame

/// Set when the user closed the simulator window.
bool s_quit_requested = false;

/// True once the SDL event watcher has been installed.
bool s_watch_installed = false;

/// Raw key state written by the SDL watcher.  Each logical button can be
/// driven by two keys (Left / A, Right / Enter); a bit per key keeps one key's
/// release from ending a press the other key still holds.  Edges are counted
/// so a press and release between two polls are not lost.
struct RawButton {
    uint8_t keys = 0;
    uint32_t press_edges = 0;
    uint32_t release_edges = 0;
    uint32_t press_ms = 0;
};
std::mutex s_btn_mutex;
RawButton s_raw_a;
RawButton s_raw_b;

/// Button state machine, run on the main thread in poll_input().
struct ButtonState {
    bool hold_fired = false;   // the hold threshold was crossed for this press
    bool held_long = false;    // a long press was reported for this press
    uint32_t press_ms = 0;
    uint32_t next_repeat_ms = 0;
};
ButtonState s_btn_a;
ButtonState s_btn_b;
bool s_arcade_buttons = false;
bool s_arcade_exit_latched = false;
bool s_suppress_until_release = false;

void push_event(InputKind kind, int16_t x = 0, int16_t y = 0, uint32_t param = 0) {
    InputEvent ev;
    ev.kind = kind;
    ev.x = x;
    ev.y = y;
    ev.param = param;

    std::lock_guard<std::mutex> guard(s_queue_mutex);
    s_queue.push(ev);
}

/// Which logical action a key maps to.
enum class KeyAction : uint8_t {
    None,
    ButtonA,
    ButtonB,
    Shake,
    Step,
};

/// Which of a button's two keys this is (bit 0 or bit 1).
uint8_t key_bit(SDL_Keycode sym) {
    return (sym == SDLK_LEFT || sym == SDLK_RIGHT) ? 1u : 2u;
}

KeyAction key_action(SDL_Keycode sym) {
    switch (sym) {
    case SDLK_LEFT:
    case SDLK_a:
        return KeyAction::ButtonA;
    case SDLK_RIGHT:
    case SDLK_RETURN:
        return KeyAction::ButtonB;
    case SDLK_s:
        return KeyAction::Shake;
    case SDLK_w:
        return KeyAction::Step;
    default:
        return KeyAction::None;
    }
}

/// Translate one SDL event into hw input events.
void translate_sdl_event(const SDL_Event & event) {
    switch (event.type) {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEMOTION:
        // The pointer belongs to LVGL on the PC - the HAL does not report
        // touch events, LVGL delivers them to the widgets itself.
        break;

    case SDL_KEYDOWN: {
        if (event.key.repeat != 0) {
            break;  // ignore the auto repeat, the press edge is enough
        }

        const SDL_Keycode sym = event.key.keysym.sym;

        switch (key_action(sym)) {
        case KeyAction::ButtonA:
        case KeyAction::ButtonB: {
            RawButton & raw = (key_action(sym) == KeyAction::ButtonA) ? s_raw_a : s_raw_b;
            const uint8_t bit = key_bit(sym);
            std::lock_guard<std::mutex> guard(s_btn_mutex);
            if (raw.keys == 0) {
                ++raw.press_edges;
                raw.press_ms = SDL_GetTicks();
            }
            raw.keys = static_cast<uint8_t>(raw.keys | bit);
            break;
        }
        case KeyAction::Shake:
            push_event(InputKind::Shake);
            break;
        case KeyAction::Step:
            push_event(InputKind::Step, 0, 0, 25);
            break;
        case KeyAction::None:
            break;
        }

        // Raw key event - the application handles 'p' (screenshot),
        // '1' / '2' / '3' (day / sunset / night) and ESCAPE through it.
        push_event(InputKind::Key, 0, 0, static_cast<uint32_t>(sym));
        break;
    }
    case SDL_KEYUP: {
        const SDL_Keycode sym = event.key.keysym.sym;
        const KeyAction action = key_action(sym);
        if (action == KeyAction::ButtonA || action == KeyAction::ButtonB) {
            RawButton & raw = (action == KeyAction::ButtonA) ? s_raw_a : s_raw_b;
            std::lock_guard<std::mutex> guard(s_btn_mutex);
            const uint8_t before = raw.keys;
            raw.keys = static_cast<uint8_t>(raw.keys & ~key_bit(sym));
            if (before != 0 && raw.keys == 0) ++raw.release_edges;
        }
        break;
    }
    case SDL_QUIT:
        s_quit_requested = true;
        break;
    case SDL_WINDOWEVENT:
        if (event.window.event == SDL_WINDOWEVENT_CLOSE) {
            s_quit_requested = true;
        }
        break;
    default:
        break;
    }
}

/// SDL event watcher.
///
/// It is called for every event that enters the queue - before the event is
/// removed again - so LVGL's SDL driver still gets all of them while the
/// HAL observes them as well.  Returning 1 keeps the event in the queue.
int SDLCALL event_watcher(void * /*userdata*/, SDL_Event * event) {
    if (event != nullptr) {
        translate_sdl_event(*event);
    }
    return 1;
}

/// One poll's view of a button: level plus the edges since the last poll.
struct ButtonSample {
    bool down = false;
    bool pressed = false;
    bool released = false;
    uint32_t press_ms = 0;
};

ButtonSample take_sample(RawButton & raw) {
    ButtonSample s;
    s.down = raw.keys != 0;
    s.pressed = raw.press_edges > 0;
    s.released = raw.release_edges > 0;
    s.press_ms = raw.press_ms;
    raw.press_edges = 0;
    raw.release_edges = 0;
    return s;
}

/// Mirror of hw_esp32.cpp sample_buttons(): BtnA fires on release unless it
/// was held past kHoldMs (then only ButtonALong); BtnB fires on press and
/// reports a hold; arcade mode fires both on press with hold-repeat and
/// A+B as the exit chord.
void sample_buttons(uint32_t now) {
    ButtonSample a;
    ButtonSample b;
    {
        std::lock_guard<std::mutex> guard(s_btn_mutex);
        a = take_sample(s_raw_a);
        b = take_sample(s_raw_b);
    }

    if (s_suppress_until_release) {
        if (a.down || b.down) return;
        s_suppress_until_release = false;
        s_btn_a = ButtonState();
        s_btn_b = ButtonState();
        s_arcade_exit_latched = false;
        return;  // the release belongs to the suppressed press
    }

    if (a.pressed) {
        s_btn_a.press_ms = a.press_ms;
        s_btn_a.hold_fired = false;
    }
    if (b.pressed) {
        s_btn_b.press_ms = b.press_ms;
        s_btn_b.hold_fired = false;
    }
    const bool a_hold = a.down && !s_btn_a.hold_fired && (now - s_btn_a.press_ms) >= kHoldMs;
    const bool b_hold = b.down && !s_btn_b.hold_fired && (now - s_btn_b.press_ms) >= kHoldMs;
    if (a_hold) s_btn_a.hold_fired = true;
    if (b_hold) s_btn_b.hold_fired = true;

    if (s_arcade_buttons) {
        if (a.down && b.down) {
            if (!s_arcade_exit_latched) {
                s_arcade_exit_latched = true;
                push_event(InputKind::ButtonALong);
            }
            return;
        }
        if (!a.down && !b.down) {
            s_arcade_exit_latched = false;
        } else if (s_arcade_exit_latched) {
            return;
        }
        if (a.pressed) {
            push_event(InputKind::ButtonA);
            s_btn_a.next_repeat_ms = now + kArcadeRepeatStartMs;
        } else if (a.down && static_cast<int32_t>(now - s_btn_a.next_repeat_ms) >= 0) {
            push_event(InputKind::ButtonA);
            s_btn_a.next_repeat_ms = now + kArcadeRepeatIntervalMs;
        }
        if (b.pressed) {
            push_event(InputKind::ButtonB);
            s_btn_b.next_repeat_ms = now + kArcadeRepeatStartMs;
        } else if (b.down && static_cast<int32_t>(now - s_btn_b.next_repeat_ms) >= 0) {
            push_event(InputKind::ButtonB);
            s_btn_b.next_repeat_ms = now + kArcadeRepeatIntervalMs;
        }
        s_btn_a.held_long = false;
        s_btn_b.held_long = false;
        return;
    }

    if (a.pressed) s_btn_a.held_long = false;
    if (!s_btn_a.held_long && a_hold) {
        s_btn_a.held_long = true;
        push_event(InputKind::ButtonALong);
    }
    if (a.released) {
        if (!s_btn_a.held_long) push_event(InputKind::ButtonA);
        s_btn_a.held_long = false;
    }

    if (b.pressed) {
        s_btn_b.held_long = false;
        push_event(InputKind::ButtonB);
    }
    if (!s_btn_b.held_long && b_hold) {
        s_btn_b.held_long = true;
        push_event(InputKind::ButtonBLong);
    }
    if (b.released) s_btn_b.held_long = false;
}

// ---------------------------------------------------------------------------
//  PNG writer (stored deflate blocks, no external dependency)
// ---------------------------------------------------------------------------

uint32_t s_crc_table[256];
bool s_crc_table_ready = false;

void crc_table_init() {
    if (s_crc_table_ready) {
        return;
    }
    for (uint32_t n = 0; n < 256; ++n) {
        uint32_t c = n;
        for (int k = 0; k < 8; ++k) {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        s_crc_table[n] = c;
    }
    s_crc_table_ready = true;
}

uint32_t crc32_update(uint32_t crc, const uint8_t * data, size_t length) {
    crc = ~crc;
    for (size_t i = 0; i < length; ++i) {
        crc = s_crc_table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

uint32_t adler32_of(const uint8_t * data, size_t length) {
    uint32_t a = 1;
    uint32_t b = 0;
    for (size_t i = 0; i < length; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void put_be32(std::vector<uint8_t> & out, uint32_t value) {
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
}

/// Write one PNG chunk (length, type, data, CRC over type + data).
bool write_chunk(FILE * file, const char type[4], const std::vector<uint8_t> & data) {
    crc_table_init();

    uint8_t header[8];
    const uint32_t length = static_cast<uint32_t>(data.size());
    header[0] = static_cast<uint8_t>((length >> 24) & 0xFFu);
    header[1] = static_cast<uint8_t>((length >> 16) & 0xFFu);
    header[2] = static_cast<uint8_t>((length >> 8) & 0xFFu);
    header[3] = static_cast<uint8_t>(length & 0xFFu);
    memcpy(header + 4, type, 4);

    if (fwrite(header, 1, sizeof(header), file) != sizeof(header)) {
        return false;
    }
    if (!data.empty() && fwrite(data.data(), 1, data.size(), file) != data.size()) {
        return false;
    }

    uint32_t crc = crc32_update(0u, reinterpret_cast<const uint8_t *>(type), 4);
    if (!data.empty()) {
        crc = crc32_update(crc, data.data(), data.size());
    }
    const uint8_t crc_bytes[4] = {
        static_cast<uint8_t>((crc >> 24) & 0xFFu),
        static_cast<uint8_t>((crc >> 16) & 0xFFu),
        static_cast<uint8_t>((crc >> 8) & 0xFFu),
        static_cast<uint8_t>(crc & 0xFFu),
    };
    return fwrite(crc_bytes, 1, sizeof(crc_bytes), file) == sizeof(crc_bytes);
}

/// Wrap the raw image data into a zlib stream of stored deflate blocks.
std::vector<uint8_t> zlib_store(const std::vector<uint8_t> & raw) {
    std::vector<uint8_t> out;
    out.reserve(raw.size() + (raw.size() / 65535 + 1) * 5 + 16);

    // zlib header: deflate, 32k window, no dictionary, fastest compression.
    out.push_back(0x78);
    out.push_back(0x01);

    size_t offset = 0;
    do {
        size_t block = raw.size() - offset;
        if (block > 65535) {
            block = 65535;
        }
        const bool final_block = (offset + block) >= raw.size();

        out.push_back(final_block ? 0x01 : 0x00);  // BFINAL, BTYPE = stored
        out.push_back(static_cast<uint8_t>(block & 0xFFu));
        out.push_back(static_cast<uint8_t>((block >> 8) & 0xFFu));
        const uint16_t nlen = static_cast<uint16_t>(~block);
        out.push_back(static_cast<uint8_t>(nlen & 0xFFu));
        out.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFu));

        if (block > 0) {
            out.insert(out.end(), raw.begin() + static_cast<long>(offset),
                       raw.begin() + static_cast<long>(offset + block));
        }
        offset += block;
    } while (offset < raw.size());

    put_be32(out, adler32_of(raw.data(), raw.size()));
    return out;
}

/// Read the content of a render target into a 24 bit RGB surface.
/// @param target the texture to read, nullptr for the window target.
/// @return nullptr when the target could not be read.
SDL_Surface * read_target(SDL_Renderer * renderer, SDL_Texture * target,
                           int width, int height) {
    // The LVGL SDL driver renders the LVGL frame into a texture and presents
    // it, so the renderer may still have that texture bound as render target.
    SDL_SetRenderTarget(renderer, target);

    SDL_Surface * surface =
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 24, SDL_PIXELFORMAT_RGB888);
    if (surface == nullptr) {
        return nullptr;
    }

    if (SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_RGB888, surface->pixels,
                             surface->pitch) != 0) {
        SDL_FreeSurface(surface);
        return nullptr;
    }

    // Convert to plain 24 bit RGB so that the pixel order is unambiguous.
    SDL_Surface * rgb =
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 24, SDL_PIXELFORMAT_RGB24);
    if (rgb == nullptr) {
        SDL_FreeSurface(surface);
        return nullptr;
    }

    const bool converted =
        SDL_ConvertPixels(width, height, SDL_PIXELFORMAT_RGB888, surface->pixels,
                          surface->pitch, SDL_PIXELFORMAT_RGB24, rgb->pixels,
                          rgb->pitch) == 0;
    SDL_FreeSurface(surface);
    if (!converted) {
        SDL_FreeSurface(rgb);
        return nullptr;
    }

    return rgb;
}

/// True when every pixel of the surface is black.
bool is_all_black(SDL_Surface * surface) {
    const uint8_t * pixels = static_cast<const uint8_t *>(surface->pixels);
    const size_t row_bytes = static_cast<size_t>(surface->w) * 3;

    for (int y = 0; y < surface->h; ++y) {
        const uint8_t * row = pixels + static_cast<size_t>(y) * surface->pitch;
        for (size_t i = 0; i < row_bytes; ++i) {
            if (row[i] != 0) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
//  Audio
// ---------------------------------------------------------------------------

void play_pcm(const uint8_t * data, uint32_t length, uint32_t sample_rate) {
    if (data == nullptr || length == 0) {
        return;
    }
    if (sample_rate == 0) {
        sample_rate = 11025;
    }

    Source src;
    src.is_tone = false;
    src.data = data;
    src.length = length;
    src.rate = sample_rate;
    queue_source(src);
}

void play_tone(float frequency_hz, uint32_t duration_ms) {
    if (frequency_hz <= 0.0f) {
        return;
    }

    Source src;
    src.is_tone = true;
    src.frequency = frequency_hz;
    src.samples_left = static_cast<uint32_t>(
        (static_cast<double>(duration_ms) * static_cast<double>(s_device_rate)) / 1000.0);
    queue_source(src);
}

void stop_audio() {
    std::lock_guard<std::mutex> guard(s_sources_mutex);
    s_sources.clear();
}

void set_volume(uint8_t volume) {
    s_volume.store(volume);
}

// ---------------------------------------------------------------------------
//  Haptics
// ---------------------------------------------------------------------------

void vibrate(uint8_t level, uint32_t duration_ms) {
    // No vibration motor on the PC.
    (void)level;
    (void)duration_ms;
}

// ---------------------------------------------------------------------------
//  Sensors / clock
// ---------------------------------------------------------------------------

uint32_t unix_time() {
    return static_cast<uint32_t>(time(nullptr));
}

uint32_t millis() {
    return static_cast<uint32_t>(SDL_GetTicks());
}

uint8_t battery_percent() {
    // Mains powered desktop - report a full battery.
    return 100;
}

// ---------------------------------------------------------------------------
//  Persistence (hex encoded file)
// ---------------------------------------------------------------------------

uint32_t load_blob(void * buffer, uint32_t max_length) {
    return read_blob_file(kSaveFile, buffer, max_length);
}

uint32_t load_backup_blob(void * buffer, uint32_t max_length) {
    return read_blob_file(kBackupSaveFile, buffer, max_length);
}

bool store_blob(const void * buffer, uint32_t length) {
    return replace_blob_file(kSaveFile, kTempSaveFile, buffer, length);
}

bool store_backup_blob(const void * buffer, uint32_t length) {
    return replace_blob_file(kBackupSaveFile, kBackupTempSaveFile, buffer, length);
}

void erase_blob() {
    std::remove(kSaveFile);
    std::remove(kBackupSaveFile);
    std::remove(kTempSaveFile);
    std::remove(kBackupTempSaveFile);
}

// ---------------------------------------------------------------------------
//  Display
// ---------------------------------------------------------------------------

void set_brightness(uint8_t percent) {
    // No backlight on the PC.
    (void)percent;
}

// ---------------------------------------------------------------------------
//  Lifecycle
// ---------------------------------------------------------------------------

void begin() {
    s_volume.store(kDefaultVolume);
    {
        std::lock_guard<std::mutex> guard(s_queue_mutex);
        s_queue = EventQueue();
    }
    s_quit_requested = false;
    {
        std::lock_guard<std::mutex> guard(s_btn_mutex);
        s_raw_a = RawButton();
        s_raw_b = RawButton();
    }
    s_btn_a = ButtonState();
    s_btn_b = ButtonState();
    s_arcade_buttons = false;
    s_arcade_exit_latched = false;
    s_suppress_until_release = false;

    // Watch every SDL event without consuming it - LVGL's own SDL driver
    // polls the queue and must keep seeing all of them.
    if (!s_watch_installed) {
        SDL_AddEventWatch(event_watcher, nullptr);
        s_watch_installed = true;
    }

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "[hw] SDL audio init failed: %s\n", SDL_GetError());
        return;
    }

    SDL_AudioSpec desired;
    SDL_AudioSpec obtained;
    SDL_zero(desired);
    SDL_zero(obtained);
    desired.freq = kAudioRate;
    desired.format = AUDIO_U8;
    desired.channels = 1;
    desired.samples = kAudioSamples;
    desired.callback = audio_callback;

    s_audio_device = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained,
                                         SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (s_audio_device == 0) {
        // No real audio device (headless CI, no sound card) - fall back to
        // the dummy driver so that the mixer still runs.
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
            s_audio_device = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained,
                                                 SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        }
    }

    if (s_audio_device == 0) {
        fprintf(stderr, "[hw] could not open an audio device: %s\n", SDL_GetError());
        return;
    }

    s_device_rate = (obtained.freq > 0) ? static_cast<uint32_t>(obtained.freq)
                                        : kAudioRate;
    SDL_PauseAudioDevice(s_audio_device, 0);
}

bool poll_input(InputEvent * out) {
    if (out == nullptr) {
        return false;
    }

    sample_buttons(SDL_GetTicks());

    std::lock_guard<std::mutex> guard(s_queue_mutex);
    return s_queue.pop(out);
}

bool quit_requested() {
    return s_quit_requested;
}

// ---------------------------------------------------------------------------
//  Screenshot
// ---------------------------------------------------------------------------

void set_native_window(void * window, void * renderer) {
    s_window = static_cast<SDL_Window *>(window);
    s_renderer = static_cast<SDL_Renderer *>(renderer);
}

bool screenshot_was_blank() {
    return s_screenshot_blank;
}

bool save_screenshot(const char * path) {
    s_screenshot_blank = false;
    if (path == nullptr || s_renderer == nullptr) {
        return false;
    }

    int width = 0;
    int height = 0;
    if (SDL_GetRendererOutputSize(s_renderer, &width, &height) != 0 ||
        width <= 0 || height <= 0) {
        return false;
    }

    // Remember the target the LVGL driver left bound (it renders the LVGL
    // frame into a texture) and restore it afterwards.
    SDL_Texture * previous = SDL_GetRenderTarget(s_renderer);

    // LVGL's SDL2 driver renders into an internal texture.  Capture that
    // texture first so stale window-backbuffer pixels do not leak into QA
    // screenshots or manual PNG captures.
    SDL_Surface * rgb = nullptr;
    if (previous != nullptr) {
        rgb = read_target(s_renderer, previous, width, height);
    }

    if (rgb == nullptr || is_all_black(rgb)) {
        if (rgb != nullptr) {
            SDL_FreeSurface(rgb);
        }
        rgb = read_target(s_renderer, nullptr, width, height);
    }

    // Put the render target back the way it was.
    SDL_SetRenderTarget(s_renderer, previous);

    if (rgb == nullptr || is_all_black(rgb)) {
        // Nothing to capture - do not write a black PNG.
        if (rgb != nullptr) {
            SDL_FreeSurface(rgb);
            s_screenshot_blank = true;
        }
        return false;
    }

    // Raw image data: one filter byte (0 = none) plus the RGB row.
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(height) * (1 + static_cast<size_t>(width) * 3));
    const uint8_t * pixels = static_cast<const uint8_t *>(rgb->pixels);
    for (int y = 0; y < height; ++y) {
        raw.push_back(0x00);
        const uint8_t * row = pixels + static_cast<size_t>(y) * rgb->pitch;
        raw.insert(raw.end(), row, row + static_cast<size_t>(width) * 3);
    }
    SDL_FreeSurface(rgb);

    // PNG file.
    FILE * file = fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }

    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    bool ok = fwrite(signature, 1, sizeof(signature), file) == sizeof(signature);

    std::vector<uint8_t> ihdr;
    put_be32(ihdr, static_cast<uint32_t>(width));
    put_be32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(2);  // colour type: truecolour RGB
    ihdr.push_back(0);  // compression: deflate
    ihdr.push_back(0);  // filter method
    ihdr.push_back(0);  // interlace: none
    ok = ok && write_chunk(file, "IHDR", ihdr);

    const std::vector<uint8_t> idat = zlib_store(raw);
    ok = ok && write_chunk(file, "IDAT", idat);

    ok = ok && write_chunk(file, "IEND", std::vector<uint8_t>());

    fclose(file);
    return ok;
}

// ---------------------------------------------------------------------------
//  Extra: IMU tilt (mini-game steering)
// ---------------------------------------------------------------------------

void get_tilt(float * x_deg, float * y_deg) {
    if (x_deg != nullptr) {
        *x_deg = 0.0f;
    }
    if (y_deg != nullptr) {
        *y_deg = 0.0f;
    }
}

void set_arcade_buttons(bool enabled) {
    if (s_arcade_buttons != enabled) {
        s_arcade_exit_latched = false;
        bool held = false;
        {
            std::lock_guard<std::mutex> guard(s_btn_mutex);
            held = (s_raw_a.keys | s_raw_b.keys) != 0;
        }
        // A press that spans the mode switch belongs to the old mode.
        if (held) s_suppress_until_release = true;
    }
    s_arcade_buttons = enabled;
}

void suppress_buttons_until_release() {
    s_suppress_until_release = true;
}

void set_tilt_wake_enabled(bool enabled) {
    (void)enabled;
}

bool consume_tilt_wake(bool allow_trigger) {
    (void)allow_trigger;
    return false;
}

}  // namespace hw

#else  // !HW_NATIVE_HAS_SDL

// ---------------------------------------------------------------------------
//  Device build (ESP32): the simulator HAL is not available here.
//
//  src/hw/ is compiled for the device as well, so the two functions that
//  only exist for the PC simulator need a stub here - hw_esp32.cpp provides
//  everything else of namespace hw.
// ---------------------------------------------------------------------------
namespace hw {

bool quit_requested() {
    // The device has no window to close.
    return false;
}

void set_native_window(void * window, void * renderer) {
    // The device has no SDL window / renderer.
    (void)window;
    (void)renderer;
}

}  // namespace hw

#endif  // HW_NATIVE_HAS_SDL
