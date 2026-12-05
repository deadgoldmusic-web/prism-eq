// Prism EQ — Dead Gold Plugins
// Instrument frequency guide: common mixing regions per source, shown as labelled zones on the display.
// Ranges are general mixing rules of thumb, starting points rather than rules.
#pragma once

#include <vector>

namespace dg::ui
{

struct GuideZone { float lo, hi; const char* name; };
struct GuideInstrument { const char* name; std::vector<GuideZone> zones; };

inline const std::vector<GuideInstrument>& instrumentGuide()
{
    static const std::vector<GuideInstrument> g = {
        { "Mix Regions",     { { 20, 60, "Sub bass" }, { 60, 250, "Bass / kick punch" }, { 250, 500, "Muddy area" },
                               { 1000, 5000, "Vocal clarity" }, { 5000, 10000, "Presence" }, { 10000, 20000, "Air / shine" } } },
        { "Vocals",          { { 20, 100, "Rumble" }, { 100, 160, "Fullness" }, { 180, 260, "Boom" }, { 400, 800, "Boxy" },
                               { 800, 1500, "Clarity / nasal" }, { 3000, 5000, "Presence" }, { 5000, 8000, "Sibilance" },
                               { 8000, 12000, "Sparkle" }, { 12000, 20000, "Air" } } },
        { "Electric Guitar", { { 20, 90, "Mud" }, { 150, 220, "Thickness" }, { 1500, 2500, "Presence" }, { 3000, 8000, "Brilliance" } } },
        { "Acoustic Guitar", { { 70, 100, "Fullness" }, { 120, 200, "Body" }, { 240, 400, "Thickness" }, { 2000, 5000, "Definition / harsh" },
                               { 6000, 9000, "Sparkle" } } },
        { "Bass",            { { 40, 80, "Bottom" }, { 80, 200, "Fundamentals" }, { 200, 600, "Overtones" }, { 300, 500, "Woody" },
                               { 800, 1600, "Bite" }, { 2000, 5000, "String noise" } } },
        { "Piano / Keys",    { { 100, 200, "Boom" }, { 800, 1000, "Bark" }, { 3000, 8000, "Presence" } } },
        { "Kick",            { { 45, 60, "Bottom" }, { 60, 100, "Thump" }, { 100, 200, "Body" }, { 400, 2000, "Hollow" },
                               { 3000, 5000, "Beater" } } },
        { "Snare",           { { 180, 400, "Body" }, { 400, 800, "Ring" }, { 900, 4000, "Attack" }, { 4500, 6000, "Crisp" },
                               { 8000, 12000, "Snap" } } },
        { "Toms",            { { 240, 500, "Body" }, { 3000, 7000, "Attack" } } },
        { "Cymbals",         { { 200, 300, "Clang" }, { 6000, 10000, "Sizzle" } } },
        { "Sax",             { { 300, 400, "Honk" }, { 1000, 2000, "Squawk" }, { 5000, 7000, "Reed noise" } } },
        { "Brass",           { { 100, 200, "Mud" }, { 4000, 10000, "Brightness" } } },
        { "Strings",         { { 200, 280, "Fullness" }, { 7000, 10000, "Scratch" } } },
        { "Organ",           { { 70, 90, "Fullness" }, { 200, 280, "Body" }, { 2000, 5000, "Presence" } } },
        { "Metal Rhythm Guitar", { { 20, 110, "HPF zone" }, { 200, 500, "Low-mid mud" }, { 2000, 5000, "Bite" },
                                   { 6000, 10000, "Fizz (notch)" }, { 11000, 20000, "LPF zone" } } },
        { "Metal Kick",      { { 50, 80, "Sub / thump" }, { 200, 500, "Box" }, { 2000, 5000, "Click / knock" }, { 8000, 16000, "Snap" } } },
        { "Metal Snare",     { { 150, 250, "Body" }, { 400, 800, "Gonk / ring" }, { 3000, 6000, "Crack" }, { 10000, 18000, "Wires" } } },
        { "Overheads",       { { 20, 450, "HPF zone" }, { 500, 1000, "Clank" }, { 2000, 5000, "Harsh" }, { 12000, 20000, "Sheen" } } },
        { "808 / Sub",       { { 20, 60, "Sub" }, { 60, 120, "Weight" }, { 200, 500, "Mud" }, { 1000, 3000, "Distortion / audibility" } } },
        { "Rap Vocal",       { { 20, 85, "Rumble" }, { 85, 155, "Richness" }, { 250, 500, "Mud" }, { 1000, 3000, "Clarity" },
                               { 4000, 9000, "Presence / sibilance" }, { 10000, 20000, "Air" } } },
        { "Percussion",      { { 180, 220, "Ring" }, { 4000, 6000, "Slap" } } },
    };
    return g;
}

} // namespace dg::ui
