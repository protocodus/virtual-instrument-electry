#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace electry::testing
{
// Host-visible names in processor order, independent of the plug-in binary.
inline constexpr std::array<const char*, 53> kParameterNames {
    "Guitar", "S pickup", "T pickup", "Volume",
    "Tone neck", "Tone middle", "Pick position", "Pick",
    "Strum", "Release noise", "Player feel", "Timing sync", "Articulation timing",
    "Finger bend wheel", "Lookahead", "Output level",
    "Amp enabled", "Cabinet enabled", "Amp model", "Amp channel", "Gain", "Bass",
    "Middle", "Treble", "Presence", "Master",
    "Cabinet",
    "Mic L enabled", "Mic L type", "Mic L position", "Mic L distance", "Mic L angle",
    "Mic L volume", "Mic L pan", "Mic L phase",
    "Mic R enabled", "Mic R type", "Mic R position", "Mic R distance", "Mic R angle",
    "Mic R volume", "Mic R pan", "Mic R phase",
    "Room", "Spring Reverb", "Double", "Oversampling",
    "Amp mix", "Amp dry phase", "Cabinet mix", "Cabinet dry phase",
    "String mic level", "String mic phase"
};

static_assert ([] {
    for (std::size_t i = 0; i < kParameterNames.size(); ++i)
    {
        if (kParameterNames[i] == nullptr || *kParameterNames[i] == '\0')
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (std::string_view (kParameterNames[i]) == kParameterNames[j])
                return false;
    }
    return true;
}(), "Artifact parameter names must be nonempty and unique");
} // namespace electry::testing
