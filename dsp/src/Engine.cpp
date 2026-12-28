// LNcleaner - AGPL-3.0-only
#include "lncleaner/Engine.h"
#include <algorithm>
#include <cmath>

namespace lncleaner {
namespace {
constexpr float kSilenceDb = -110.0f;      // en dessous : silence numerique (clip coupe), pas du bruit
constexpr float kFirstFloorMaxDb = -42.0f; // au demarrage, un son plus fort que ca est suppose etre la voix
constexpr float kRiseDbPerSecond = 0.1f;    // hors vraie pause : des syllabes serrees ne laissent jamais retomber le son jusqu'au bruit
constexpr float kMaxDepthDb = 26.0f;       // au dela, le contraste entre voix et pauses s'entend
constexpr int kNoisyWindows = 3;           // 0,75 s de son stable et sans hauteur : c'est du bruit
// Le minimum observe est toujours sous le niveau moyen, davantage dans le grave ou les bandes sont etroites.
constexpr std::array<double, kBands> kDecay { 0.020, 0.020, 0.020, 0.020, 0.008, 0.008, 0.008, 0.008, 0.008, 0.008, 0.004, 0.004, 0.004, 0.004, 0.004, 0.004 };
constexpr std::array<double, kBands> kClose { 0.05, 0.05, 0.05, 0.05, 0.022, 0.022, 0.022, 0.022, 0.022, 0.022, 0.010, 0.010, 0.010, 0.010, 0.010, 0.010 };
constexpr int kSteepFrom = 8;   // a partir de 1,8 kHz
// Pointes du bruit pur au-dessus de sa moyenne, en dB, mesurees sur un souffle stable : le seuil de chaque bande part de la.
constexpr BandArray kFluctuation { 7, 6, 6, 5.5f, 5, 5, 3.5f, 3.5f, 3.5f, 3, 2.5f, 2, 2, 1.5f, 1.5f, 1 };
constexpr BandArray kMinimumBias { 6, 6, 5.5f, 5, 4.5f, 4, 4, 3.5f, 3, 3, 2.5f, 2.5f, 2, 2, 2, 2 };

float toDb (double power) { return (float) (10.0 * std::log10 (power + 1e-15)); }
float coef (double seconds, double tick) { return (float) (1.0 - std::exp (-tick / seconds)); }
float smooth01 (float x) { x = std::clamp (x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
}

void Svf::prepare (double sampleRate, double hz)
{
    // Au-dela de la moitie de la frequence d'echantillonnage, le filtre serait instable. Sans effet des 44,1 kHz.
    g = std::tan (3.14159265358979323846 * std::min (hz / sampleRate, 0.45));
    h = 1.0 / (1.0 + g * (g + k));
    reset();
}

//==============================================================================
void Detector::prepare (double sampleRate)
{
    fs = sampleRate;
    step = std::max (1, (int) std::lround (fs / 3000.0));   // decision toutes les 0,33 ms
    for (int c = 0; c < kMaxChannels; ++c)
        for (int i = 0; i < kBands - 1; ++i)
        {
            split[(size_t) c][(size_t) i].prepare (fs, kEdges[(size_t) i]);
            split2[(size_t) c][(size_t) i].prepare (fs, kEdges[(size_t) i]);
            steep[(size_t) c][(size_t) i].prepare (fs, kEdges[(size_t) i]);
        }
    const double t = step / fs;
    tickSeconds = (float) t;
    fastUp = coef (0.0015, t); slowCoef = coef (0.08, t);
    openCoef = coef (0.0015, t); voiceCoef = coef (0.05, t);
    for (size_t b = 0; b < kBands; ++b)
    {
        // Une bande etroite fluctue plus : elle est mesuree plus longtemps. Les aigus suivent presque aussitot,
        // pour que le souffle retombe des la fin d'un « s ».
        fastDown[b] = coef (kDecay[b], t);
        closeCoef[b] = coef (kClose[b], t);
    }
    windowTicks = (int) (0.25 / t); settleTicks = (int) (0.15 / t); holdTicks = (int) (0.006 / t);
    if (! learned) forgetNoise();
    reset();
}

void Detector::forgetNoise()
{
    learned = false; filled = writeAt = 0;
    floorDb.fill (kSilenceDb); speechDb.fill (kSilenceDb);
}

void Detector::reset()
{
    for (auto& c : split)  for (auto& f : c) f.reset();
    for (auto& c : split2) for (auto& f : c) f.reset();
    for (auto& c : steep) for (auto& f : c) f.reset();
    accumulated.fill (0); accumulatedTotal = 0; counter = 0;
    fast.fill (0); slow.fill (0); gainDb.fill (0); root.fill (1); windowMin.fill (200);
    ticksInWindow = 0; settle = settleTicks; held.fill (0); windowClean = true; silent = true; voice = 0;
    pitchBuffer.fill (0); pitchAt = pitchCount = pitchedFrames = noisyWindows = 0; pitchSum = 0; pitched = false; loudest.fill (-200); quietest.fill (200);
}

void Detector::setAmount (float a) { amount = std::isfinite (a) ? std::clamp (a, 0.0f, 1.0f) : 0.0f; }

bool Detector::tick (const float* const* in, int channels, int index)
{
    channels = std::min (channels, kMaxChannels);
    for (int c = 0; c < channels; ++c)
    {
        const float s = in[c][index];
        double rest = std::isfinite (s) ? s : 0.0;
        accumulatedTotal += rest * rest;
        // Chaque frontiere retire le grave et passe le reste a la suivante.
        for (int i = 0; i < kBands - 1; ++i)
        {
            double lp, bp, hp, lp2, bp2, hp2;
            split[(size_t) c][(size_t) i].tick (rest, lp, bp, hp);
            split2[(size_t) c][(size_t) i].tick (lp, lp2, bp2, hp2);
            accumulated[(size_t) i] += lp2 * lp2;
            if (i >= 1 && i <= 7) pitchSum += lp2;
            // Dans les aigus, 24 dB/octave aussi vers le bas : sinon les medium de la voix y fuient,
            // ouvrent ces bandes sans raison, et le souffle passe avec elle.
            if (i >= kSteepFrom) { double lp3, bp3; steep[(size_t) c][(size_t) i].tick (hp, lp3, bp3, hp); }
            rest = hp;
        }
        accumulated[kBands - 1] += rest * rest;
    }
    if (++counter < step) return false;
    const double n = (double) step * std::max (1, channels);
    for (auto& a : accumulated) a /= n;
    accumulatedTotal /= n;
    update();
    accumulated.fill (0); accumulatedTotal = 0; counter = 0;
    return true;
}

void Detector::update()
{
    const bool nowSilent = toDb (accumulatedTotal) < kSilenceDb;
    if (nowSilent) { windowClean = false; settle = settleTicks; }
    else if (silent) slow = {};
    silent = nowSilent;

    BandArray snr;
    for (size_t b = 0; b < kBands; ++b)
    {
        const auto p = (float) accumulated[b];
        fast[b] += (p > fast[b] ? fastUp : fastDown[b]) * (p - fast[b]) ;
        slow[b] += slowCoef * (p - slow[b]);
        if (fast[b] < 1e-20f) fast[b] = 0;
        if (slow[b] < 1e-20f) slow[b] = 0;
        excess[b] = snr[b] = toDb (fast[b]) - floorDb[b];
    }

    pitchBuffer[(size_t) pitchAt] = (float) (pitchSum / step); pitchSum = 0;
    pitchAt = (pitchAt + 1) % kPitchLength;
    if (++pitchCount >= kPitchHop) findPitch();

    if (settle > 0) --settle;
    else
    {
        // Par zones, et non sur le total : une voix faible fait a peine bouger le volume d'ensemble,
        // et serait alors apprise comme du bruit.
        std::array<double, kZones> zone {};
        for (size_t b = 0; b < kBands; ++b)
        {
            windowMin[b] = std::min (windowMin[b], toDb (slow[b]));
            if (b >= 2) zone[b < 5 ? 0 : b < 9 ? 1 : 2] += slow[b];
        }
        for (size_t z = 0; z < kZones; ++z)
        { loudest[z] = std::max (loudest[z], toDb (zone[z])); quietest[z] = std::min (quietest[z], toDb (zone[z])); }
    }
    for (size_t b = 0; b < kBands; ++b)
        speechDb[b] = std::max (speechDb[b] - tickSeconds, pitched && ! nowSilent ? toDb (slow[b]) : kSilenceDb);
    // La toute premiere fenetre est courte, pour agir des le debut du morceau.
    if (++ticksInWindow >= (learned ? windowTicks : settleTicks + windowTicks / 4)) commitWindow();

    // Le curseur agit fort des le premier tiers, puis regle surtout la severite du tri.
    const float range = kMaxDepthDb * std::pow (amount, 0.6f);
    const float wanted = 5.0f + 9.0f * amount;
    // Une voix proche du bruit (prise faible, piece bruyante) laisse peu de place au seuil : il ne monte jamais
    // au-dela d'une fraction de l'ecart reel entre les deux, sinon c'est la voix elle-meme qui serait coupee.
    BandArray severity;
    for (size_t b = 0; b < kBands; ++b) severity[b] = std::min (wanted, std::max (0.0f, 0.45f * (speechDb[b] - floorDb[b]) - 5.0f));

    // Un indice de voix quelque part (trois bandes au moins) abaisse un peu le seuil partout : c'est ce qui garde
    // les fins de mots et les consonnes. Il n'ouvre jamais une bande a lui seul, sinon tout le souffle remonterait.
    std::array<float, 3> top {};
    for (size_t b = 2; b < kBands; ++b)
    {
        float e = smooth01 ((snr[b] - kFluctuation[b] - severity[b]) / 10.0f);
        for (auto& t : top) if (e > t) std::swap (e, t);
    }
    const float presence = (top[0] + top[1] + top[2]) / 3;
    voice += (presence > voice ? openCoef : voiceCoef) * (presence - voice);

    for (size_t b = 0; b < kBands; ++b)
    {
        // Les voisines comptent un peu : une bande qui sursaute seule est du bruit.
        const float below = snr[b > 0 ? b - 1 : b], above = snr[b + 1 < kBands ? b + 1 : b];
        const float level = std::min (snr[b], 0.6f * snr[b] + 0.2f * (below + above) + 3.0f);
        // Pente douce, d'autant plus longue que la voix est loin du bruit dans cette bande.
        const float width = std::clamp (0.25f * (speechDb[b] - floorDb[b]), 8.0f, 16.0f);
        // Le seuil ne descend presque jamais sous les pointes du bruit : une bande sans voix reste fermee pendant qu'on chante.
        const float open = smooth01 ((level - kFluctuation[b] - std::max (-2.0f, severity[b] - 4.0f * voice)) / width);
        const float target = -range * (1 - open);
        if (target >= gainDb[b]) { gainDb[b] += openCoef * (target - gainDb[b]); held[b] = holdTicks; }
        else if (held[b] > 0) --held[b];
        else gainDb[b] += closeCoef[b] * (target - gainDb[b]);
        if (amount == 0 && gainDb[b] > -0.001f) gainDb[b] = 0;
        root[b] = gainDb[b] == 0 ? 1.0f : std::pow (10.0f, gainDb[b] / 40.0f);
    }
}

void Detector::commitWindow()
{
    ticksInWindow = 0;
    // Une fenetre qui touche un silence numerique contient un fondu : elle ne dit rien du bruit.
    if (windowClean && windowMin[0] < 199)
    {
        history[(size_t) writeAt] = windowMin;
        writeAt = (writeAt + 1) % kWindows;
        filled = std::min (filled + 1, kWindows);
        bool steady = pitchedFrames <= 1;
        for (size_t z = 0; z < kZones; ++z) steady = steady && loudest[z] - quietest[z] < (z == 0 ? 6.0f : 4.0f);
        noisyWindows = steady ? noisyWindows + 1 : 0;
        const bool isNoise = noisyWindows >= kNoisyWindows;
        const float maxRise = kRiseDbPerSecond * windowTicks * tickSeconds;
        for (size_t b = 0; b < kBands; ++b)
        {
            float m = 200;
            // Bruit reconnu : seules les fenetres recentes comptent, sinon les 6 dernieres secondes.
            const int count = isNoise ? std::min (filled, kNoisyWindows) : filled;
            for (int i = 0; i < count; ++i) m = std::min (m, history[(size_t) ((writeAt - 1 - i + kWindows) % kWindows)][b]);
            m = std::max (m + kMinimumBias[b], kSilenceDb);
            if (! learned) floorDb[b] = std::min (m, kFirstFloorMaxDb);
            else floorDb[b] = isNoise ? m : std::min (m, floorDb[b] + maxRise);
        }
        learned = true;
    }
    else noisyWindows = 0;
    windowClean = true; pitchedFrames = 0; loudest.fill (-200); quietest.fill (200);
    windowMin.fill (200);
}

void Detector::findPitch()
{
    pitchCount = 0;
    std::array<float, kPitchLength> x;
    for (int i = 0; i < kPitchLength; ++i) x[(size_t) i] = pitchBuffer[(size_t) ((pitchAt + i) % kPitchLength)];
    constexpr int maxLag = 43, length = kPitchLength - maxLag;   // de 70 a 1000 Hz environ
    float best = 0; bool crossed = false;
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        double ab = 0, aa = 1e-18, bb = 1e-18;
        for (int i = 0; i < length; ++i)
        {
            const float a = x[(size_t) i], b = x[(size_t) (i + lag)];
            ab += a * b; aa += a * a; bb += b * b;
        }
        const auto c = (float) (ab / std::sqrt (aa * bb));
        if (c < 0) crossed = true;             // avant ce point, tout signal grave se ressemble
        else if (crossed) best = std::max (best, c);
    }
    pitched = best > 0.7f;
    if (pitched) ++pitchedFrames;
}

//==============================================================================
void ShelfBank::prepare (double sampleRate)
{
    for (auto& c : shelf)
        for (int i = 0; i < kBands - 1; ++i) c[(size_t) i].prepare (sampleRate, kEdges[(size_t) i]);
    reset();
}

void ShelfBank::reset()
{
    for (auto& c : shelf) for (auto& f : c) f.reset();
    now.fill (1); delta.fill (0); remaining = 0;
}

void ShelfBank::setTarget (const BandArray& roots, int samples)
{
    remaining = std::max (1, samples);
    for (size_t b = 0; b < kBands; ++b) delta[b] = (roots[b] - now[b]) / remaining;
}

void ShelfBank::process (float* const* io, int channels, int index)
{
    if (remaining > 0) { --remaining; for (size_t b = 0; b < kBands; ++b) now[b] += delta[b]; }
    channels = std::min (channels, kMaxChannels);
    for (int c = 0; c < channels; ++c)
    {
        const float s = io[c][index];
        const double in = std::isfinite (s) ? s : 0.0;
        double x = in;
        for (size_t i = 0; i < kBands - 1; ++i)
        {
            double lp, bp, hp;
            shelf[(size_t) c][i].tick (x, lp, bp, hp);
            // r = racine du rapport de gain grave/aigu : etagere (s2 + r.k.s + r2) / (s2 + k.s + 1).
            const double r = now[i] / now[i + 1];
            x += (r - 1) * Svf::k * bp + (r * r - 1) * lp;
        }
        io[c][index] = (float) (x * now[kBands - 1] * now[kBands - 1]);
    }
}

//==============================================================================
void Engine::prepare (double sampleRate)
{
    detector.prepare (sampleRate); bank.prepare (sampleRate);
    meterCoef = 1.0 - std::exp (-1.0 / (0.05 * sampleRate));
    reset();
}

void Engine::reset() { detector.reset(); bank.reset(); inPower = outPower = 0; reduction = 0; }

void Engine::process (float* const* io, int channels, int samples)
{
    if (channels < 1) return;
    for (int i = 0; i < samples; ++i)
    {
        if (detector.tick (io, channels, i)) bank.setTarget (detector.roots(), detector.interval());
        double before = 0, after = 0;
        for (int c = 0; c < std::min (channels, kMaxChannels); ++c) { const double v = std::isfinite (io[c][i]) ? io[c][i] : 0.0; before += v * v; }
        bank.process (io, channels, i);
        for (int c = 0; c < std::min (channels, kMaxChannels); ++c) after += (double) io[c][i] * io[c][i];
        inPower += meterCoef * (before - inPower) + 1e-30;
        outPower += meterCoef * (after - outPower) + 1e-30;
    }
    reduction = inPower < 1e-11 ? 0.0f : std::min (0.0f, (float) (10 * std::log10 ((outPower + 1e-15) / (inPower + 1e-15))));
}

} // namespace lncleaner
