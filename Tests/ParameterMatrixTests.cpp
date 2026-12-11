// U4 parameter-extremes matrix & U11 parameter-reach over Electry 3.0.0.
#include "PluginProcessor.h"

#include <juce_events/juce_events.h>

#include "ParameterMatrix.h"

#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <thread>

namespace
{
using protocodus::matrix::Case;
using protocodus::matrix::Limits;

class ElectryMatrixDevice final : public protocodus::matrix::JuceDevice
{
public:
    ElectryMatrixDevice() : JuceDevice(std::make_unique<ElectryAudioProcessor>())
    {
        const auto parameters = Parameters();
        const auto find = [&](const char* name) {
            for (std::size_t i = 0; i < parameters.size(); ++i)
                if (parameters[i].name == name)
                    return i;
            throw std::runtime_error(std::string("no parameter named ") + name);
        };
        guitar = find("Guitar");
        stratPickup = find("S pickup");
        volume = find("Volume");
        ampEnabled = find("Amp enabled");
        cabinetEnabled = find("Cabinet enabled");
        ampChannel = find("Amp channel");
        ampGain = find("Gain");
        micLeftEnabled = find("Mic L enabled");
        micRightEnabled = find("Mic R enabled");
        micRightType = find("Mic R type");
        output = find("Output level");
        ampMix = find("Amp mix");
        cabinetMix = find("Cabinet mix");
        stringMicMix = find("String mic level");
    }

    Limits LimitsFor(const Case& c) const override
    {
        const auto most = [&](std::size_t i) { return std::max(c.values[i], c.base[i]); };
        const auto minVal = [&](std::size_t i) { return std::min(c.values[i], c.base[i]); };
        Limits limits;
        // Output level spans -24..+12 dB around a 0 dB default. The output
        // limiter still caps peaks under 0 dBFS, while positive gain lifts the
        // tail floor.
        const float decibels = -24.0f + 36.0f * most(output);
        const float boost = std::max(1.0f, std::pow(10.0f, decibels / 20.0f));
        limits.silenceFloor *= boost;
        limits.dcLimit *= boost;
        // With the amp on, silence is due 3 s after the release, not 2: the
        // rig's hum and hiss stay until 1.5 s after the strings fall quiet
        // (StratPerformer::prepare: 0.85 s hold, 0.65 s fade; the released
        // chord takes 0.27 s to fall under their 0.2 mV threshold), and what
        // the Spring and the Room hold of them then falls about 70 dB a
        // second. Every control at its maximum drives the amp to the ceiling
        // with that hum and hiss, so at 2 s the tail was still on its way
        // down, within 1.5 dB either side of the floor: 3.3.0 passed, 3.4.0,
        // whose strings take 2 ms longer to fall quiet and reach the amp
        // 0.5 dB hotter, read 0 to 1.4 dB over it at four of the rates and
        // block sizes. By 3 s the same tail is 60 dB lower.
        if (most(ampEnabled) >= 0.5f)
            limits.releaseSeconds = 3.0;
        // Zero volume or both cabinet microphones disabled with the cabinet active is silent by design.
        const bool cabMayRun = most(cabinetEnabled) >= 0.5f;
        const bool bothMicsOff = minVal(micLeftEnabled) < 0.5f && minVal(micRightEnabled) < 0.5f;
        if (minVal(volume) <= 0.01f || (cabMayRun && bothMicsOff))
            limits.soundsWhileHeld = false;
        return limits;
    }

