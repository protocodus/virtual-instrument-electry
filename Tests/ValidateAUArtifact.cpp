#include "ArtifactParameters.h"

#include <AudioToolbox/AudioToolbox.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace
{
using electry::testing::kParameterNames;

constexpr OSType fourCC(char a, char b, char c, char d)
{
    return (static_cast<OSType>(static_cast<unsigned char>(a)) << 24U)
         | (static_cast<OSType>(static_cast<unsigned char>(b)) << 16U)
         | (static_cast<OSType>(static_cast<unsigned char>(c)) << 8U)
         | static_cast<OSType>(static_cast<unsigned char>(d));
}

bool check(OSStatus status, const char* operation)
{
    if (status == noErr)
        return true;

    std::cerr << "error: " << operation << " failed with OSStatus " << status << '\n';
    return false;
}

std::string stringFromCFString(CFStringRef string)
{
    if (string == nullptr)
        return {};

    std::array<char, 256> text {};
    return CFStringGetCString(string, text.data(), text.size(), kCFStringEncodingUTF8)
             ? std::string(text.data())
             : std::string {};
}

bool expectCurrentPreset(AudioUnit unit, SInt32 number, const char* name)
{
    AUPreset preset {};
    UInt32 size = sizeof(preset);
    if (!check(AudioUnitGetProperty(unit,
                                    kAudioUnitProperty_PresentPreset,
                                    kAudioUnitScope_Global,
                                    0,
                                    &preset,
                                    &size),
               "get current factory preset"))
        return false;

    const bool matches = preset.presetNumber == number
                      && stringFromCFString(preset.presetName) == name;
    if (preset.presetName != nullptr)
        CFRelease(preset.presetName);
    if (!matches)
        std::cerr << "error: current AU factory preset does not match " << number
                  << " ('" << name << "')\n";
    return matches;
}

bool expectParameterValue(AudioUnit unit, AudioUnitParameterID id, float expected)
{
    AudioUnitParameterValue value = 0.0f;
    if (!check(AudioUnitGetParameter(unit, id, kAudioUnitScope_Global, 0, &value),
               "read AU FX enabled")
        || std::abs(value - expected) > 1.0e-6f)
    {
        std::cerr << "error: AU FX enabled did not have expected value " << expected << '\n';
        return false;
    }
    return true;
}

bool setFxEnabled(AudioUnit unit, AudioUnitParameterID id, float value)
{
    return check(AudioUnitSetParameter(unit, id, kAudioUnitScope_Global, 0, value, 0),
                 "set AU FX enabled")
        && expectParameterValue(unit, id, value);
}

struct ParameterEndpoints
{
    AudioUnitParameterValue nonDefault;
    AudioUnitParameterValue opposite;
    AudioUnitParameterValue defaultValue;
};

bool verifyParameterContract(AudioUnit unit,
                             const std::vector<AudioUnitParameterID>& parameterIDs,
                             AudioUnitParameterID& ampEnabledID,
                             std::vector<ParameterEndpoints>& endpoints)
{
    const auto isAutomatable = [](const AudioUnitParameterInfo& info) {
        return (info.flags & kAudioUnitParameterFlag_IsReadable) != 0
            && (info.flags & kAudioUnitParameterFlag_IsWritable) != 0
            && (info.flags & kAudioUnitParameterFlag_NonRealTime) == 0;
    };
    std::set<std::string> missing(kParameterNames.begin(), kParameterNames.end());
    for (std::size_t index = 0; index < parameterIDs.size(); ++index)
    {
        const auto id = parameterIDs[index];
        AudioUnitParameterInfo info {};
        UInt32 infoBytes = sizeof(info);
        if (!check(AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterInfo,
                                        kAudioUnitScope_Global, id, &info, &infoBytes),
                   "get AU parameter metadata"))
            return false;
        const auto name = (info.flags & kAudioUnitParameterFlag_HasCFNameString) != 0
            ? stringFromCFString(info.cfNameString) : std::string(info.name);
        if ((info.flags & kAudioUnitParameterFlag_CFNameRelease) != 0
            && info.cfNameString != nullptr)
            CFRelease(info.cfNameString);
        if (missing.erase(name) != 1)
        {
            std::cerr << "error: unexpected or duplicate AU parameter '" << name << "'\n";
            return false;
        }
        if (!(info.minValue < info.maxValue) || !(info.defaultValue >= info.minValue)
            || !(info.defaultValue <= info.maxValue))
        {
            std::cerr << "error: invalid AU range or default for " << name << '\n';
            return false;
        }
        const bool closerToMin = info.defaultValue - info.minValue < info.maxValue - info.defaultValue;
        endpoints.push_back(closerToMin ? ParameterEndpoints { info.maxValue, info.minValue, info.defaultValue }
                                        : ParameterEndpoints { info.minValue, info.maxValue, info.defaultValue });
        if (name == "Room")
        {
            if (std::abs(info.defaultValue - 1.0f) > 1.0e-6f || !isAutomatable(info))
            {
                std::cerr << "error: AU Room must be automatable with default 1.0\n";
                return false;
            }
            continue;
        }
        if (name != "Amp enabled")
            continue;

        ampEnabledID = id;
        if (info.unit != kAudioUnitParameterUnit_Boolean
            || std::abs(info.minValue) > 1.0e-6f
            || std::abs(info.maxValue - 1.0f) > 1.0e-6f
            || std::abs(info.defaultValue) > 1.0e-6f
            || !isAutomatable(info))
        {
            std::cerr << "error: AU Amp enabled must be boolean, automatable, default Off\n";
            return false;
        }
    }
    if (!missing.empty())
    {
        std::cerr << "error: missing AU parameter '" << *missing.begin() << "'\n";
        return false;
    }
    return expectParameterValue(unit, ampEnabledID, 0.0f);
}

