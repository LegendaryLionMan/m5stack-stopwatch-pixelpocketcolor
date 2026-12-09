> Original build brief from the first implementation session (2026-11), kept for
> provenance. Paths such as `src/…` now live under `02. Implementation/firmware/`;
> current rules are in [AGENTS.md](../AGENTS.md).

# MASTER BUILD SPEC: "PIXELPOCKET COLOR" — 8-BIT TAMAGOTCHI FOR M5STACK STOPWATCH

Build a complete, polished, zero-stub **8-Bit Game Boy Color–style Virtual Pet Game** for the **M5Stack StopWatch** inside the project repository.

**STRICT EXECUTION RULES:**
- Follow `AGENTS.md` and all installed `.kilo/skills/` / `.github/skills/` + `mmx` CLI skills.
- **ZERO STUBS / ZERO TODOs:** Do NOT leave placeholder boxes, unimplemented buttons, or `// TODO` comments. Every screen, all 10 species, all 6 evolution stages (Lv 1–100), all 3 mini-games, audio, haptics, persistence, and the debug menu must work end-to-end.
- **STRICT ARCHITECTURE SEPARATION:**
  - `src/game/` — Pure C++ game engine, state machine, species data, evolution math, mini-games (ZERO LVGL or ESP32 headers).
  - `src/ui/` — Pure LVGL v9 UI screens, circular HUD, sprite renderer, animations (ZERO ESP32 headers).
  - `src/hw/` — Clean HAL (`hw_hal.h`) with two implementations: `hw_native.cpp` (Windows SDL2 display/touch/keyboard/SDL audio/JSON save) and `hw_esp32.cpp` (M5Unified/M5GFX/IMU/RTC/ES8311/haptics/NVS).
  - `src/assets/` — Auto-generated C header arrays (`img_*.h`, `sfx_*.h`) produced by `tools/build_assets.py` from `mmx`-generated media.
- **MEMORY & FLASH BUDGET:** Keep all embedded image + audio C arrays under **1.5 MB total** so `[env:m5stack-stopwatch]` compiles cleanly inside `default_16MB.csv` with plenty of headroom and runs smoothly on 8MB OPI PSRAM (`qio_opi`).

---

## PHASE 1: PREFLIGHT & ASSET PIPELINE (`mmx` IMAGE + SOUND)

### 1.1 Preflight Check
Before generating assets, run:
1. `mmx auth status` and `mmx quota` (stop and notify me only if auth fails).
2. Check if `python` (with `Pillow`) and `ffmpeg` are available. If `Pillow` is missing, ask permission to run `pip install pillow`. If `ffmpeg` is missing, either install it with my approval or decode MP3 in Python (`miniaudio` / `pydub`)—never silently skip audio conversion.

### 1.2 Generate Visual Assets via `mmx image generate` (Cached)
Create `assets/raw/images/` and `tools/build_assets.py`. **Cache rule:** Skip calling `mmx` for any file that already exists in `assets/raw/` so re-builds never waste quota.

Generate these crisp 8-bit pixel-art assets with `mmx image generate --aspect-ratio 1:1 --out <path> --prompt "<prompt>"`:
1. **`bg_day.png`**: `"16-bit Game Boy Color pixel art sunny meadow background with pixel clouds, bright blue sky, green hills, crisp square pixels, no text, no characters, centered composition for round watch face"`
2. **`bg_sunset.png`**: `"8-bit Game Boy Color pixel art warm sunset meadow background with orange purple sky, pixel clouds, silhouette hills, crisp square pixels, no text, no characters"`
3. **`bg_night.png`**: `"8-bit Game Boy Color pixel art starry night meadow background with pixel crescent moon, twinkling stars, deep indigo sky, fireflies, crisp square pixels, no text, no characters"`
4. **`bg_evolve.png`**: `"8-bit Game Boy Color pixel art cosmic starlight evolution chamber background, glowing golden radial pixel rays, dark indigo edges, crisp square pixels, no text, no characters"`
5. **`bg_title.png`**: `"8-bit Game Boy Color pixel art retro handheld pet title backdrop, vibrant arcade borderless sky and pixel sparkles, dark center area for text, crisp square pixels, no text"`
6. **`pet_sheet_icons.png`** (or individual 1:1 sprites for key starter portraits/eggs if cleaner): Generate a clean icon set or individual crisp pixel-art starter egg & emblem icons on a solid flat `#FF00FF` magenta background (`"single centered 8-bit Game Boy Color pixel art cute [creature], solid flat #FF00FF magenta background, bold black pixel outline, no shadows, no text"`).
   - **Hybrid Sprite Strategy (Best Quality + Smooth Animation):**
     - Use the `mmx`-generated images (downscaled via `NEAREST` to `233x233` RGB565 and rendered 2x nearest-neighbor in LVGL v9 = ~108 KB each, razor-sharp 8-bit pixels) for all **5 full-screen backgrounds** (`bg_day`, `bg_sunset`, `bg_night`, `bg_evolve`, `bg_title`) and **Starter Portrait Badges** (`48x48` indexed/RGB565A8).
     - Combine them with a **crisp 32x32 procedural/bitmap 8-bit pixel-art animation engine** (rendered at 4x integer scale = `128x128` on stage) for all **10 species x 6 evolution stages x 6 animation frames** (Idle A/B, Eat A/B, Happy Jump, Sleep Zzz, Sick Shiver, Attack/Sparkle) so every single evolution from Egg to Ascended Legend (Lv 100) has distinct silhouettes, hats/auras, and fluid 8-bit animation without exceeding flash limits.

