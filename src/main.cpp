// GH3-macOS-Recomp: Guitar Hero III (PC) on SwARc, the game's configuration and entry.
//   gh3 <game dir> [exe]   (exe defaults to <game dir>/GH3.exe)
// Without arguments (the app bundle, packaging/macos/make_app.sh) the game dir is
// the bundle's Resources/game if it has one (--embed-game), else
// ~/Library/Application Support/gh3/game; the log goes to
// ~/Library/Logs/Guitar Hero III.log.

#include <SDL3/SDL.h>

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "runtime/log.h"
#include "win32/input_state.h"
#include "win32/process.h"

// Auto strum (opt-in): GH3_AUTOSTRUM=1 starts with it on, F8 toggles it. Each
// fret key that goes down (1-5 in the mouse layout, V C X Z Left Shift in the
// keyboard layout) is followed, after a short delay that lets a chord's other
// frets arrive, by a left-mouse-button pulse, which is the strum-down the game
// reads. It also moves menus down, so turn it off (F8) outside of songs.
// GH3_AUTOSTRUM_KEYS="A,S,J,K,L" names the fret keys when they are rebound
// (letters, digits, LSHIFT, RSHIFT, SPACE; the bindings live in the game's
// save, which is not read). GH3_AUTOSTRUM_DELAY_MS (default 25) and
// GH3_AUTOSTRUM_HOLD_MS (default 40).
static std::vector<uint8_t> AutoStrumKeys(const char* list) {
  std::vector<uint8_t> keys;
  if (!list) return {0x31, 0x32, 0x33, 0x34, 0x35, 0x56, 0x43, 0x58, 0x5A, 0xA0};
  std::string tok;
  for (const char* c = list;; c++) {
    if (*c && *c != ',' && *c != ' ') { tok += char(std::toupper((unsigned char)*c)); continue; }
    if (tok.size() == 1 && std::isalnum((unsigned char)tok[0])) keys.push_back(uint8_t(tok[0]));
    else if (tok == "LSHIFT") keys.push_back(0xA0);
    else if (tok == "RSHIFT") keys.push_back(0xA1);
    else if (tok == "SPACE") keys.push_back(0x20);
    else if (!tok.empty()) std::fprintf(stderr, "auto strum: unknown key '%s'\n", tok.c_str());
    tok.clear();
    if (!*c) break;
  }
  return keys;
}

// The strum is the left mouse button (the "Keyboard/Mouse" layout) and the
// "/" key, DIK 0x35 (strum down in the keyboard-only layout; unbound, and so
// harmless, in the other). GH3_AUTOSTRUM_DIK=<n> picks another DirectInput key
// code (decimal) for a rebound strum, 0 for none; GH3_AUTOSTRUM_DEBUG=1 logs
// what the thread sees and sends.
static void AutoStrumThread(bool on, int delay_ms, int hold_ms, std::vector<uint8_t> frets, int dik) {
  using clock = std::chrono::steady_clock;
  const bool debug = std::getenv("GH3_AUTOSTRUM_DEBUG") != nullptr;
  auto strum = [&](int v) {
    recomp::EmitRawInput(recomp::RawInput::MouseButton, 0, v);
    if (dik) recomp::EmitRawInput(recomp::RawInput::Key, uint8_t(dik), v);
    if (debug) std::fprintf(stderr, "auto strum: %s\n", v ? "down" : "up");
  };
  std::vector<uint8_t> prev(frets.size(), 0);
  uint8_t prev_toggle = 0;
  bool pending = false, down = false;
  clock::time_point at;
  for (;; std::this_thread::sleep_for(std::chrono::milliseconds(2))) {
    uint8_t t = recomp::g_key_down[0x77];  // F8
    if (t && !prev_toggle) {
      on = !on;
      std::fprintf(stderr, "auto strum %s\n", on ? "on" : "off");
    }
    prev_toggle = t;
    bool edge = false;
    for (size_t i = 0; i < frets.size(); i++) {
      uint8_t k = recomp::g_key_down[frets[i]];
      if (k && !prev[i]) {
        edge = true;
        if (debug) std::fprintf(stderr, "auto strum: fret key 0x%02x down (%s)\n", frets[i], on ? "on" : "off");
      }
      prev[i] = k;
    }
    auto now = clock::now();
    if (down) {
      if (now >= at) {
        strum(0);
        down = false;
      }
      if (edge && on) pending = true;  // strummed again once released
      continue;
    }
    if (edge && on && !pending) {
      pending = true;
      at = now + std::chrono::milliseconds(delay_ms);
    } else if (pending && now >= at) {
      pending = false;
      strum(1);
      down = true;
      at = now + std::chrono::milliseconds(hold_ms);
    }
  }
}