    protocodus::matrix::ReachRule ReachFor(std::size_t index, float value) const override
    {
        using protocodus::matrix::Reach;
        const auto parameters = Parameters();
        const std::string& name = parameters[index].name;
        const auto is = [&](std::initializer_list<const char*> names) {
            for (const char* n : names)
                if (name == n)
                    return true;
            return false;
        };

        if (name == "T pickup")
            return { Reach::Held, "", { { guitar, 1.0f } } };
        if (name == "Tone middle")
            return { Reach::Held, "", { { stratPickup, 0.5f } } };
        if (is({ "Pick position", "Pick", "Strum" }))
            return { Reach::NewNotes, "shapes pick excitation and stroke contour at each new pluck" };
        if (name == "Player feel")
            return { Reach::NewNotes, "shapes pick excitation on each new pluck; live amp-on pause floor is covered in StratPerformerTests", {},
                     "stochastic hand PRNG advances differently over pre-change playing than a run held at Feel=1" };
        if (name == "Double")
            return { Reach::Held, "", {},
                     "partner guitar hand position, alternating stroke phase, and take PRNG depend on pre-change phrase history" };
        if (is({ "Timing sync", "Articulation timing" }))
            return { Reach::NewNotes, "scales bend, vibrato, slide, and multi-string strum timing; also checked in StratPerformerTests" };
        if (name == "Finger bend wheel")
            return { Reach::NewNotes, "routes positive pitch wheel to single-string finger bending on probe bends" };
        if (name == "Lookahead")
            return { Reach::NewNotes, "shifts note onset timing by lookahead delay on new phrases" };
        if (name == "Oversampling")
            return { Reach::NewNotes, "changes internal oversampling factor (1x/2x/4x); verified in StratEngineTests and StratAmpTests", { { ampEnabled, 1.0f } } };
        if (name == "Release noise")
            return { Reach::Exempt, "finger-lift release brush (0.16 N) sounds only at note release and sits -56 dB below full strummed chords in the 1.5 s probe; verified in StratPerformerTests" };
        if (name == "Master")
            return { Reach::Held, "", { { ampEnabled, 1.0f }, { ampChannel, 0.5f } } };
        if (name == "Presence")
            return { Reach::Held, "", { { ampEnabled, 1.0f }, { ampGain, 0.3f } } };
        if (name == "Amp mix")
            return { Reach::Held, "", { { ampEnabled, 1.0f } } };
        if (name == "Cabinet mix")
            return { Reach::Held, "", { { cabinetEnabled, 1.0f } } };
        // A dry phase turns over only what its section's Mix lets past it.
        if (name == "Amp dry phase")
            return { Reach::Held, "", { { ampEnabled, 1.0f }, { ampMix, 0.5f } } };
        if (name == "Cabinet dry phase")
            return { Reach::Held, "", { { cabinetEnabled, 1.0f }, { cabinetMix, 0.5f } } };
        // The string mic is added on top of the jack, and after the long
        // phrase the probe's chords sit at frets 14 to 17, where the neck's
        // measured 190 and 235 Hz modes have their nodes (StratBody): the
        // wood barely moves and the microphone is 24 dB under the jack. With
        // the guitar's Volume down the jack is quiet and the microphone,
        // which the pot does not reach, is heard.
        if (name == "String mic level")
            return { Reach::Held, "", { { volume, 0.1f } } };
        // The string mic's phase turns over only the microphone its level lets in.
        if (name == "String mic phase")
            return { Reach::Held, "", { { stringMicMix, 1.0f }, { volume, 0.1f } } };
        if (name == "Mic L enabled" || name == "Mic R enabled")
            return { Reach::Held, "", { { cabinetEnabled, 1.0f }, { micRightType, 2.0f / 5.0f } } };

        if (name == "Gain" && value <= 0.0f)
            return { Reach::Held, "", { { ampEnabled, 1.0f } },
                     "tube bias and supply sag settling from louder pre-change playing leaves a sub-threshold tail vs an always-zero Gain run" };
        if (is({ "Amp model", "Amp channel", "Gain", "Bass", "Middle", "Treble" }))
        {
            if (value >= 0.0f)
                return { Reach::Held, "", { { ampEnabled, 1.0f } } };
        }
        if (is({ "Cabinet",
                 "Mic L type", "Mic L position", "Mic L distance", "Mic L angle",
                 "Mic L volume", "Mic L pan", "Mic L phase",
                 "Mic R type", "Mic R position", "Mic R distance", "Mic R angle",
                 "Mic R volume", "Mic R pan", "Mic R phase",
                 "Room" }))
        {
            if (value >= 0.0f)
                return { Reach::Held, "", { { cabinetEnabled, 1.0f } } };
        }
        return {};
    }

private:
    std::size_t guitar = 0, stratPickup = 0, volume = 0, ampEnabled = 0, cabinetEnabled = 0, ampChannel = 0,
                ampGain = 0, micLeftEnabled = 0, micRightEnabled = 0, micRightType = 0, output = 0,
                ampMix = 0, cabinetMix = 0, stringMicMix = 0;
};
} // namespace

int main(int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    protocodus::matrix::Options options;
    options.jobs = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    return protocodus::matrix::Main(argc, argv, [] { return std::make_unique<ElectryMatrixDevice>(); }, options);
}