### 1.3 Generate Voice & Sound Assets via `mmx speech synthesize` (Cached)
Create `assets/raw/audio/`. First run `mmx speech voices` to pick a playful, energetic voice ID (fallback to default cheerful English voice). Generate short, punchy mascot voice clips (under 1.2s each) with `mmx speech synthesize --text "<text>" --speed 1.15 --out <path>`:
1. `sfx_hatch.mp3` — `"Hello friend! I hatched!"`
2. `sfx_eat.mp3` — `"Yummy!"`
3. `sfx_levelup.mp3` — `"Level up!"`
4. `sfx_evolve.mp3` — `"Whoa! Evolution!"`
5. `sfx_legend.mp3` — `"Maximum power! Legend form!"`
6. `sfx_happy.mp3` — `"Yay! Let's play!"`
7. `sfx_clean.mp3` — `"Sparkly clean!"`
8. `sfx_sleep.mp3` — `"Good night!"`
9. `sfx_sick.mp3` — `"Ooh, I need medicine."`
10. `sfx_alert.mp3` — `"Hey! Play with me!"`

### 1.4 Automated Asset Compiler (`tools/build_assets.py`)
Write `tools/build_assets.py` to process `assets/raw/` into `src/assets/`:
- **Images:** Resize backgrounds to `233x233` (nearest-neighbor + slight GBC palette quantization for authentic retro look) and emit `LVGL v9` `const lv_image_dsc_t` C arrays (`LV_COLOR_FORMAT_RGB565`, byte-swapped correctly if required by `LV_COLOR_16_SWAP`—verify endianness in both SDL2 and M5GFX!). Resize portraits/icons to `48x48`, chroma-key `#FF00FF` to transparent alpha, and emit `LV_COLOR_FORMAT_RGB565A8` C arrays.
- **Audio:** Convert every `assets/raw/audio/*.mp3` into **11025 Hz, mono, 8-bit unsigned PCM** (or 16-bit signed PCM at 11025 Hz if total audio stays under 300 KB), trim leading/trailing silence, normalize volume to -1 dB, and emit `src/assets/sfx_voice.h` (`const uint8_t sfx_...[]` + length + sample rate).
- **Audio Engine (Dual-Layer):**
  - Layer A: Play the `mmx speech` PCM voice clips via `M5.Speaker.playRaw()` on StopWatch and SDL2 Audio on PC.
  - Layer B: Real-time **8-bit Chiptune Synthesizer** (square-wave melodies/arpeggios via `M5.Speaker.tone()` / PCM mixer on PC) for UI clicks, coin chimes, food chomps, mini-game hits, level-up jingle, and evolution fanfare.
  - Include separate toggles in Settings: `Sound: ON / MUTE`, `Voice Clips: ON / OFF`, `Chiptune: ON / OFF`.
- Print an exact Flash Size Report at the end of `tools/build_assets.py` confirming total assets < 1.5 MB.

---

## PHASE 2: COMPLETE GAME DESIGN SPECIFICATION

### 2.1 The 10 Playable Starter Species (Full Roster)
On New Game (or Prestige), players swipe/scroll a circular Egg Carousel to choose from 10 distinct species, each with unique 8-bit palettes, traits, favorite foods, passive bonuses, and evolution names:

| # | Starter | Type | Primary / Accent Hex | Favorite Food | Passive Bonus | Evolution Line (Baby -> Child -> Teen -> Adult [Heroic / Chaotic] -> Elite -> Lv100 Legend) |
|---|---|---|---|---|---|---|
| 1 | **Pyrobit** | Fire Lizard | `#FF5722` / `#FFD54F` | Spicy Chili | +15% Mini-Game XP | Emberling -> Pyrobit -> Blazetail -> Solarion / Magmafang -> Ignisrex -> **Aureliax** |
| 2 | **Aquapup** | Water Otter | `#03A9F4` / `#80DEEA` | Fresh Berry | Slower Hygiene Decay | Droplet -> Aquapup -> Tidepaw -> Marinox / Abyssal -> Tsunamius -> **Poseidrix** |
| 3 | **Leafkin** | Forest Sprout | `#4CAF50` / `#C5E1A5` | Honey Apple | +20% Sleep Recovery | Seedlet -> Leafkin -> Thornbud -> Sylvanguard / Briarhex -> Verdantus -> **Yggdrakin** |
| 4 | **Voltkit** | Electric Fox | `#FFEB3B` / `#FF9800` | Bolt Candy | +20% Step XP | Sparkit -> Voltkit -> Zaptail -> Raijinox / Glitchfox -> Stormvolt -> **Aetherion** |
| 5 | **Ghosted** | Spooky Wisp | `#9C27B0` / `#E1BEE7` | Moon Cake | No Night Mood Penalty | Wisplet -> Ghosted -> Shadekin -> Lumispirit / Dreadwraith -> Phantasmos -> **Eclipsor** |
| 6 | **Mechapod** | Retro Bot | `#607D8B` / `#00E5FF` | Battery Crisp | Slower Hunger Decay | Microbit -> Mechapod -> Gearbot -> Cyberknight / Scraplord -> TitanCore -> **OmegaUnit** |
| 7 | **Starling** | Cosmic Owl | `#3F51B5` / `#FF80AB` | Star Tart | +20% Coin Gain | Cometchick -> Starling -> Nebulowl -> Astralwing / Voidbeak -> Celestius -> **Novarch** |
| 8 | **Slimey** | Bouncy Slime | `#00E676` / `#B9F6CA` | Jelly Cube | +25% Heal / Clean XP | Blobby -> Slimey -> Jelloking -> Prismslime / Toxblob -> Royalooze -> **Omnigel** |
| 9 | **Draclet** | Mini Dragon | `#F44336` / `#FFD700` | Golden Meat | +10% All XP | Scaleling -> Draclet -> Wyrmkin -> Skywarden / Ashdrake -> Elderwyrm -> **Chronodrake** |
| 10 | **Pebblex** | Crystal Golem | `#795548` / `#18FFFF` | Gem Crunch | High Sickness Resist | Pebbit -> Pebblex -> Quartzoid -> Aegisrock / Obsidian -> Monolith -> **Astralith** |

### 2.2 Level 1–100 Progression, Evolution & Prestige
- **XP Formula:** `xp_to_next(lv) = 20 + (lv * 12) + ((lv * lv) / 2)` (snappy early levels so Lv 1–10 feels rewarding in minutes, long-term depth up to Lv 100).
- **6 Evolution Tiers (with full-screen animated Evolution Sequence + `bg_evolve` + flashing silhouette + voice clip + fanfare + double haptic buzz):**
  - **Lv 1:** Egg (hatches at 100% hatch gauge via taps, IMU shake, or 30 steps)
  - **Lv 2–9:** Baby
  - **Lv 10–24:** Child
  - **Lv 25–49:** Teen
  - **Lv 50–79:** Adult — **Branching Evolution**: *Heroic Form* if Care Score >= 75%, *Chaotic Form* if Care Score < 75% (distinct visual horns/wings/colors & title!)
  - **Lv 80–99:** Elite / Mega
  - **Lv 100:** **Ascended Legend** — Permanent golden 8-bit aura particles, pixel crown, plays `sfx_legend`, logs entry in **Trophy Dex**, and unlocks **Prestige (Adopt New Egg)** while preserving Coins, Wardrobe Hats, Total Steps, and Trophy Dex badges.
- **Core Stats (0–100):** `Hunger`, `Happiness`, `Energy`, `Hygiene`, plus `Care Score` (rolling average), `Sick` flag, `Poop Count` (0–3 sprites on floor), `Coins`, `Total Steps`, `Age (days/hours)`.

