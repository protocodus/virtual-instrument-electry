// The same downstroke at two internal rates, measured at the guitar jack.
// Keep the host at 48 kHz so the test includes the real output decimator.
// See Docs/validation/string-contact-2026-12-13.md for the corresponding
// 48 vs 192 kHz host-rate sweep and comparisons with recordings.
#include "DSP/StratPerformer.h"
#include "ProtocodusDSP/Spectral/Fft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

namespace
{
using Player = electry::StratPerformer;
using Circuit = electry::StratCircuit;
using Bands = std::array<double, 4>;
constexpr std::array<int, 6> opens {40, 45, 50, 55, 59, 64};

class Attack
{
public:
    Attack()
    {
        player->prepare(48000);
        protocodus::dsp::spectral::BuildHannWindow(window.data(), window.size());
    }

    bool render(Circuit::Guitar guitar, int factor, int string, int velocity, double pick, Bands& energy)
    {
        player->reset();
        auto controls = player->controls();
        controls.oversampling = factor;
        controls.pick = pick;
        controls.pickMetres = 0.109;
        controls.circuit.guitar = guitar;
        controls.circuit.position = Circuit::Position::bridge;
        player->setControls(controls);
        player->noteOn(0, Player::firstStrokeKey, 100);
        player->noteOff(0, Player::firstStrokeKey);
        player->noteOn(0, opens[string], velocity, string);
        std::array<float, 7200> x {};
        player->render(x.data(), static_cast<int>(x.size()));
        double peak = 0.0;
        for (float sample : x)
        {
            if (!std::isfinite(sample))
                return false;
            peak = std::max(peak, std::abs(static_cast<double>(sample)));
        }
        const auto onset = std::find_if(x.begin(), x.end(),
            [peak](float v) { return std::abs(v) > 0.08 * peak; });
        if (peak < 1e-5 || x.end() - onset < 3840)
            return false;

        // Sum power in 25 ms Hann frames with a 320-sample stride over
        // the first 80 ms. Both rates use exactly the same normalisation.
        std::array<double, 2048> frame {};
        std::array<double, 1025> re {}, im {};
        constexpr int edges[] {50, 800, 2500, 6000, 12000};
        energy.fill(0.0);
        for (int start = 0; start + 1200 <= 3840; start += 320)
        {
            for (int i = 0; i < 1200; ++i)
                frame[i] = onset[start + i] * window[i];
            fft.Forward(frame.data(), re.data(), im.data());
            for (int b = 0; b < 4; ++b)
            {
                const auto bin = [](int hz) { return (hz * 2048 + 47999) / 48000; };
                for (int i = bin(edges[b]); i < bin(edges[b + 1]); ++i)
                    energy[b] += re[i] * re[i] + im[i] * im[i];
            }
        }
        return std::all_of(energy.begin(), energy.end(), [](double v) { return v > 0.0 && std::isfinite(v); });
    }

private:
    std::unique_ptr<Player> player = std::make_unique<Player>();
    protocodus::dsp::spectral::RealFft<double, 2048> fft;
    std::array<double, 1200> window {};
};

bool sweep(Circuit::Guitar guitar)
{
    Attack normal, fast;
    const char* model = guitar == Circuit::Guitar::strat ? "S" : "T";
    Bands worst {};
    for (int string = 0; string < 6; ++string)
        for (int velocity : {70, 102, 127})
            for (double pick : {0.0, 0.5, 1.0})
            {
                Bands a {}, b {};
                if (!normal.render(guitar, 1, string, velocity, pick, a)
                    || !fast.render(guitar, 4, string, velocity, pick, b))
                {
                    std::printf("Invalid attack on %s string %d at velocity %d, pick %.1f\n",
                                model, string, velocity, pick);
                    return false;
                }
                for (size_t i = 0; i < worst.size(); ++i)
                    worst[i] = std::max(worst[i], std::abs(10.0 * std::log10(a[i] / b[i])));
            }
    std::printf("%s bridge, maximum change at 4x in ascending bands: %.2f %.2f %.2f %.2f dB\n",
                model, worst[0], worst[1], worst[2], worst[3]);
    // Allow more variation above 6 kHz where rail interpolation and the
    // decimator round the pick edge. In 3.7.5 a heavy pick on D changed
    // this band by 13 dB, and the same pick on A moved 2.5–6 kHz by 3 dB.
    return worst[0] < 0.25 && worst[1] < 0.35 && worst[2] < 0.75 && worst[3] < 2.5;
}
} // namespace

int main()
{
    const bool strat = sweep(Circuit::Guitar::strat);
    const bool tele = sweep(Circuit::Guitar::tele);
    return strat && tele ? 0 : 1;
}
