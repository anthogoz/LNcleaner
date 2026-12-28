// LNcleaner - AGPL-3.0-only
// Suites independantes : lncleaner-tests <suite>. Signaux synthetiques, reserves aux tests automatiques.
#include "lncleaner/Engine.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <random>
#include <string>
#include <utility>
#include <vector>

static std::atomic<long> allocations { 0 };
void* operator new (std::size_t n) { ++allocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

using lncleaner::Engine;
using Signal = std::vector<float>;
static int failures = 0;
static void check (bool ok, const std::string& what, double value, const char* rule)
{
    std::printf ("  [%s] %-52s %12.4f   (%s)\n", ok ? "ok" : "ECHEC", what.c_str(), value, rule);
    if (! ok) ++failures;
}

namespace {
const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };

Signal hiss (double fs, double seconds, double db, unsigned seed = 1)
{
    std::mt19937 r (seed); std::normal_distribution<float> d (0, (float) std::pow (10, db / 20));
    Signal x ((size_t) (fs * seconds)); for (auto& v : x) v = d (r);
    return x;
}
/** Son harmonique avec attaque et fin progressives, ajoute entre t0 et t1. */
void addTone (Signal& x, double fs, double t0, double t1, double db)
{
    for (auto i = (size_t) (t0 * fs); i < std::min (x.size(), (size_t) (t1 * fs)); ++i)
    {
        const double t = i / fs, e = std::min ({ 1.0, (t - t0) / 0.01, (t1 - t) / 0.05 });
        double s = 0; for (int h = 1; h <= 20; ++h) s += std::sin (2 * 3.14159265358979 * 220 * h * t) / h;
        x[i] += (float) (e * std::pow (10, db / 20) * s);
    }
}
Signal render (Signal x, double fs, float amount, int block = 256)
{
    Engine e; e.setAmount (amount); e.prepare (fs);
    for (size_t i = 0; i < x.size(); i += (size_t) block)
    { float* io[] = { x.data() + i }; e.process (io, 1, (int) std::min ((size_t) block, x.size() - i)); }
    return x;
}
double db (const Signal& x, double fs, double t0, double t1)
{
    double s = 0; const auto a = (size_t) (t0 * fs), b = (size_t) (t1 * fs);
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return 10 * std::log10 (s / (double) (b - a) + 1e-20);
}
std::string at (const char* s, double fs) { return std::string (s) + " @ " + std::to_string ((int) fs); }

void transparent()
{
    for (double fs : rates)
    {
        auto x = hiss (fs, 3, -50); addTone (x, fs, 1, 2, -20);
        const auto y = render (x, fs, 0);
        double worst = 0; for (size_t i = 0; i < x.size(); ++i) worst = std::max (worst, (double) std::abs (x[i] - y[i]));
        check (worst == 0, at ("a 0, ecart maximal", fs), worst, "= 0, au bit pres");
    }
}
void blocks()
{
    auto x = hiss (48000, 4, -50); addTone (x, 48000, 1, 2, -20);
    const auto ref = render (x, 48000, 0.6f, 256);
    for (int n : { 1, 7, 64, 480, 1024, 8192 })
        check (render (x, 48000, 0.6f, n) == ref, "bloc de " + std::to_string (n), n, "sortie identique");
}
void realtime()
{
    Engine e; e.prepare (48000);
    auto x = hiss (48000, 2, -50);
    const long before = allocations;
    e.setAmount (0.7f);
    for (size_t i = 0; i + 64 <= x.size(); i += 64) { float* io[] = { x.data() + i }; e.process (io, 1, 64); }
    e.reset();
    const long made = allocations - before;   // lu avant check(), dont les textes allouent
    check (made == 0, "allocations pendant le traitement", (double) made, "= 0");
}
void noise()
{
    for (double fs : rates)
    {
        auto x = hiss (fs, 9, -55); addTone (x, fs, 4, 6, -22);
        const auto half = render (x, fs, 0.5f), full = render (x, fs, 1);
        check (std::abs (db (half, fs, 1, 3.9) - db (x, fs, 1, 3.9) + 17) < 1.5, at ("bruit seul a 50, dB", fs), db (half, fs, 1, 3.9) - db (x, fs, 1, 3.9), "-17 +- 1,5");
        check (std::abs (db (full, fs, 1, 3.9) - db (x, fs, 1, 3.9) + 26) < 1.5, at ("bruit seul a 100, dB", fs), db (full, fs, 1, 3.9) - db (x, fs, 1, 3.9), "-26 +- 1,5");
        const double kept = db (half, fs, 4.05, 5.9) - db (x, fs, 4.05, 5.9);
        check (std::abs (kept) < 0.3, at ("son utile a 50, dB", fs), kept, "< 0,3 dB");
        const double onset = db (half, fs, 4.0, 4.02) - db (x, fs, 4.0, 4.02);
        check (std::abs (onset) < 1, at ("attaque du son, 20 ms, dB", fs), onset, "< 1 dB");
        check (db (half, fs, 6.5, 8.9) - db (x, fs, 6.5, 8.9) < -15, at ("bruit apres le son, dB", fs), db (half, fs, 6.5, 8.9) - db (x, fs, 6.5, 8.9), "< -15");
    }
    // Le ventilateur demarre : 20 dB de bruit en plus, appris en moins de 2 s.
    auto j = hiss (48000, 8, -65); { const auto more = hiss (48000, 8, -45, 5); for (size_t i = 3 * 48000; i < j.size(); ++i) j[i] = more[i]; }
    const auto k = render (j, 48000, 0.5f);
    check (db (k, 48000, 5, 7.9) - db (j, 48000, 5, 7.9) < -13, "bruit qui monte de 20 dB, 2 s apres, dB", db (k, 48000, 5, 7.9) - db (j, 48000, 5, 7.9), "< -13");
    // Une note tenue tres longtemps ne doit pas etre prise pour du bruit.
    auto x = hiss (48000, 16, -60); addTone (x, 48000, 2, 14, -20);
    const auto y = render (x, 48000, 0.6f);
    check (db (y, 48000, 12, 13.8) - db (x, 48000, 12, 13.8) > -1, "note tenue 12 s, perte a la fin, dB", db (y, 48000, 12, 13.8) - db (x, 48000, 12, 13.8), "> -1");
}
/** Aigus seuls. */
Signal highs (Signal x, double fs, double hz = 8000)
{
    lncleaner::Svf f[2]; for (auto& s : f) s.prepare (fs, hz);
    for (auto& v : x) { double y = v, lp, bp, hp; for (auto& s : f) { s.tick (y, lp, bp, hp); y = hp; } v = (float) y; }
    return x;
}
void pumping()
{
    // Une voix faible, proche du bruit, par syllabes : elle ne doit pas etre coupee, meme avec le curseur haut.
    for (float amount : { 0.5f, 0.8f })
    {
        auto x = hiss (48000, 17, -32, 9);
        for (int i = 0; i < 29; ++i) addTone (x, 48000, 3 + 0.45 * i, 3.25 + 0.45 * i, -36);
        const auto y = render (x, 48000, amount);
        // Le bruit fait partie de la mesure : on ne regarde que le grave, ou se trouve la voix.
        Signal lx = x, ly = y;
        for (auto* s : { &lx, &ly }) { lncleaner::Svf f[2]; for (auto& g : f) g.prepare (48000, 700); for (auto& v : *s) { double q = v, lp, bp, hp; for (auto& g : f) { g.tick (q, lp, bp, hp); q = lp; } v = (float) q; } }
        double lost = 0;
        for (int i = 0; i < 29; ++i) { const double t = 3 + 0.45 * i; lost = std::min (lost, db (ly, 48000, t + 0.01, t + 0.2) - db (lx, 48000, t + 0.01, t + 0.2)); }
        check (lost > -3, amount < 0.6f ? "voix faible pres du bruit a 50, pire syllabe, dB" : "voix faible pres du bruit a 80, pire syllabe, dB", lost, "> -3");
    }
    // Une voix sans aigus, par syllabes : le souffle au-dessus d'elle doit rester bas, et ne pas remonter a chaque syllabe.
    for (double fs : rates)
    {
        auto x = hiss (fs, 8, -50 + 10 * std::log10 (fs / 48000), 4);
        for (int i = 0; i < 10; ++i) addTone (x, fs, 3 + 0.3 * i, 3.2 + 0.3 * i, -20);
        const auto y = render (x, fs, 0.4f), hx = highs (x, fs), hy = highs (y, fs);
        const auto tx = highs (x, fs, 14000), ty = highs (y, fs, 14000);   // loin de la voix : ici rien ne doit bouger
        double most = -100, top = -100, bottom = 100;
        for (int i = 0; i < 10; ++i) for (double t : { 0.05, 0.12, 0.22 })
        { const double a = 3 + 0.3 * i + t, g = db (hy, fs, a, a + 0.06) - db (hx, fs, a, a + 0.06); most = std::max (most, g);
          const double u = db (ty, fs, a, a + 0.06) - db (tx, fs, a, a + 0.06); top = std::max (top, u); bottom = std::min (bottom, u); }
        check (most < -7.5, at ("souffle aigu pendant la voix, au pire, dB", fs), most, "< -7,5");
        check (top - bottom < 3, at ("mouvement du souffle loin de la voix, dB", fs), top - bottom, "< 3");
        const double pause = db (y, fs, 6.5, 7.9) - db (x, fs, 6.5, 7.9);
        check (pause < -13.5, at ("vraie pause ensuite, dB", fs), pause, "< -13,5");

        // Des « s » : ils passent intacts, et le souffle aigu retombe aussitot apres chacun, au lieu de trainer.
        auto s = hiss (fs, 6, -50 + 10 * std::log10 (fs / 48000), 5);
        const auto burst = highs (hiss (fs, 6, -24 + 10 * std::log10 (fs / 48000), 6), fs);
        for (int i = 0; i < 6; ++i) for (size_t n = (size_t) ((3 + 0.4 * i) * fs); n < (size_t) ((3.12 + 0.4 * i) * fs); ++n) s[n] += burst[n];
        const auto z = render (s, fs, 0.4f), hs = highs (s, fs), hz = highs (z, fs);
        double lost = 0, after = -100;
        for (int i = 0; i < 6; ++i)
        {
            const double t = 3 + 0.4 * i;
            lost = std::min (lost, db (hz, fs, t + 0.01, t + 0.12) - db (hs, fs, t + 0.01, t + 0.12));
            after = std::max (after, db (hz, fs, t + 0.17, t + 0.22) - db (hs, fs, t + 0.17, t + 0.22));
        }
        check (lost > -1, at ("perte sur un s, au pire, dB", fs), lost, "> -1");
        check (after < -12, at ("souffle 50 ms apres un s, au pire, dB", fs), after, "< -12");
    }
}
void stereo()
{
    const double fs = 48000;
    auto l = hiss (fs, 4, -55, 1), r = hiss (fs, 4, -55, 2); addTone (l, fs, 2, 3, -20);
    const auto l0 = l, r0 = r;
    Engine e; e.setAmount (0.5f); e.prepare (fs);
    float* io[] = { l.data(), r.data() }; e.process (io, 2, (int) l.size());
    const double dl = db (l, fs, 1, 1.9) - db (l0, fs, 1, 1.9), dr = db (r, fs, 1, 1.9) - db (r0, fs, 1, 1.9);
    check (std::abs (dl - dr) < 0.3, "image stereo stable, ecart G/D en dB", dl - dr, "< 0,3");
}
void silence()
{
    const double fs = 48000;
    // Clip coupe : silence numerique, puis le bruit revient. Il doit etre connu aussitot.
    auto x = hiss (fs, 10, -55);
    std::fill (x.begin() + (int) (4 * fs), x.begin() + (int) (6 * fs), 0.0f);
    const auto y = render (x, fs, 0.5f);
    check (db (y, fs, 6.2, 7) - db (x, fs, 6.2, 7) < -15, "bruit au retour d'un clip coupe, dB", db (y, fs, 6.2, 7) - db (x, fs, 6.2, 7), "< -15");
    Signal z ((size_t) fs * 2); const auto q = render (z, fs, 1);
    check (*std::max_element (q.begin(), q.end()) == 0, "silence en entree", *std::max_element (q.begin(), q.end()), "= 0");
}
void robustness()
{
    // Les frequences tres basses ne servent pas en studio, mais le son doit y rester fini.
    for (double fs : { 1000.0, 8000.0, 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 768000.0 })
    {
        auto x = hiss (fs, 3, 0); for (size_t i = 0; i < x.size(); i += 5000) x[i] = 1000;
        x[100] = std::numeric_limits<float>::quiet_NaN(); x[200] = std::numeric_limits<float>::infinity();
        Engine e; e.prepare (fs); double peak = 0; bool finite = true; std::mt19937 r (3);
        for (size_t i = 0; i + 50 <= x.size(); i += 50)
        {
            e.setAmount ((float) (r() % 101) / 100); float* io[] = { x.data() + i }; e.process (io, 1, 50);
            for (size_t k = i; k < i + 50; ++k) { finite &= (bool) std::isfinite (x[k]); peak = std::max (peak, (double) std::abs (x[k])); }
        }
        check (finite && peak < 3000, at ("NaN, infini, curseur secoue : crete", fs), peak, "fini, < 3000");
    }
}
void cpu()
{
    for (double fs : { 48000.0, 192000.0 })
    {
        auto l = hiss (fs, 10, -50), r = l; addTone (l, fs, 2, 5, -20);
        Engine e; e.setAmount (0.5f); e.prepare (fs);
        const auto t = std::chrono::steady_clock::now();
        for (size_t i = 0; i + 64 <= l.size(); i += 64) { float* io[] = { l.data() + i, r.data() + i }; e.process (io, 2, 64); }
        const double pc = 10 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        check (pc < 8, at ("stereo, % d'un coeur", fs), pc, "< 8 %");
    }
}
}

int main (int argc, char** argv)
{
    const std::string s = argc > 1 ? argv[1] : "";
    const std::pair<const char*, void (*)()> all[] = { { "transparent", transparent }, { "blocks", blocks }, { "realtime", realtime }, { "noise", noise },
        { "pumping", pumping }, { "stereo", stereo }, { "silence", silence }, { "robustness", robustness }, { "cpu", cpu } };
    bool found = false;
    for (auto& [name, f] : all) if (s.empty() || s == name) { std::printf ("%s\n", name); f(); found = true; }
    if (! found) return 2;
    std::printf (failures ? "%d echec(s)\n" : "tout est bon\n", failures);
    return failures ? 1 : 0;
}
