# Test games for the RG35XX SP

Forty-five games, three per system, for checking that a retro-gaming stack on
this handheld is behaving. The device: Allwinner H700 (4x Cortex-A53, 1.4 GHz
stock, 1.5 GHz with ROCKNIX's overclock), dual-core Mali-G31 MP2 under
Panfrost, 1 GB LPDDR4, 640x480 4:3 panel, d-pad and ABXY, L1/L2/R1/R2, no
analog stick, no L3/R3, Hall-sensor lid.

## How the systems were picked

"Most popular" here means two things together: the system ships as a default
shelf in the front-ends people actually run on an H700 (ROCKNIX, Knulli /
Batocera, muOS, MinUI), and it takes a real share of a card's playtime rather
than being present for completeness. In practice that is the set which
ROCKNIX's H700 page, Knulli's device page and Retro Game Corps' RG35XX-family
starter guide all list, and which ZyperOS's own shelf order in
`config/systems.cfg` treats as the everyday ones. Ties were broken by how often
the system comes up in "does it run on the H700" discussion. Fifteen is the
head of that list; systems that are shipped but are not the head of it are in
the tail table at the end rather than left out silently.

## The three roles

- **Baseline**: common, cheap, representative. If this misses its rate or
  crackles, the stack is broken, not the game.
- **A, throughput**: the legitimate worst case for the system's normal
  hardware: extra silicon in the cartridge, mode 7, software 3D, high sprite
  counts, huge ROM streaming.
- **B, correctness**: a different failure class: a raster or blending effect
  emulated wrongly, a coprocessor or mapper handled approximately, save or
  RTC dependence, or timing that must match the original hardware rather than
  beat it.

A and B are never the same class of problem for the same system.

## What "healthy" means

Full rate for the system as measured in `diatom/docs/reference/core-facts.md`
(NES 60.0998, SNES 60.0985, Game Boy and GBA 59.7275, Genesis, Master System
and Game Gear 59.9227, PC Engine 59.8200, PlayStation 60.0000; PAL variants are
50 Hz), with no audio crackle or dropped samples, no frameskip needed, and
input within a frame. Where a game is *expected* to be slower than its system's
rate, the row says so: a pass is not always 60.

Two things temper every number below. First, the Pixel 2 measurements quoted
from `config/systems.cfg` and `core-facts.md` come from a Snapdragon 835, which
has roughly three times the H700's per-core performance; treat them as an upper
bound and expect two to three times the frame time. Second, the SP has no
analog stick: N64, Dreamcast, PlayStation and PSP analog input arrives as the
d-pad (`stick|N64|dpad`, `stick|DC|dpad|off`, `stick|PS1|plain|off`), so a game
that needs fine analog control is a poor baseline whatever the frame rate says.

**Confidence**: high = the failure mode is well documented and widely
reproduced; medium = I believe it, but not measured on an H700; low = folklore
or thin evidence, and I say so.

Core names are the libretro ones. Where this repository's shelf default differs
from what ROCKNIX-style builds use, both are given. Licences matter for anyone
shipping an image: `snes9x2010` and `genesis_plus_gx` are non-commercial,
`mgba` is MPL-2.0, the rest are GPL (see `diatom/CORES.md`).

---

## 1. NES / Famicom

Core `fceumm` (light; also the ROCKNIX default). BIOS: none. Famicom Disk System
images need `Bios/disksys.rom`.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Super Mario Bros. (World) | The most common NES cart there is; scrolling, sprites and APU in one short test | Locked 60.0998, no crackle, d-pad 1:1 | `fceumm` (light) | none | high |
| A | Kirby's Adventure (USA) | MMC3 with a scanline IRQ, the NES's heaviest normal workload; 45% of a frame even at the Pixel 2's reduced clock | Still locked at 60; a dip means the clock ceiling is misconfigured, not the core | `fceumm` (light) | none | high |
| B | Mike Tyson's Punch-Out!! (USA) | Sprite-0 hit timing: get it wrong and fighters flicker or the tells come at the wrong instant | No flickering sprites, opponents' wind-ups land where they should | `fceumm` (light) | none | high |

The NES has no genuine throughput pathology: no licensed cart comes close to
straining an H700. Row A is the closest thing, and it is really a mapper test.

## 2. SNES / Super Famicom

Core `snes9x2010` (medium: C, with speedhacks; the accurate alternative
`snes9x` costs roughly half again the frame time). BIOS: none.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Super Mario World (USA) | The reference SNES workload: mode 7 boss rooms, plenty of sprites, Mode 1 everywhere else | Locked 60.0985 | `snes9x2010` (medium) | none | high |
| A | Star Fox (USA) (Rev 1) | SuperFX GSU-1 doing filled 3D; 81% of a frame on the project's own measurements, the heaviest SNES content it has numbers for | 60 with dips in busy starfields; ~50 in the worst scenes acceptable if audio keeps up | `snes9x2010` (medium) | none | high |
| B | Super Mario RPG - Legend of the Seven Stars (USA) | SA-1 coprocessor plus battery save; the core supports SA-1 but through speedhacks, and crashes or garbled saves are the reported failure | Intro, first battle, save and reload all clean, no hang | `snes9x2010` (medium) | none | medium |

Alternate for B if SA-1 proves fine: Kirby's Dream Land 3 (USA), for offset-per-
tile and hi-colour glitches.

## 3. Game Boy / Game Boy Color

Core `mgba,gambatte` here (mGBA first, so mGBA is the default); ROCKNIX and
Knulli default to `gambatte` (light and very accurate). BIOS: none required;
`dmg_boot.bin` / `gbc_boot.bin` only for the boot animation and a few edge
cases.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Super Mario Land (World) | Scrolling, sprites and DMG sound in a two-minute test | Locked 59.7275, no stutter on room change | mGBA or gambatte (light) | none | high |
| A | Shantae (USA, Europe) | GBC-only, the largest common cart, MBC5 streaming throughout; the heaviest real GBC workload | 59.7275 with no hitch at room transitions | mGBA or gambatte (light) | none | medium |
| B | Pokemon Crystal Version (USA, Europe) (Rev 1) | MBC3 with an RTC: time-of-day events and the day/night palette break if the clock is not carried across a power cycle | Clock advances after a power cycle, palettes change by hour, save survives | mGBA or gambatte (light) | none | high |

Honest caveat on A: no Game Boy title should strain this SoC. A failure there
means broken streaming or a bad ROM, not a slow CPU.

## 4. Game Boy Advance

Core `mgba` (medium; 50% of a frame on Golden Sun at the Pixel 2's reduced
clock). `gpsp` is the light fallback, less accurate. BIOS: `gba_bios.bin`
optional but recommended (multiboot and a few titles).

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Metroid Fusion (USA) | Sprite scaling, alpha blending and a busy HUD; the project measured 58.6-59.1 new frames a second on it | Locked 59.7275, no slowdown in boss rooms | `mgba` (medium) | `gba_bios.bin` optional | high |
| A | V-Rally 3 (USA, Europe) | Software 3D racer, among the heaviest GBA carts, and the one that separates mGBA from gpsp | 50-60 with dips, music never crackling | `mgba` (medium) | optional | medium |
| B | Pokemon Emerald Version (USA, Europe) | RTC plus 128 KB flash save; the most-played GBA game, so its save and clock bugs are the most-reported class | RTC advances, save persists, no "save file corrupted" | `mgba` (medium) | optional | high |

Related support case, not a correctness case: Boktai (USA) needs its solar
sensor emulated; without it the guns never charge.

## 5. Genesis / Mega Drive

Core `genesis_plus_gx` (light to medium: 0.32 ms a frame for Sonic 2 in a
container, against PicoDrive's 0.09). BIOS: none.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Sonic the Hedgehog 2 (World) | The reference Genesis workload and the project's own benchmark title | Locked 59.9227 | `genesis_plus_gx` (medium) | none | high |
| A | Virtua Racing (USA) | SVP DSP in the cartridge, real extra silicon; the only Genesis title that left the project's reduced clock ceiling at its first late frame | Full rate with polygon cars; a hang or black screen means SVP is unsupported | `genesis_plus_gx` (medium) | none | high |
| B | Sonic the Hedgehog 3 & Knuckles (World) | Lock-on stacking plus 8 KB SRAM plus timing-sensitive bonus stages: a save and cart-configuration class | Save persists, Knuckles routes load, intro music stays in sync | `genesis_plus_gx` (medium) | none | medium |

For the raster subgroup (visual glitches rather than saves), the usual picks are
The Adventures of Batman & Robin (USA) and Red Zone (USA, Europe); both are
folklore-grade as tests, so they are alternatives, not rows.

## 6. Master System / Game Gear

One core for both, `genesis_plus_gx` (light). BIOS: none; `bios.sms` only for the
SMS boot logo.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Sonic the Hedgehog (USA, Europe) | Common, representative scrolling and sprite work | Locked 59.9227 | `genesis_plus_gx` (light) | none | high |
| A | Space Harrier (World) | Sprite-scaled pseudo-3D, the SMS's most expensive effect | Full rate; nothing here should load this SoC at all | `genesis_plus_gx` (light) | none | low |
| B | Phantasy Star (Japan) (FM Sound Unit) | The YM2413 FM unit: games come out with PSG-only music and wrong instruments unless the FM path is on | FM instruments audible, not the PSG fallback | `genesis_plus_gx` (light) | none | medium |

Game Gear uses the same core; use Sonic the Hedgehog (World) [GG] as its smoke
test and Streets of Rage 2 (GG) for the 160x144 viewport crop. The exact
No-Intro suffix on the FM Phantasy Star image is the weak point of row B.

## 7. PC Engine / TurboGrafx-16 (+ CD)

Core `mednafen_pce_fast` (light) for HuCards and CDs; `mednafen_pce` is the
accurate, heavier alternative. BIOS: none for HuCards; `Bios/syscard3.pce` for
CD images.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Blazing Lazers (USA) | Sprite-heavy vertical shooter, i.e. what the hardware was for | Locked 59.82 | `mednafen_pce_fast` (light) | none | high |
| A | Ginga Fukei Densetsu Sapphire (Japan) | CD title with famously huge sprites, the platform's standard stress case | 59.82 with brief dips; CD audio never desyncs | `mednafen_pce_fast` (light) | `syscard3.pce` | medium |
| B | Akumajou Dracula X - Chi no Rondo (Japan) | CD-DA plus ADPCM plus level-load timing: audio-format and timing class | Music and voice both correct, no stutter at stage loads | `mednafen_pce_fast` (light) | `syscard3.pce` | medium |

SuperGrafx content (Daimakaimura (Japan)) is the other support class; whether
`mednafen_pce_fast` honours `.sgx` the way the accurate core does is unverified
on this build.

## 8. Arcade

Core `fbneo` (medium; sets must match FBNeo's release, since sets are checked
chip by chip). BIOS: none for CPS hardware; `neogeo.zip` for Neo Geo sets.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Street Fighter II' - Champion Edition (World 920313), set `sf2ce` | CPS1 is the cheapest thing in the arcade library and the most common | Locked ~59.6, no sound stutter | `fbneo` (light-medium) | none | high |
| A | Street Fighter III 3rd Strike (Japan 990608, no CD), set `sfiii3n` | CPS3: two SH-2s and the largest common ROM set, the heaviest driver anyone actually runs here | 50-60 with dips; a locked 30 with crackle is a fail | `fbneo` (heavy for the platform) | none | medium |
| B | Darius (World), set `darius` | Triple-monitor board: a display-geometry and screen-layout test rather than a speed test | All three screens visible and uncropped, or correctly laid out per the front-end's screen setting | `fbneo` (medium) | none | low |

QSound on CPS2 (Night Warriors (Euro 950316)) is the other audio-accuracy
suspect; the DSP chain has never matched hardware exactly, but it fails
audibly, not fatally.

## 9. Neo Geo (AES / MVS)

Core `fbneo`, the same core as the Arcade shelf. BIOS: `neogeo.zip` required.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Metal Slug - Super Vehicle-001 (NGM-201), set `mslug` | In every collection, and a fair sample of the sprite and zoom workload | Locked ~59.2 | `fbneo` (medium) | `neogeo.zip` | high |
| A | Metal Slug 3 (NGM-2560), set `mslug3` | Largest sprites and most zoom, the heaviest common cartridge | 55-60 with dips in the busiest scenes, audio intact | `fbneo` (medium) | `neogeo.zip` | medium |
| B | Metal Slug 2 (NGM-2410), set `mslug2` | Its slowdown is authentic: the board hits its own sprite and CPU limits, so a core that runs it smoothly is over-fast | The same chugs as real hardware in the crowded bits | `fbneo` (medium) | `neogeo.zip` | medium |

## 10. PlayStation

Core `pcsx_rearmed` (medium to heavy; the shelf also depends on frameskip
`auto`). BIOS: `Bios/scph5501.bin` (US).

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Crash Bandicoot (USA) | Well-optimised 3D, extremely common, and forgiving of the core's approximations | Locked 60 at 320x240 internal, no audio crackle | `pcsx_rearmed` (medium) | `scph5501.bin` | high |
| A | Tekken 3 (USA) | Heavy 3D plus CD streaming, the usual "can it do 3D PS1" title | 55-60, dips in intros and multi-hit effects acceptable | `pcsx_rearmed` (medium) | `scph5501.bin` | medium |
| B | Chrono Cross (USA) (Disc 1) | CD-DA and streaming timing: freezes and music desync are the classic failure in this class | Intro FMV and the dream sequence complete, music continuous, disc swap clean | `pcsx_rearmed` (medium) | `scph5501.bin` | medium |

The project's own measured PS1 set is Metal Gear Solid, Tony Hawk's Pro Skater 2
and Peter Pan; those are known-good and can stand in for the baseline if the
card already has them.

## 11. Nintendo 64

Cores `parallel_n64` (default, Glide64 on GLES2) and `mupen64plus_next`
(GLideN64 on GLES3, for games Glide64 draws badly); ROCKNIX labels its
alternate "Mupen64Plus-SA". BIOS: none. Both need GPU frames. The d-pad is the
stick.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Super Mario 64 (USA) | The most-reported N64 title; full speed on the Pixel 2, and the first thing anyone tries | 45-60 with brief audio crackle at scene loads; playable on the d-pad | `parallel_n64` (heavy) | none | medium |
| A | Perfect Dark (USA) (Rev 1) | Expansion Pak plus the heaviest engine on the system | 20-30 and stable: a pass here is "boots, plays, no crash", not full speed | `parallel_n64` (heavy) | none | medium |
| B | Star Fox 64 (USA) | RSP microcode through HLE, plus Rumble Pak: wrong microcode shows as missing or garbled effects | Correct laser/explosion effects, no missing layers, rumble on | `parallel_n64` (heavy) | none | medium |

Star Wars: Rogue Squadron (USA) is the extreme version of row B: Factor 5's
custom microcode and framebuffer effects, frequently unusable.

## 12. Dreamcast

Cores `flycast2021` (default, GPU frames) and a standalone Flycast 2.7. BIOS:
`Bios/dc/dc_boot.bin` (plus the VMU file beside it).

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Crazy Taxi 2 (USA) | The title this repository used to show full speed at 320x240 on a Pixel 2; on an H700 expect less | 40-60 with dips, sound not breaking up | `flycast2021` (heavy) | `dc/dc_boot.bin` | medium |
| A | Shenmue (USA) (Disc 1) | Open-world streaming, the heaviest Dreamcast content there is | Boots and plays at 20-30; not full speed, and not expected to be | `flycast2021` (heavy) | `dc/dc_boot.bin` | medium |
| B | Seaman (USA) | Microphone plus VMU clock: an input-device and RTC class rather than a rendering one | Mic input reaches the game, the clock advances across a power cycle | `flycast2021` (heavy) | `dc/dc_boot.bin` | low |

Sonic Adventure (USA) is the better-known baseline if Crazy Taxi 2 is not on
hand. The Dreamcast's classic *visual* class is PowerVR2 translucency ordering,
best seen in Sonic Adventure's water; it is a poor test because "slightly wrong"
is hard to call without a reference.

## 13. Atari 2600

Core `stella2014` (light: 3.0 MB against mainline's 7.3). BIOS: none.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Pitfall! (USA) | 38% of a frame at the Pixel 2's reduced clock; the cheapest possible smoke test | Full rate, no flicker | `stella2014` (light) | none | high |
| A | Pitfall II - Lost Caverns (USA) | DPC coprocessor in the cartridge: custom graphics and three-voice music on the cart's own silicon | Full rate, music present; a crash or garbage means the mapper is unsupported | `stella2014` (light) | none | medium |
| B | Kaboom! (USA) | Paddle controllers: analog timing read through the TIA, so a d-pad mapping costs precision rather than frames | Playable with a sane paddle mapping, buckets not skipping | `stella2014` (light) | none | medium |

If the card is testing emulation rather than playability, the TIA/HMOVE
undocumented behaviour shows up in homebrew with coprocessors (Draconian).

## 14. Neo Geo Pocket Color

Core `mednafen_ngp` (light on CPU, memory-bound: 87% at even the reduced clock in
the project's measurements). BIOS: none required.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | SNK vs. Capcom - The Match of the Millennium (World) | The platform's most common cart and a fair sample of its sprite handling | Locked 59.7 | `mednafen_ngp` (light) | none | high |
| A | Metal Slug - 2nd Mission (World) | Biggest sprites and scrolling on the platform; 63% of a frame in the project's numbers | Full rate; a dip points at the memory clock, not the core | `mednafen_ngp` (light) | none | medium |
| B | Sonic the Hedgehog - Pocket Adventure (World) | Heavy sprite scaling plus a battery save: scaling artefacts are the visible failure | Smooth scaling at speed, save persists | `mednafen_ngp` (light) | none | low |

This section is the weakest in the document: the NGPC has no credible
throughput pathology, so both pathological rows are judgment calls.

## 15. WonderSwan / WonderSwan Color

Core `mednafen_wswan` (light), one core on two shelves. BIOS: none.

| Role | Game | Why | Healthy | Core | BIOS | Conf |
|---|---|---|---|---|---|---|
| Baseline | Final Fantasy (Japan) (WonderSwan Color) | Common WSC cart exercising the 16-bit colour mode | Locked 75 Hz (the WS panel's rate) with no tearing | `mednafen_wswan` (light) | none | medium |
| A | Judgement Silversword - Rebirth Edition (Japan) | Bullet-dense homebrew that leans on the Colour's extra VRAM | Full rate with all bullets drawn | `mednafen_wswan` (light) | none | low |
| B | Makaimura (Japan) | A mono-WS cart in a Colour handheld: mode and palette detection is where this platform misbehaves | Correct mono palette, no wrong-colour or double-speed artefacts | `mednafen_wswan` (light) | none | low |

The WonderSwan runs at 75.47 Hz, above the panel's 60, so "full speed" here is a
pacing decision as much as a performance one.

---

## Shipped, but not in the top fifteen

One smoke test each, rather than three; these are completeness shelves.

| System | Smoke test | Note |
|---|---|---|
| 32X | Virtua Racing Deluxe (USA) | `picodrive` only, and it needs no BIOS; the project has booted this and Knuckles' Chaotix without one |
| Sega CD | Sonic CD (USA) | `picodrive`, `Bios/bios_CD_U.bin`; 55% of a frame at the reduced clock |
| Virtual Boy | Virtual Boy Wario Land (Japan, USA) | `mednafen_vb`, drawn as one red image; dual-eye rendering is the interesting part |
| Neo Geo CD | Metal Slug (Japan) | `neocd`, `Bios/neocd/neocd.bin`; long loads are authentic |
| Atari Lynx | California Games (USA, Europe) | `handy`, needs `Bios/lynxboot.img` |
| MSX2 | Aleste (Japan) | `bluemsx`, needs its Machines/ and Databases/ folders in Bios |
| ColecoVision | Donkey Kong (USA, Europe) | `gearcoleco`, needs `Bios/coleco.rom` |
| Atari 5200 / 7800 | Pitfall! / Klax | `a5200` (BIOS optional), `prosystem` (BIOS optional) |
| SG-1000 | Flicky (Japan) | `genesis_plus_gx`; `.sg` extension is what makes it an SG-1000 game |
| Game & Watch | any `.mgw` | `gw` core |
| Pokemon Mini | Pokemon Party mini (Japan) | `pokemini`, free BIOS built in |
| MAME | a 0.78-era set | `mame2003_plus`; a *different* romset from the Arcade shelf's FBNeo sets |
| NAOMI / Atomiswave | Virtua Tennis / Metal Slug 6 | `flycast2021` plus `Bios/dc/naomi.zip` or `awbios.zip` |
| PICO-8 / TIC-80 | any cart | fantasy consoles, no hardware to emulate |

## What this hardware should not be asked to run

These are not omissions; they are honest limits of an H700 with a Mali-G31.

- **Saturn.** `yabasanshiro` is the only core here that runs at all, and it
  does not run well: 37 of 60 fps on a lighter RK3326 for Flicky's Flock, and
  Virtua Fighter 2's 704x448 mode at roughly a third of its speed. It also
  refuses discs without a real BIOS (`saturn_bios.bin`, `sega_101.bin` or
  `mpr-17933.bin`). Treat it as a curiosity, not a supported system.
- **PSP.** `ppsspp` with GPU frames runs heavy titles at 0.31x to 0.62x their
  speed *on a Pixel 2*, with every frame drawn. Frameskip lifts Tekken 6 to
  1.00x and Gran Turismo only to 0.73x. The H700 is well below the Pixel 2, so
  most of the library is out of reach; a handful of 2D and simple 3D titles are
  curiosity-grade. It is also the one system here that the project deliberately
  runs with frameskip enabled, which flatters the numbers.
- **Nintendo DS.** `dsperate` exists, but two 320x240 screens on one 640x480
  panel plus a stylus is a usability wall before it is a performance wall, and
  there are no measurements on this silicon. Bonus shelf at best.
- **3DO.** `opera` boots with `panafz10.bin` and runs some discs, but it is in
  the same marginal band as the Saturn. Not a test target.
- **GameCube, Wii, PS2, 3DS, Switch.** No. There is no path on this SoC at all.

Close to the line, worth measuring but not worth promising: N64 and Dreamcast
(rows 11 and 12 above) are "boots and plays, too slow in places" on this class of
hardware, not "full speed". Any card claiming otherwise is measuring a Pixel 2.