int main(int argc, char** argv) {
  std::string game_dir;
  if (argc >= 2) {
    game_dir = argv[1];
  } else {
    const char* res = SDL_GetBasePath();  // a bundle's Resources/, with the slash
    if (!res) {
      std::fprintf(stderr, "usage: %s <Guitar Hero III dir> [GH3.exe]\n", argv[0]);
      return 2;
    }
    game_dir = std::string(res) + "game";
    const char* home = std::getenv("HOME");
    struct stat st;
    if (stat(game_dir.c_str(), &st) != 0 && home)
      game_dir = std::string(home) + "/Library/Application Support/gh3/game";
    if (home) {
      const std::string log = std::string(home) + "/Library/Logs/Guitar Hero III.log";
      if (std::freopen(log.c_str(), "w", stderr)) {
        std::setvbuf(stderr, nullptr, _IONBF, 0);
        std::freopen(log.c_str(), "a", stdout);
      }
    }
  }
  // GH3_TRACE=1: log every import call (GH3_TRACE_FILTER narrows it).
  recomp::g_trace = std::getenv("GH3_TRACE") != nullptr;
  // The song clock follows FMOD's stream position, which runs ahead of what
  // is heard by the host's output buffering: SDL's default device buffer
  // (1024 frames at 44.1/48 kHz, double-buffered on CoreAudio) puts the
  // audio ~50 ms behind the notes. 256 frames keeps it to a few ms. An
  // SDL_AUDIO_DEVICE_SAMPLE_FRAMES already in the environment wins.
  setenv("SDL_AUDIO_DEVICE_SAMPLE_FRAMES", "256", 0);
  const std::string exe = argc > 2 ? argv[2] : game_dir + "/GH3.exe";

  if (std::getenv("GH3_AUTOSTRUM")) {
    auto ms = [](const char* v, int d) { const char* e = std::getenv(v); return e ? std::atoi(e) : d; };
    std::thread(AutoStrumThread, std::atoi(std::getenv("GH3_AUTOSTRUM")) != 0,
                ms("GH3_AUTOSTRUM_DELAY_MS", 25), ms("GH3_AUTOSTRUM_HOLD_MS", 40),
                AutoStrumKeys(std::getenv("GH3_AUTOSTRUM_KEYS")), ms("GH3_AUTOSTRUM_DIK", 0x35))
        .detach();
  }

  recomp::win32::GameConfig game;
  game.id = "gh3";
  game.guest_dir = "C:\\Program Files\\Aspyr\\Guitar Hero III";
  game.exe_name = "GH3.exe";
  game.fullscreen = recomp::win32::GameConfig::Fullscreen::Window;
  game.video_memory_mb = 256;
  // GH3 takes DirectInput's mouse exclusively, but uses it only for strum
  // buttons and menus: in a window the pointer stays free for the desktop.
  game.grab_pointer_in_window = false;
  // GH3 ignores WM_CLOSE (it quits only from its own menu), so Quit from the
  // Dock, Cmd+Q and the window's close button end the process directly. Its
  // settings (AspyrConfig.ini, src/awl.cpp) are written as they change.
  game.quit_on_close_request = true;
  // The VC++ 2005 SP1 CRT (8.0.50727.6195, from Microsoft's redistributable),
  // lifted with the EXE; msvcp80 imports msvcr80, so msvcr80 comes first.
  // FMOD Ex (UPX-unpacked fmodex.dll) imports msvcr80, so it follows it.
  game.lifted_dlls = {
      {.name = "msvcr80.dll", .static_import = true},
      {.name = "msvcp80.dll", .static_import = true},
      {.name = "fmodex.dll", .static_import = true},
  };
  return recomp::RunProcess(game, exe, game_dir);
}
