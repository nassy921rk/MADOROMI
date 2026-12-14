#pragma once
// One list for every setting: the engine, the DAW parameters, saving and the screen all follow it.
//  X(id, name, default, word1, word2, word3, word4, word5)
#define MADOROMI_PARAMS(X) \
    X(sleep,  "Sleepiness", 0.55f, "reluctantly", "slowly", "gently", "soon", "at once") \
    X(depth,  "Depth",      0.70f, "not at all", "a little way", "halfway", "deep", "all the way") \
    X(recall, "Recall",     0.45f, "never", "rarely", "sometimes", "often", "over and over") \
    X(wrong,  "Wrong",      0.25f, "hardly", "a little", "somewhat", "quite", "completely") \
    X(wobble, "Wobble",     0.35f, "hardly", "a little", "lazily", "unsteadily", "badly") \
    X(hiss,   "Hiss",       0.08f, "never", "faintly", "softly", "loudly", "like rain") \
    X(muffle, "Muffle",     0.35f, "clear", "soft", "distant", "far away", "underwater") \
    X(volume, "Volume",     0.70f, "in a whisper", "quietly", "softly", "out loud", "very loud")

namespace madoromi
{
enum ParamIndex
{
#define X(id, ...) p_##id,
    MADOROMI_PARAMS(X)
#undef X
    numParams
};

struct ParamInfo { const char* id; const char* name; float def; const char* words[5]; };

inline const ParamInfo paramInfo[numParams] = {
#define X(id, name, def, a, b, c, d, e) { #id, name, def, { a, b, c, d, e } },
    MADOROMI_PARAMS(X)
#undef X
};

// 0 is kept for the first word only, so "never" really means never.
inline int wordIndex(float v) { return v <= 0.001f ? 0 : 1 + (v >= 1.0f ? 3 : (int) (v * 4.0f)); }
}
