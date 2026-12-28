// LNcleaner - AGPL-3.0-only
// Suppression du bruit entre et autour des mots, sans aucune latence.
//
// Detector ecoute l'entree et decide d'un gain par bande ; ShelfBank applique ces gains.
// Les deux sont separes pour que le banc d'essai puisse appliquer les memes gains
// a la voix seule et au bruit seul, et mesurer exactement ce que chacun perd.
#pragma once
#include <array>
#include <cstddef>

namespace lncleaner {

constexpr int kBands = 16;
constexpr int kMaxChannels = 2;
/** Frontieres entre les bandes, en Hz : environ une demi-octave par bande. */
constexpr std::array<double, kBands - 1> kEdges { 100, 150, 220, 320, 450, 640, 900, 1250, 1800, 2500, 3500, 5000, 7000, 10000, 14000 };

using BandArray = std::array<float, kBands>;

/** Filtre d'etat a frequence fixe. L'entree vaut toujours exactement hp + k*bp + lp. */
struct Svf
{
    void prepare (double sampleRate, double hz);
    void reset() { s1 = s2 = 0; }
    void tick (double x, double& lp, double& bp, double& hp)
    {
        hp = (x - (k + g) * s1 - s2) * h;
        const double v1 = g * hp; bp = v1 + s1; s1 = bp + v1;
        const double v2 = g * bp; lp = v2 + s2; s2 = lp + v2;
    }
    static constexpr double k = 1.4142135623730951;
    double g = 0, h = 1, s1 = 0, s2 = 0;
};

class Detector
{
public:
    void prepare (double sampleRate);
    /** Vide les filtres mais garde le bruit deja appris : relancer la lecture ne fait pas tout reapprendre. */
    void reset();
    void forgetNoise();
    /** 0 = aucun effet, 1 = maximum. */
    void setAmount (float a);

    /** Un echantillon par canal. Renvoie vrai quand de nouveaux gains sont disponibles. */
    bool tick (const float* const* in, int channels, int index);
    int interval() const { return step; }
    /** Gains voulus, en racine de gain lineaire (voir ShelfBank). */
    const BandArray& roots() const { return root; }

    float noiseDb (int band) const { return floorDb[(size_t) band]; }
    /** Niveau instantane au-dessus du bruit appris, en dB. */
    float excessDb (int band) const { return excess[(size_t) band]; }
    float presence() const { return voice; }

private:
    void update();
    void commitWindow();
    void findPitch();

    double fs = 48000;
    int step = 16, counter = 0;
    float amount = 0;

    std::array<std::array<Svf, kBands - 1>, kMaxChannels> split;
    std::array<std::array<Svf, kBands - 1>, kMaxChannels> steep;
    std::array<std::array<Svf, kBands - 1>, kMaxChannels> split2;
    std::array<double, kBands> accumulated {};
    double accumulatedTotal = 0;

    BandArray fast {}, slow {}, floorDb {}, gainDb {}, root {}, windowMin {};
    static constexpr int kWindows = 24;   // 6 s
    std::array<BandArray, kWindows> history {};
    BandArray closeCoef {}, excess {};
    std::array<int, kBands> held {};
    int filled = 0, writeAt = 0, windowTicks = 0, ticksInWindow = 0, settle = 0, settleTicks = 0, holdTicks = 0;
    bool windowClean = true, silent = true, learned = false;
    float voice = 0;

    // Presence d'une hauteur entre 125 et 1000 Hz : un souffle n'en a pas, une note tenue en a une.
    static constexpr int kPitchLength = 192, kPitchHop = 64;
    std::array<float, kPitchLength> pitchBuffer {};
    int pitchAt = 0, pitchCount = 0, pitchedFrames = 0, noisyWindows = 0;
    double pitchSum = 0;
    bool pitched = false;
    static constexpr int kZones = 3;
    std::array<float, kZones> loudest {}, quietest {};   // extremes de la fenetre, par zone de frequences
    BandArray speechDb {};   // niveau habituel de la voix, par bande
    BandArray fastDown {};
    float fastUp = 0, slowCoef = 0, openCoef = 0, voiceCoef = 0, tickSeconds = 0;
};

/** Suite d'etageres a poles fixes. Exactement transparente quand tous les gains valent 1. */
class ShelfBank
{
public:
    void prepare (double sampleRate);
    void reset();
    /** Nouvelle cible, atteinte en `samples` echantillons. */
    void setTarget (const BandArray& roots, int samples);
    void process (float* const* io, int channels, int index);

private:
    std::array<std::array<Svf, kBands - 1>, kMaxChannels> shelf;
    std::array<double, kBands> now {}, delta {};
    int remaining = 0;
};

class Engine
{
public:
    void prepare (double sampleRate);
    void reset();
    void setAmount (float a) { detector.setAmount (a); }
    static constexpr int latencySamples() { return 0; }
    /** Traitement sur place, 1 ou 2 canaux, toute taille de bloc. */
    void process (float* const* io, int channels, int samples);
    /** Niveau retire sur le dernier bloc, en dB (0 ou moins). Pour l'indicateur. */
    float reductionDb() const { return reduction; }
    const Detector& analysis() const { return detector; }

private:
    Detector detector;
    ShelfBank bank;
    double inPower = 0, outPower = 0, meterCoef = 0;
    float reduction = 0;
};

} // namespace lncleaner
