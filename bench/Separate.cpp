// LNcleaner - AGPL-3.0-only
// lncleaner-separate voix.wav bruit.wav quantite sortie-voix.wav sortie-bruit.wav
// Le detecteur ecoute le melange ; ses gains sont appliques a la voix et au bruit separement.
// La chaine etant lineaire une fois les gains fixes, voix + bruit = sortie exacte du plugin.
#include "../tools/WavFile.h"
#include "lncleaner/Engine.h"
#include <cstdio>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc < 6) return 2;
    try
    {
        auto v = wav::read (argv[1]), n = wav::read (argv[2]);
        v.channels.resize (1); n.channels.resize (1);
        const size_t len = std::min (v.length(), n.length());
        v.channels[0].resize (len); n.channels[0].resize (len);
        std::vector<float> mix (len);
        for (size_t i = 0; i < len; ++i) mix[i] = v.channels[0][i] + n.channels[0][i];
        lncleaner::Detector d; lncleaner::ShelfBank bv, bn;
        d.prepare (v.sampleRate); bv.prepare (v.sampleRate); bn.prepare (v.sampleRate);
        d.setAmount ((float) std::atof (argv[3]) / 100);
        const float* in[] = { mix.data() }; float* pv[] = { v.channels[0].data() }; float* pn[] = { n.channels[0].data() };
        for (size_t i = 0; i < len; ++i)
        {
            if (d.tick (in, 1, (int) i)) { bv.setTarget (d.roots(), d.interval()); bn.setTarget (d.roots(), d.interval()); }
            bv.process (pv, 1, (int) i); bn.process (pn, 1, (int) i);
        }
        wav::write (argv[4], v); wav::write (argv[5], n);
    }
    catch (const std::exception& e) { std::fprintf (stderr, "error: %s\n", e.what()); return 1; }
    return 0;
}