### 2.3 Circular 466x466 AMOLED UI & Controls (LVGL v9)
Strictly obey the circular display geometry (`466x466`, radius `233px`, inscribed safe square `329x329`, padding `~68px` from corners):
- **Outer Rim Dual Arcs (`lv_arc` along bezel, radius ~224px):**
  - Left/Top-to-Bottom Arc: **XP Progress to Next Level** (vibrant cyan/gold)
  - Right Arc: **Care Score / Battery Ring** (green -> yellow -> red)
- **Top Safe-Zone HUD (y: 42–88):** Pet Name + Stage badge, `LV.XX`, Coin counter, Battery icon, Mute indicator.
- **Center Live Stage (y: 92–332):**
  - Dynamic `mmx` pixel-art background (`bg_day` 06:00–17:59, `bg_sunset` 18:00–20:59, `bg_night` 21:00–05:59, driven by RX8130CE RTC).
  - 4x crisp integer-scaled 8-bit animated pet sprite (`128x128`) + equipped pixel Hat + floating particle effects (hearts, Zzz, sparkles, poop icons, skull when sick).
  - Tap the pet directly to **Pet / Tickle** (+Happiness, giggle animation, brief haptic).
- **Compact 4-Stat Micro Bars (y: 336–360):** Color-coded pixel bars for Hunger, Happy, Energy, Clean.
- **Bottom Radial Action Dock (y: 366–430, curved inside circle):**
  - 6 crisp pixel-icon buttons: **Feed**, **Clean**, **Play**, **Heal**, **Sleep**, **More** (Shop / Wardrobe / Stats & Dex / Settings).
- **Physical Buttons + Touch Parity:**
  - Touch works on every button, pet stage, and carousel.
  - `BtnA` (GPIO 2): Cycle selection / Left in mini-games / Back on long-press.
  - `BtnB` (GPIO 1): Confirm / Right in mini-games / Quick-feed or action.

### 2.4 Care Actions, 3 Playable Mini-Games & Shop
1. **Feed Menu:** Basic Rice Ball (Free, +25 Hunger), Tasty Steak (10 Coins, +50 Hunger +10 XP), **Species Favorite Food** (20 Coins, +40 Hunger +35 Happy +25 XP + heart burst), Sweet Candy (5 Coins, +20 Happy).
2. **Clean Action:** Animated bubble wave sweeps across the pet + removes all poop (+20 XP, plays `sfx_clean`). Also triggered automatically by **shaking the StopWatch** (BMI270 IMU)!
3. **Play Menu (3 Complete 8-Bit Mini-Games awarding XP & Coins):**
   - **Game 1: Berry Catch** — Move pet left/right (Touch drag, `BtnA`/`BtnB`, or **BMI270 IMU tilt**) to catch falling berries and avoid bombs for 25 seconds.
   - **Game 2: Pixel Timing Strike** — Moving cursor bounces across a curved `lv_arc` target zone; tap or press `BtnB` inside the golden sweet spot for 5 escalating rounds (combo multiplier).
   - **Game 3: Retro Memory (Simon)** — 4 colored 8-bit quadrant pads light up with chiptune tones; repeat growing sequences up to Round 8.
4. **Heal Action:** Cures sickness (plays pixel cross/syringe animation + recovery chime).
5. **Sleep / Lights:** Toggles dark room overlay + sleeping Zzz animation; recovers Energy fast. Auto-sleeps at night (22:00–07:00) unless user turns lights on.
6. **Shop & Wardrobe:** Spend Coins to unlock and equip **6 8-bit pixel Hats/Accessories** rendered live on the pet (Crown, Wizard Hat, Sunglasses, Cap, Halo, Scarf) + buy Vitamin Boosters.
7. **Stats, Trophy Dex & Settings:**
   - View full stats, Care Score, Evolution Progress bar (1–100), Total Steps, and a 10-slot **Trophy Dex** showing unlocked species & Ascended stars.
   - Settings: Screen Brightness (`10%–100%`), Master Sound, Voice Clips, Chiptune, Haptics, Reset Save (with confirmation).
8. **Hidden Debug / Test Mode:**
   - Accessible by long-pressing the `LV.XX` header for 3 seconds (or pressing `F9` / `D` in the PC simulator).
   - Allows instant testing: `+1 Level`, `Jump to Lv 1 / 10 / 25 / 50 / 80 / 100`, `Toggle Heroic/Chaotic Care Score`, `Switch Species (1–10)`, `Trigger Sick / Poop`, `+500 Coins`, `Simulate +100 Steps`, `Force Day/Sunset/Night`.

---

## PHASE 3: M5STACK STOPWATCH HARDWARE INTEGRATION (`src/hw/hw_esp32.cpp`)

