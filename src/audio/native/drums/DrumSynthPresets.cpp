#include "DrumSynthPresets.h"

namespace angeldaw {

namespace {
using M = DrumSynthModel;

DrumPreset makeP(const char* name, const char* style, M model,
                 float tune, float decayMs, float punch, float tone, float grit, float gainDb,
                 int character, int gritMode, float stereoWidth) {
    DrumPreset p;
    p.name = name;
    p.style = style;
    p.params = { model, name, tune, decayMs, punch, tone, grit, gainDb, character, gritMode, stereoWidth };
    return p;
}

DrumKitPadSpec makePad(const char* padName, int note, int choke, const char* hex, const DrumPreset& dp) {
    DrumKitPadSpec s;
    s.name = padName;
    s.midiNote = note;
    s.chokeGroup = choke;
    s.colorHex = hex;
    s.params = dp.params;
    return s;
}
} // namespace

const std::vector<DrumPreset>& getDrumSynthPresets() {
    static const std::vector<DrumPreset> presets = {
        // Kick (8) — character: 0=808, 1=909, 2=Acoustic/Afro | gritMode: 0=Tube, 1=HardClip, 2=LoFi | stereoWidth: 0
        makeP("Punchy Trap Kick",    "Trap",      M::Kick,  0.0f, 240.0f, 88.0f, 58.0f, 38.0f,  0.5f, 0, 1, 0.0f),
        makeP("Deep 808 Thump",      "808/909",   M::Kick, -5.0f, 680.0f, 54.0f, 22.0f,  6.0f,  0.5f, 0, 0, 0.0f),
        makeP("Afro Bounce Kick",    "Afrobeats", M::Kick,  3.0f, 105.0f, 82.0f, 64.0f, 18.0f,  0.0f, 2, 0, 0.0f),
        makeP("Amapiano Soft Kick",  "Amapiano",  M::Kick,  1.5f, 185.0f, 52.0f, 38.0f, 10.0f,  0.0f, 2, 0, 0.0f),
        makeP("R&B Pillow Kick",     "R&B",       M::Kick, -3.5f, 340.0f, 36.0f, 14.0f,  4.0f,  0.0f, 0, 0, 0.0f),
        makeP("Lo-Fi Dusty Kick",    "Lo-Fi",     M::Kick, -2.0f, 260.0f, 48.0f, 18.0f, 62.0f,  0.0f, 2, 2, 0.0f),
        makeP("909 Club Kick",       "808/909",   M::Kick,  1.5f, 310.0f, 90.0f, 72.0f, 32.0f,  0.5f, 1, 1, 0.0f),
        makeP("Hard Rage Kick",      "Trap",      M::Kick,  0.5f, 210.0f, 96.0f, 84.0f, 88.0f, -1.5f, 1, 1, 0.0f),

        // Snare (8) — character: 0=808, 1=909/Trap, 2=Rim-Snare/Afro | stereoWidth: 0
        makeP("Crisp Trap Snare",    "Trap",      M::Snare,  3.0f, 195.0f, 92.0f, 90.0f, 28.0f,  0.0f, 1, 1, 0.0f),
        makeP("808 Analog Snare",    "808/909",   M::Snare,  0.0f, 180.0f, 62.0f, 54.0f, 10.0f,  0.0f, 0, 0, 0.0f),
        makeP("909 Punch Snare",     "808/909",   M::Snare,  1.0f, 260.0f, 84.0f, 68.0f, 34.0f,  0.0f, 1, 1, 0.0f),
        makeP("R&B Tight Snare",     "R&B",       M::Snare, -2.5f, 110.0f, 54.0f, 26.0f, 12.0f,  0.0f, 0, 0, 0.0f),
        makeP("Afro Pop Snare",      "Afrobeats", M::Snare,  4.5f, 145.0f, 76.0f, 62.0f, 18.0f,  0.0f, 2, 0, 0.0f),
        makeP("Lo-Fi Tape Snare",    "Lo-Fi",     M::Snare, -4.5f, 220.0f, 44.0f, 18.0f, 68.0f,  0.0f, 0, 2, 0.0f),
        makeP("Amapiano Rim-Snare",  "Amapiano",  M::Snare,  6.0f,  85.0f, 86.0f, 48.0f, 14.0f,  0.0f, 2, 0, 0.0f),
        makeP("Dark Industrial Snare","Trap",     M::Snare, -7.0f, 420.0f, 88.0f, 74.0f, 84.0f, -1.0f, 1, 1, 0.0f),

        // Clap (8) — character: 0=808/909, 1=Tight Snap/Drill, 2=Crowd/Wide
        makeP("Metro Trap Clap",     "Trap",      M::Clap,  0.0f, 260.0f, 76.0f, 64.0f, 24.0f,  0.0f, 0, 0, 25.0f),
        makeP("808 Classic Clap",    "808/909",   M::Clap,  0.0f, 210.0f, 68.0f, 56.0f,  8.0f,  0.0f, 0, 0, 10.0f),
        makeP("909 Wide Clap",       "808/909",   M::Clap,  1.0f, 380.0f, 72.0f, 72.0f, 26.0f,  0.0f, 0, 1, 65.0f),
        makeP("R&B Finger Clap",     "R&B",       M::Clap,  6.0f,  85.0f, 92.0f, 48.0f,  8.0f,  0.0f, 1, 0,  0.0f),
        makeP("Afro Crowd Clap",     "Afrobeats", M::Clap, -1.5f, 460.0f, 46.0f, 58.0f, 18.0f,  0.0f, 2, 0, 75.0f),
        makeP("Amapiano Crisp Clap", "Amapiano",  M::Clap,  3.0f, 175.0f, 82.0f, 70.0f, 14.0f,  0.0f, 1, 0, 30.0f),
        makeP("Lo-Fi Vinyl Clap",    "Lo-Fi",     M::Clap, -4.0f, 250.0f, 48.0f, 20.0f, 65.0f,  0.0f, 2, 2, 20.0f),
        makeP("Sharp Drill Clap",    "Trap",      M::Clap,  4.0f, 120.0f, 94.0f, 92.0f, 58.0f, -0.5f, 1, 1, 18.0f),

        // Closed Hat (8) — character: 0=Classic Metallic, 1=Trap/Drill, 2=Lo-Fi Crushed
        makeP("Trap Crisp Hat",      "Trap",      M::ClosedHat,  4.0f,  52.0f, 82.0f, 82.0f, 16.0f, -2.0f, 1, 1, 20.0f),
        makeP("808 Metallic CH",     "808/909",   M::ClosedHat,  0.0f,  62.0f, 64.0f, 60.0f,  4.0f, -2.0f, 0, 0,  8.0f),
        makeP("909 Tight CH",        "808/909",   M::ClosedHat,  2.5f,  78.0f, 80.0f, 76.0f, 22.0f, -2.0f, 0, 1, 18.0f),
        makeP("Afro Pocket Hat",     "Afrobeats", M::ClosedHat, -1.5f,  68.0f, 64.0f, 48.0f,  8.0f, -2.0f, 0, 0, 28.0f),
        makeP("Amapiano Tick Hat",   "Amapiano",  M::ClosedHat,  7.0f,  22.0f, 90.0f, 86.0f,  4.0f, -2.0f, 1, 0, 14.0f),
        makeP("R&B Silky Hat",       "R&B",       M::ClosedHat, -4.5f,  95.0f, 45.0f, 36.0f,  4.0f, -2.5f, 0, 0, 35.0f),
        makeP("Lo-Fi Dusty Hat",     "Lo-Fi",     M::ClosedHat, -9.0f, 130.0f, 40.0f, 22.0f, 62.0f, -2.5f, 2, 2, 16.0f),
        makeP("Dark Drill Hat",      "Trap",      M::ClosedHat, 10.0f,  28.0f, 95.0f, 94.0f, 32.0f, -2.0f, 1, 1, 24.0f),

        // Open Hat (8) — character: 0=Classic Metallic, 1=Trap/Drill, 2=Lo-Fi Crushed
        makeP("Trap Open Sizzle",    "Trap",      M::OpenHat,  3.5f, 460.0f, 76.0f, 84.0f, 24.0f, -2.0f, 1, 1, 32.0f),
        makeP("808 Classic OH",      "808/909",   M::OpenHat,  0.0f, 520.0f, 62.0f, 60.0f,  4.0f, -2.0f, 0, 0, 12.0f),
        makeP("909 Club OH",         "808/909",   M::OpenHat,  2.0f, 880.0f, 78.0f, 78.0f, 28.0f, -2.0f, 0, 1, 45.0f),
        makeP("Afro Splash Hat",     "Afrobeats", M::OpenHat, -2.0f, 310.0f, 68.0f, 54.0f, 10.0f, -2.0f, 0, 0, 35.0f),
        makeP("Amapiano Airy OH",    "Amapiano",  M::OpenHat,  6.0f, 380.0f, 74.0f, 74.0f,  6.0f, -2.0f, 1, 0, 40.0f),
        makeP("R&B Warm OH",         "R&B",       M::OpenHat, -5.0f, 540.0f, 44.0f, 34.0f,  4.0f, -2.5f, 0, 0, 38.0f),
        makeP("Lo-Fi Tape OH",       "Lo-Fi",     M::OpenHat, -8.0f, 420.0f, 40.0f, 22.0f, 58.0f, -2.5f, 2, 2, 22.0f),
        makeP("Minimal Crisp OH",    "808/909",   M::OpenHat,  8.0f, 175.0f, 88.0f, 90.0f, 16.0f, -2.0f, 1, 1, 20.0f),

        // Rim / Wood / Afro Perc (8) — character: 0=Wood/Clave, 1=Hollow/Afro Block, 2=Metallic/808 Rim
        makeP("Lagos Wood Rim",      "Afrobeats", M::RimPerc,  0.0f, 110.0f, 80.0f, 54.0f, 12.0f,  0.0f, 0, 0, 12.0f),
        makeP("Amapiano Clave",      "Amapiano",  M::RimPerc,  9.0f,  40.0f, 94.0f, 68.0f,  4.0f,  0.0f, 0, 0,  8.0f),
        makeP("808 Rimshot",         "808/909",   M::RimPerc,  2.0f,  75.0f, 86.0f, 72.0f, 20.0f,  0.0f, 2, 0,  0.0f),
        makeP("R&B Soft Wood",       "R&B",       M::RimPerc, -4.0f, 145.0f, 52.0f, 34.0f,  6.0f,  0.0f, 0, 0, 18.0f),
        makeP("Trap Hollow Perc",    "Trap",      M::RimPerc,  4.0f, 165.0f, 76.0f, 74.0f, 30.0f,  0.0f, 1, 1, 22.0f),
        makeP("Lo-Fi Crackle Rim",   "Lo-Fi",     M::RimPerc, -6.0f, 120.0f, 48.0f, 20.0f, 66.0f,  0.0f, 0, 2, 14.0f),
        makeP("Afro Talking Block",  "Afrobeats", M::RimPerc,  5.0f, 230.0f, 72.0f, 58.0f, 14.0f,  0.0f, 1, 0, 25.0f),
        makeP("909 Sharp Rim",       "808/909",   M::RimPerc,  6.0f,  65.0f, 92.0f, 88.0f, 40.0f,  0.0f, 2, 1, 10.0f),

        // Shaker / Cabasa (8) — character: 0=Fine Silk, 1=Cabasa/Gritty, 2=Shekere/Brush
        makeP("Afro Groove Shaker",  "Afrobeats", M::Shaker,  0.0f, 145.0f, 62.0f, 64.0f,  8.0f, -2.0f, 2, 0, 32.0f),
        makeP("Amapiano Cabasa",     "Amapiano",  M::Shaker,  3.0f, 105.0f, 82.0f, 76.0f, 28.0f, -2.0f, 1, 0, 24.0f),
        makeP("R&B Silk Shaker",     "R&B",       M::Shaker, -3.0f, 165.0f, 42.0f, 32.0f,  0.0f, -2.5f, 0, 0, 38.0f),
        makeP("Trap Tight Shaker",   "Trap",      M::Shaker,  5.0f,  75.0f, 88.0f, 84.0f, 20.0f, -2.0f, 1, 1, 18.0f),
        makeP("Lo-Fi Brush Shaker",  "Lo-Fi",     M::Shaker, -5.0f, 195.0f, 36.0f, 18.0f, 55.0f, -2.5f, 2, 2, 20.0f),
        makeP("808 Maraca",          "808/909",   M::Shaker,  2.0f,  90.0f, 76.0f, 68.0f,  6.0f, -2.0f, 0, 0, 10.0f),
        makeP("Island Shekere",      "Afrobeats", M::Shaker, -4.0f, 290.0f, 52.0f, 52.0f, 14.0f, -2.0f, 2, 0, 50.0f),
        makeP("Minimal Tick Shaker", "808/909",   M::Shaker,  8.0f,  45.0f, 94.0f, 90.0f, 12.0f, -2.0f, 1, 1, 16.0f),

        // Tom / Conga / Bongo (8) — character: 0=Analog Tom, 1=Hand Conga/Bongo, 2=Sub/Cinematic Tom
        makeP("Afro Warm Conga",     "Afrobeats", M::TomConga,   3.0f, 220.0f, 74.0f, 54.0f, 12.0f,  0.0f, 1, 0, 22.0f),
        makeP("Amapiano Bongo",      "Amapiano",  M::TomConga,   8.0f, 140.0f, 84.0f, 66.0f,  8.0f,  0.0f, 1, 0, 24.0f),
        makeP("808 Low Tom",         "808/909",   M::TomConga,  -5.0f, 360.0f, 64.0f, 38.0f,  6.0f,  0.0f, 0, 0,  8.0f),
        makeP("909 Punch Tom",       "808/909",   M::TomConga,   0.0f, 280.0f, 86.0f, 64.0f, 28.0f,  0.0f, 0, 1, 18.0f),
        makeP("R&B Mellow Tom",      "R&B",       M::TomConga,  -3.0f, 260.0f, 48.0f, 30.0f,  8.0f,  0.0f, 0, 0, 20.0f),
        makeP("Trap Sub Tom",        "Trap",      M::TomConga, -10.0f, 520.0f, 80.0f, 44.0f, 48.0f,  0.0f, 2, 1, 12.0f),
        makeP("Lo-Fi Tape Conga",    "Lo-Fi",     M::TomConga,   1.0f, 200.0f, 52.0f, 22.0f, 58.0f,  0.0f, 1, 2, 16.0f),
        makeP("High Afro Bongo",     "Afrobeats", M::TomConga,  12.0f, 110.0f, 82.0f, 72.0f, 10.0f,  0.0f, 1, 0, 30.0f),

        // Crash Cymbal, Ride Cymbal, Cowbell, Woodblock / Clave (8 new presets -> 72 total)
        makeP("Bright Studio Crash", "808/909",   M::CrashCymbal,    0.0f, 1600.0f, 68.0f, 74.0f, 10.0f, -2.0f, 0, 0, 62.0f),
        makeP("Dark Trap Crash",     "Trap",      M::CrashCymbal,   -4.0f, 1850.0f, 55.0f, 38.0f, 22.0f, -2.0f, 1, 0, 72.0f),
        makeP("Crisp Jazz Ride",     "R&B",       M::RideCymbal,     2.0f, 1100.0f, 72.0f, 66.0f,  6.0f, -2.0f, 0, 0, 48.0f),
        makeP("Club Ping Ride",      "808/909",   M::RideCymbal,     4.0f,  850.0f, 88.0f, 80.0f, 16.0f, -2.0f, 1, 1, 44.0f),
        makeP("Classic 808 Cowbell", "808/909",   M::Cowbell,        0.0f,  340.0f, 78.0f, 58.0f, 18.0f, -1.0f, 0, 0, 14.0f),
        makeP("Phonk Gritty Bell",   "Trap",      M::Cowbell,       -2.0f,  290.0f, 88.0f, 68.0f, 52.0f, -1.0f, 1, 1, 20.0f),
        makeP("Afro Hollow Clave",   "Afrobeats", M::WoodblockClave, 0.0f,  110.0f, 84.0f, 62.0f,  6.0f, -1.0f, 0, 0, 18.0f),
        makeP("Amapiano Woodblock",  "Amapiano",  M::WoodblockClave, 4.0f,   95.0f, 90.0f, 72.0f, 10.0f, -1.0f, 1, 0, 22.0f)
    };
    return presets;
}

const std::vector<DrumKitPreset>& getDrumRackKitPresets() {
    static const std::vector<DrumKitPreset> kits = []() {
        const auto& p = getDrumSynthPresets();
        // Indices by family: Kick 0..7, Snare 8..15, Clap 16..23, CH 24..31, OH 32..39, Rim 40..47, Shaker 48..55, Tom 56..63
        auto build8 = [&](const char* name, const char* style,
                          int k, int s, int c, int ch, int oh, int r, int sh, int t) -> DrumKitPreset {
            DrumKitPreset kit;
            kit.name = name;
            kit.style = style;
            kit.pads = {
                makePad("Kick",        36, 0, "#E09F3E", p[static_cast<size_t>(k)]),
                makePad("Snare",       37, 0, "#4FB3B8", p[static_cast<size_t>(s)]),
                makePad("Clap",        38, 0, "#4FB3B8", p[static_cast<size_t>(c)]),
                makePad("Closed Hat",  39, 1, "#7F91A3", p[static_cast<size_t>(ch)]),
                makePad("Open Hat",    40, 1, "#7F91A3", p[static_cast<size_t>(oh)]),
                makePad("Rim / Perc",  41, 0, "#E09F3E", p[static_cast<size_t>(r)]),
                makePad("Shaker",      42, 0, "#4FB3B8", p[static_cast<size_t>(sh)]),
                makePad("Tom / Conga", 43, 0, "#E09F3E", p[static_cast<size_t>(t)])
            };
            return kit;
        };

        return std::vector<DrumKitPreset>{
            build8("Trap Dark Kit",         "Trap",      0,  8, 16, 24, 32, 44, 51, 61),
            build8("Afrobeats Groove Kit",  "Afrobeats", 2, 12, 20, 27, 35, 40, 48, 56),
            build8("Amapiano Bounce Kit",   "Amapiano",  3, 14, 21, 28, 36, 41, 49, 57),
            build8("R&B Silk Kit",          "R&B",       4, 11, 19, 29, 37, 43, 50, 60),
            build8("Lo-Fi Dusty Kit",       "Lo-Fi",     5, 13, 22, 30, 38, 45, 52, 62),
            build8("Classic 808 Kit",       "808/909",   1,  9, 17, 25, 33, 42, 53, 58),
            build8("Classic 909 Kit",       "808/909",   6, 10, 18, 26, 34, 47, 55, 59),
            build8("Minimal Club Perc Kit", "808/909",   7, 15, 23, 31, 39, 46, 54, 63)
        };
    }();
    return kits;
}

} // namespace angeldaw