bool roundTripFxEnabledOn(AudioUnit unit, AudioUnitParameterID id)
{
    if (!setFxEnabled(unit, id, 1.0f))
        return false;
    CFPropertyListRef state = nullptr;
    UInt32 stateBytes = sizeof(state);
    const bool saved = check(AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo,
                                                  kAudioUnitScope_Global, 0,
                                                  &state, &stateBytes),
                             "save AU FX enabled On state") && state != nullptr;
    const bool restored = saved && setFxEnabled(unit, id, 0.0f)
        && check(AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo,
                                       kAudioUnitScope_Global, 0, &state, sizeof(state)),
                  "restore AU FX enabled On state")
        && expectParameterValue(unit, id, 1.0f);
    if (state != nullptr)
        CFRelease(state);
    // The two serialized snapshots below exercise both directions too.
    return restored && setFxEnabled(unit, id, 0.0f);
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "usage: ElectryAUArtifactSmokeTests "
                     "/path/to/Electry.component/Contents/MacOS/Electry\n";
        return 2;
    }

    const std::string binaryPath(argv[1]);
    void* const bundle = dlopen(binaryPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (bundle == nullptr)
    {
        std::cerr << "error: dlopen failed for " << binaryPath << ": " << dlerror() << '\n';
        return 1;
    }

    dlerror();
    void* const symbol = dlsym(bundle, "ElectryAUFactory");
    if (const char* error = dlerror(); error != nullptr)
    {
        std::cerr << "error: dlsym(ElectryAUFactory) failed: " << error << '\n';
        return 1;
    }

    AudioComponentFactoryFunction factory = nullptr;
    static_assert(sizeof(factory) == sizeof(symbol));
    std::memcpy(&factory, &symbol, sizeof(factory));

    const AudioComponentDescription expected {
        kAudioUnitType_MusicDevice,
        fourCC('E', 'l', 'c', '1'),
        fourCC('E', 'l', 't', 'r'),
        kAudioComponentFlag_SandboxSafe,
        0
    };
    const AudioComponent component = AudioComponentRegister(
        &expected, CFSTR("Electry exact-artifact validation"), 0x00010200, factory);
    if (component == nullptr)
    {
        std::cerr << "error: AudioComponentRegister failed\n";
        return 1;
    }

    AudioComponentDescription registered {};
    if (!check(AudioComponentGetDescription(component, &registered),
               "AudioComponentGetDescription")
        || registered.componentType != expected.componentType
        || registered.componentSubType != expected.componentSubType
        || registered.componentManufacturer != expected.componentManufacturer)
    {
        std::cerr << "error: registered AU identity does not match aumu/Elc1/Eltr\n";
        return 1;
    }

    AudioUnit unit = nullptr;
    if (!check(AudioComponentInstanceNew(component, &unit), "AudioComponentInstanceNew"))
        return 1;

    constexpr UInt32 blockSize = 256;
    if (!check(AudioUnitSetProperty(unit,
                                    kAudioUnitProperty_MaximumFramesPerSlice,
                                    kAudioUnitScope_Global,
                                    0,
                                    &blockSize,
                                    sizeof(blockSize)),
               "set maximum frames per slice"))
    {
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    AudioStreamBasicDescription format {};
    UInt32 formatSize = sizeof(format);
    if (!check(AudioUnitGetProperty(unit,
                                    kAudioUnitProperty_StreamFormat,
                                    kAudioUnitScope_Output,
                                    0,
                                    &format,
                                    &formatSize),
               "get output stream format"))
    {
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    format.mSampleRate = 48000.0;
    if (!check(AudioUnitSetProperty(unit,
                                    kAudioUnitProperty_StreamFormat,
                                    kAudioUnitScope_Output,
                                    0,
                                    &format,
                                    sizeof(format)),
               "set output stream format")
        || format.mFormatID != kAudioFormatLinearPCM
        || (format.mFormatFlags & kAudioFormatFlagIsFloat) == 0
        || format.mBitsPerChannel != 32
        || format.mChannelsPerFrame != 2)
    {
        std::cerr << "error: AU did not expose a renderable stereo 32-bit float output\n";
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    if (!check(AudioUnitInitialize(unit), "AudioUnitInitialize"))
    {
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    constexpr auto expectedBytes = kParameterNames.size() * sizeof(AudioUnitParameterID);
    UInt32 parameterBytes = 0;
    Boolean parameterListWritable = false;
    if (!check(AudioUnitGetPropertyInfo(unit,
                                        kAudioUnitProperty_ParameterList,
                                        kAudioUnitScope_Global,
                                        0,
                                        &parameterBytes,
                                        &parameterListWritable),
               "get AU parameter-list size")
        || parameterBytes != expectedBytes)
    {
        std::cerr << "error: expected " << kParameterNames.size() << " AU global parameters, got "
                  << parameterBytes / sizeof(AudioUnitParameterID) << '\n';
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    std::vector<AudioUnitParameterID> parameterIDs(parameterBytes / sizeof(AudioUnitParameterID));
    if (!check(AudioUnitGetProperty(unit,
                                    kAudioUnitProperty_ParameterList,
                                    kAudioUnitScope_Global,
                                    0,
                                    parameterIDs.data(),
                                    &parameterBytes),
               "get AU parameter list")
        || parameterBytes != expectedBytes)
    {
        std::cerr << "error: incomplete AU parameter list\n";
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    AudioUnitParameterID ampEnabledID = 0;
    std::vector<ParameterEndpoints> endpoints;
    if (!verifyParameterContract(unit, parameterIDs, ampEnabledID, endpoints)
        || !roundTripFxEnabledOn(unit, ampEnabledID))
    {
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    CFArrayRef factoryPresets = nullptr;
    UInt32 presetBytes = sizeof(factoryPresets);
    const std::array<const char*, 19> expectedPresetNames {
        "Init (S-Style Neck)",
        "S Clean Studio", "T Clean Studio",
        "S Glassy Chime", "T Glassy Chime",
        "S Funk Quack", "T Funk Quack",
        "S Warm Blues", "T Warm Blues",
        "S British Crunch", "T British Crunch",
        "S Vintage Drive", "T Vintage Drive",
        "S Hot Rod Lead", "T Hot Rod Lead",
        "S British Rock", "T British Rock",
        "S Modern Metal", "T Modern Metal"
    };
    if (!check(AudioUnitGetProperty(unit,
                                    kAudioUnitProperty_FactoryPresets,
                                    kAudioUnitScope_Global,
                                    0,
                                    &factoryPresets,
                                    &presetBytes),
               "get AU factory presets")
        || factoryPresets == nullptr
        || CFArrayGetCount(factoryPresets) != static_cast<CFIndex>(expectedPresetNames.size()))
    {
        std::cerr << "error: AU does not expose 19 factory presets (got "
                  << (factoryPresets != nullptr ? CFArrayGetCount(factoryPresets) : 0) << ")\n";
        if (factoryPresets != nullptr)
            CFRelease(factoryPresets);
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    for (CFIndex i = 0; i < CFArrayGetCount(factoryPresets); ++i)
    {
        const auto* const preset = static_cast<const AUPreset*>(
            CFArrayGetValueAtIndex(factoryPresets, i));
        if (preset == nullptr || preset->presetNumber != i
            || stringFromCFString(preset->presetName)
                != expectedPresetNames[static_cast<std::size_t>(i)])
        {
            std::cerr << "error: AU factory-preset contract drifted at index " << i << '\n';
            CFRelease(factoryPresets);
            AudioUnitUninitialize(unit);
            AudioComponentInstanceDispose(unit);
            return 1;
        }
    }
    CFRelease(factoryPresets);

    const AUPreset savedPreset { 0, CFSTR("Init (S-Style Neck)") };
    const AUPreset changedPreset { 1, CFSTR("S Clean Studio") };
    const auto selectPreset = [&](const AUPreset& preset) {
        return check(AudioUnitSetProperty(unit, kAudioUnitProperty_PresentPreset,
                                          kAudioUnitScope_Global, 0, &preset, sizeof(preset)),
                     "select AU factory preset")
            && expectCurrentPreset(unit, preset.presetNumber, expectedPresetNames[static_cast<std::size_t>(preset.presetNumber)])
            && expectParameterValue(unit, ampEnabledID, preset.presetNumber == 0 ? 0.0f : 1.0f);
    };

    using Values = AudioUnitParameterValue ParameterEndpoints::*;
    const auto checkValues = [&](Values values) {
        for (std::size_t i = 0; i < parameterIDs.size(); ++i)
        {
            const auto expected = endpoints[i].*values;
            AudioUnitParameterValue observed = 0.0f;
            if (!check(AudioUnitGetParameter(unit, parameterIDs[i], kAudioUnitScope_Global, 0, &observed),
                       "read AU parameter")
                || !std::isfinite(observed)
                || std::abs(observed - expected) > 1.0e-5f * std::max(1.0f, std::abs(expected)))
            {
                std::cerr << "error: AU parameter " << parameterIDs[i] << " expected " << expected
                          << ", got " << observed << '\n';
                return false;
            }
        }
        return true;
    };
    const auto setValues = [&](Values values) {
        for (std::size_t i = 0; i < parameterIDs.size(); ++i)
            if (!check(AudioUnitSetParameter(unit, parameterIDs[i], kAudioUnitScope_Global,
                                             0, endpoints[i].*values, 0),
                       "set AU parameter"))
                return false;
        return checkValues(values);
    };

    // Exercise both directions. A missing entry can fall back to the
    // default, or keep the current value. Neither should pass the pair.
    CFIndex serialisedStateBytes = 0;
    const auto roundTrip = [&](bool defaults) {
        const auto saved = defaults ? &ParameterEndpoints::defaultValue : &ParameterEndpoints::nonDefault;
        const auto changed = defaults ? &ParameterEndpoints::nonDefault : &ParameterEndpoints::opposite;
        if (!selectPreset(savedPreset) || !(defaults ? checkValues(saved) : setValues(saved)))
            return false;

        CFPropertyListRef state = nullptr;
        UInt32 stateSize = sizeof(state);
        if (!check(AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global,
                                         0, &state, &stateSize), "get AU state") || state == nullptr)
            return false;
        CFDataRef const data = CFPropertyListCreateData(kCFAllocatorDefault, state,
                                                        kCFPropertyListBinaryFormat_v1_0, 0, nullptr);
        CFRelease(state);
        if (data == nullptr)
            return false;
        serialisedStateBytes = CFDataGetLength(data);
        CFPropertyListRef const restored = CFPropertyListCreateWithData(
            kCFAllocatorDefault, data, kCFPropertyListImmutable, nullptr, nullptr);
        CFRelease(data);
        if (restored == nullptr)
        {
            std::cerr << "error: AU state did not survive property-list serialisation\n";
            return false;
        }
        const bool ok = serialisedStateBytes > 0
            && selectPreset(changedPreset) && setValues(changed)
            && check(AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global,
                                          0, &restored, sizeof(restored)), "restore serialised AU state")
            && expectCurrentPreset(unit, 0, expectedPresetNames[0]) && checkValues(saved);
        CFRelease(restored);
        return ok;
    };

    // The state probe deliberately turned the guitar's volume down.
    if (!roundTrip(true) || !roundTrip(false) || !selectPreset(changedPreset))
    {
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    const bool nonInterleaved = (format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    const UInt32 bufferCount = nonInterleaved ? format.mChannelsPerFrame : 1;
    const std::size_t listBytes = offsetof(AudioBufferList, mBuffers)
                                + sizeof(AudioBuffer) * bufferCount;
    std::vector<std::byte> listStorage(listBytes);
    auto* const buffers = reinterpret_cast<AudioBufferList*>(listStorage.data());
    buffers->mNumberBuffers = bufferCount;

    const UInt32 bytesPerBuffer = blockSize * format.mBytesPerFrame;
    std::vector<std::vector<std::byte>> audio(bufferCount,
                                              std::vector<std::byte>(bytesPerBuffer));
    for (UInt32 channel = 0; channel < bufferCount; ++channel)
    {
        buffers->mBuffers[channel].mNumberChannels = nonInterleaved
                                                   ? 1
                                                   : format.mChannelsPerFrame;
        buffers->mBuffers[channel].mDataByteSize = bytesPerBuffer;
        buffers->mBuffers[channel].mData = audio[channel].data();
    }

    if (!check(MusicDeviceMIDIEvent(unit, 0x90, 40, 100, 0), "send MIDI note-on"))
    {
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        return 1;
    }

    AudioTimeStamp timestamp {};
    timestamp.mFlags = kAudioTimeStampSampleTimeValid;
    double peak = 0.0;
    for (int block = 0; block < 8; ++block)
    {
        for (auto& channel : audio)
            std::fill(channel.begin(), channel.end(), std::byte {});

        AudioUnitRenderActionFlags flags = 0;
        if (!check(AudioUnitRender(unit, &flags, &timestamp, 0, blockSize, buffers),
                   "AudioUnitRender"))
        {
            AudioUnitUninitialize(unit);
            AudioComponentInstanceDispose(unit);
            return 1;
        }

        for (const auto& channel : audio)
        {
            const auto* const samples = reinterpret_cast<const float*>(channel.data());
            const std::size_t sampleCount = channel.size() / sizeof(float);
            for (std::size_t i = 0; i < sampleCount; ++i)
            {
                if (!std::isfinite(samples[i]))
                {
                    std::cerr << "error: AU render produced a non-finite sample\n";
                    AudioUnitUninitialize(unit);
                    AudioComponentInstanceDispose(unit);
                    return 1;
                }
                peak = std::max(peak, std::abs(static_cast<double>(samples[i])));
            }
        }
        timestamp.mSampleTime += blockSize;
    }

    check(MusicDeviceMIDIEvent(unit, 0x80, 40, 0, 0), "send MIDI note-off");
    AudioUnitUninitialize(unit);
    AudioComponentInstanceDispose(unit);

    if (peak <= 1.0e-7)
    {
        std::cerr << "error: AU render was silent after note-on\n";
        return 1;
    }

    std::cout << "PASS: exact AU binary loaded, registered as aumu/Elc1/Eltr, "
              << "state round-tripped (" << serialisedStateBytes << " bytes), peak=" << peak
              << '\n';
    return 0;
}