Use ONLY `M5Unified` and `M5GFX` (NEVER add standalone `M5PM1` or `M5IOE1` libraries):
- **Display & Touch:** CO5300 466x466 AMOLED + CST820B touch via `M5.Display` / `M5.Touch` bridged into LVGL v9 display/indev drivers using PSRAM-backed double draw buffers (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`). Apply brightness safely (`10%–100%`).
- **OPI PSRAM:** Enforce `board_build.arduino.memory_type = qio_opi` and `-DBOARD_HAS_PSRAM` in `platformio.ini`.
- **IMU (BMI270 via `M5.Imu`):** Read accelerometer for step counting (awards 1 XP + 1 Coin per 10 steps, accelerates egg hatching), tilt steering in Berry Catch, and shake detection (> 2.2G burst) for Shake-to-Clean / Shake-to-Play.
- **RTC (RX8130CE via `M5.Rtc`):** Read real time on boot to set Day/Sunset/Night background and compute offline elapsed time since `last_save_epoch` (capping offline stat decay gracefully so the pet never dies unfairly overnight).
- **Audio (ES8311 + AW8737A via `M5.Speaker`):** Initialize `M5.Speaker` with reasonable default volume (e.g., 140/255), play `mmx` PCM voice clips via `M5.Speaker.playRaw()` and 8-bit chiptune tones via `M5.Speaker.tone()`.
- **Haptics (Vibration Motor):** Trigger short non-blocking pulses for taps (20ms), level-up (double 60ms), evolution (triple pulse), and alerts. Inspect `./reference/M5StopWatch-UserDemo` if present to use the exact M5IOE1 IO9 vibration motor API supported by the installed `M5Unified` version (gracefully no-op if unavailable without breaking compilation).
- **Instant NVS Persistence (`Preferences`):** Because the StopWatch power button is controlled by the M5PM1 PMIC and cuts power without a software shutdown callback, save the packed `PetSaveData` struct (with magic header + CRC32) to NVS immediately after EVERY care action, purchase, mini-game finish, level-up, evolution, and every 60 seconds.

---

## PHASE 4: PC SIMULATOR (`[env:native]`) & AUTOMATED VISUAL QA WITH `mmx vision`

1. In `src/hw/hw_native.cpp`:
   - Render the 466x466 circular-clipped screen (`LV_RADIUS_CIRCLE` + `clip_corner = true` on a dark matte bezel frame so exact round clipping is unmistakable).
   - Map PC controls: Mouse = Touch, `Left/A` = `BtnA`, `Right/B/Enter` = `BtnB`, `S` = Shake IMU, `W` = +25 Steps, `D` = Open Debug Menu, `1/2/3` = Force Day/Sunset/Night, `P` = Save PNG screenshot.
   - Play both `mmx` voice clips and chiptune tones through SDL2 Audio.
   - Persist save data to `./sim_save.json` so restarting the simulator restores the pet.
   - Add CLI screenshot automation flag: `--qa-shots <out_dir>` which automatically renders and saves 6 crisp PNG screenshots (`01_title_eggs.png`, `02_stage_day.png`, `03_stage_night.png`, `04_minigame.png`, `05_evolution_lv100.png`, `06_stats_dex.png`) and exits cleanly.
2. **Build & Run Visual QA Loop:**
   - Run `pio run -e native` and fix all warnings/errors.
   - Run the compiled binary with `--qa-shots ./qa_screenshots/`.
   - Run `mmx vision ./qa_screenshots/01_title_eggs.png --prompt "Inspect this 466x466 circular smartwatch UI screenshot. Report any text clipped by the circular edge, overlapping HUD elements, unreadable fonts, or broken transparency."` (and repeat for `02_stage_day.png`, `05_evolution_lv100.png`, and `06_stats_dex.png`).
   - If `mmx vision` spots ANY clipping, overlap, or visual flaw, fix the LVGL layout coordinates, rebuild, and re-verify until clean.
3. **Verify ESP32-S3 Firmware Build:**
   - Run `pio run -e m5stack-stopwatch` and verify **zero errors** and report exact Flash % and RAM % usage.
4. **Launch Interactive Preview:**
   - Launch the compiled `[env:native]` desktop `.exe` so I can play-test the 466x466 circular Tamagotchi immediately on Windows.
   - Summarize the controls, file tree, Flash/RAM footprint, and the exact `pio run -e m5stack-stopwatch -t upload` command (reminding me to hold the StopWatch power button until the green LED blinks for download mode).