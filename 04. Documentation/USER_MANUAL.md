# User Manual — PIXELPOCKET COLOUR

PIXELPOCKET COLOUR turns the M5Stack StopWatch C152 into an 8-bit virtual pet.
The printable [owner quick reference](../quick-reference.html) shows the dial
map and controls on one card; the [USB setup companion](../companion/index.html)
connects to the watch from desktop Chrome or Edge.

## 1. First start

1. On the **Title** screen, step through the eggs with the left button (BtnA) and
   choose one with the right button (BtnB) or a tap.
2. Hatch it by walking (the BMI270 step counter adds hatch progress) or by
   tapping the egg; ten taps hatch it.
3. Your pet then lives on the **Stage** habitat. The left rim arc is level XP,
   the right rim arc is the care score, and four micro-pills show hunger,
   happiness, energy and hygiene.

## 2. Controls

| Input | Action |
|---|---|
| BtnA (left) tap | Open *More* from Stage, move the menu highlight, cycle Retro Memory pads, move left in Berry Catch |
| BtnA hold (~0.4 s) | Back / leave a screen |
| BtnB (right) press | Favourite treat on Stage, confirm the highlighted item, strike the Timing ring, move right in Berry Catch |
| BtnB hold | Leave a mini-game |
| A + B together | Leave Berry Catch |
| Tap / drag | Everything on screen is touch-enabled; hold the pet for a Big Hug |
| Shake | Quick clean |
| Raise wrist | Wake the display (Tilt Wake, can be turned off) |

The first press while the screen is dimmed (Always-On Display) or after sleep
only wakes the watch; it never triggers an action.

## 3. Care, evolution and mini-games

- Feed, clean, heal, play and put the pet to sleep from the action dock. Care
  keeps the care score high; at Lv.15 a care score of 70 or more chooses the
  heroic branch, below 70 the chaotic one. Every species reaches its legend
  form at Lv.100.
- Each species has a passive perk (for example +20 % coins, +20 % step XP or
  +10 % all XP) listed on the quick reference.
- Mini-games: **Berry Catch** (catch berries, dodge skulls), **Timing Strike**
  (hit the gold arc) and **Retro Memory** (repeat the colour sequence). Coins
  buy hats and vitamins in the Shop.

## 4. Display and power

- After the idle timeout (default 25 s) the screen switches to a pure black
  Always-On Display with a clock that shifts slightly every minute to avoid
  burn-in. After the sleep timeout (default 90 s) the watch light-sleeps on
  battery. It never sleeps while USB power is attached.
- Quiet Hours (22:00–06:59) silence non-urgent alerts.

## 5. USB setup companion

1. Connect a USB-C data cable and open [companion/index.html](../companion/index.html)
   in desktop Chrome or Edge.
2. Press **Connect Watch (USB)** and choose the StopWatch port.
3. **USB Time & Settings**: sync the clock to the computer, set the Always-On
   timeout (0–300 s, 0 = off) and Sleep timeout (15–600 s), Tilt Wake and Quiet
   Hours. Empty or non-numeric fields are refused before anything is sent, and
   the page reports whether the watch accepted the settings.
4. **Live Pet & Telemetry**: pet, coins, battery and memory, care actions, the
   device event log, and clearing a stored core dump or boot strikes.

Unplugging the watch is detected; the page switches back to *Not connected*.

## 6. Saves and updates

The pet is stored in two NVS save slots (primary and backup) and survives power
loss and firmware updates. To flash new firmware, follow the
[development guide](DEVELOPMENT.md#build-and-preview).

## Reading the screen map

Match the numbers on the main display to the numbered descriptions. Red markers identify actions. Blue markers identify readings.
On a phone, scroll below the dial for the full list. The README also has an expandable text guide.
