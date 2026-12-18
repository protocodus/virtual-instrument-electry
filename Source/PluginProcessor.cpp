#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace
{
constexpr std::array<const char*, 19> factoryProgramNames {
    "Init (S-Style Neck)",
    "S Clean Studio",
    "T Clean Studio",
    "S Glassy Chime",
    "T Glassy Chime",
    "S Funk Quack",
    "T Funk Quack",
    "S Warm Blues",
    "T Warm Blues",
    "S British Crunch",
    "T British Crunch",
    "S Vintage Drive",
    "T Vintage Drive",
    "S Hot Rod Lead",
    "T Hot Rod Lead",
    "S British Rock",
    "T British Rock",
    "S Modern Metal",
    "T Modern Metal"
};

struct FactoryParameterValue
{
    const char* id;
    float plainValue;
};

constexpr std::array<FactoryParameterValue, 41> sCleanStudioValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 125.0f },
    { electry::parameters::pick, 0.52f },
    { electry::parameters::strum, 10.0f },
    { electry::parameters::output, 2.80f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.34f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.54f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.74f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 5.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 3.50f },
    { electry::parameters::micLeftAngle, 10.0f },
    { electry::parameters::micLeftVolume, 0.00f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 7.00f },
    { electry::parameters::micRightDistance, 5.00f },
    { electry::parameters::micRightAngle, 20.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.26f },
    { electry::parameters::room, 0.52f },
}};

constexpr std::array<FactoryParameterValue, 41> tCleanStudioValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 2.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.85f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 118.0f },
    { electry::parameters::pick, 0.54f },
    { electry::parameters::strum, 15.0f },
    { electry::parameters::output, 6.60f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.34f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.54f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.74f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 5.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 3.50f },
    { electry::parameters::micLeftAngle, 10.0f },
    { electry::parameters::micLeftVolume, 0.00f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 7.00f },
    { electry::parameters::micRightDistance, 5.00f },
    { electry::parameters::micRightAngle, 20.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.26f },
    { electry::parameters::room, 0.52f },
}};

constexpr std::array<FactoryParameterValue, 41> sGlassyChimeValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 3.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 105.0f },
    { electry::parameters::pick, 0.42f },
    { electry::parameters::strum, 9.0f },
    { electry::parameters::output, 2.90f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.42f },
    { electry::parameters::ampBass, 0.46f },
    { electry::parameters::ampMiddle, 0.52f },
    { electry::parameters::ampTreble, 0.55f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.72f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 4.0f },
    { electry::parameters::micLeftPosition, 3.50f },
    { electry::parameters::micLeftDistance, 16.00f },
    { electry::parameters::micLeftAngle, 10.0f },
    { electry::parameters::micLeftVolume, -0.20f },
    { electry::parameters::micLeftPan, -60.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 5.0f },
    { electry::parameters::micRightPosition, 8.00f },
    { electry::parameters::micRightDistance, 18.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, 0.20f },
    { electry::parameters::micRightPan, 60.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.22f },
    { electry::parameters::room, 0.58f },
}};

constexpr std::array<FactoryParameterValue, 41> tGlassyChimeValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 1.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.82f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 98.0f },
    { electry::parameters::pick, 0.46f },
    { electry::parameters::strum, 10.0f },
    { electry::parameters::output, 1.80f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.42f },
    { electry::parameters::ampBass, 0.46f },
    { electry::parameters::ampMiddle, 0.52f },
    { electry::parameters::ampTreble, 0.55f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.72f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 4.0f },
    { electry::parameters::micLeftPosition, 3.50f },
    { electry::parameters::micLeftDistance, 16.00f },
    { electry::parameters::micLeftAngle, 10.0f },
    { electry::parameters::micLeftVolume, 0.00f },
    { electry::parameters::micLeftPan, -60.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 5.0f },
    { electry::parameters::micRightPosition, 8.00f },
    { electry::parameters::micRightDistance, 18.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, -0.20f },
    { electry::parameters::micRightPan, 60.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.22f },
    { electry::parameters::room, 0.58f },
}};

constexpr std::array<FactoryParameterValue, 41> sFunkQuackValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 1.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 82.0f },
    { electry::parameters::pick, 0.62f },
    { electry::parameters::strum, 6.0f },
    { electry::parameters::output, 5.70f },
    { electry::parameters::timingSync, 1.0f },
    { electry::parameters::articulationTiming, 0.25f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.40f },
    { electry::parameters::ampBass, 0.42f },
    { electry::parameters::ampMiddle, 0.58f },
    { electry::parameters::ampTreble, 0.54f },
    { electry::parameters::ampPresence, 0.50f },
    { electry::parameters::ampMaster, 0.74f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 3.0f },
    { electry::parameters::micLeftPosition, 3.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -0.50f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 5.0f },
    { electry::parameters::micRightPosition, 6.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.40f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.00f },
    { electry::parameters::room, 0.36f },
}};

constexpr std::array<FactoryParameterValue, 41> tFunkQuackValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.78f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 76.0f },
    { electry::parameters::pick, 0.64f },
    { electry::parameters::strum, 9.0f },
    { electry::parameters::output, 3.00f },
    { electry::parameters::timingSync, 1.0f },
    { electry::parameters::articulationTiming, 0.25f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 0.0f },
    { electry::parameters::ampGain, 0.40f },
    { electry::parameters::ampBass, 0.42f },
    { electry::parameters::ampMiddle, 0.58f },
    { electry::parameters::ampTreble, 0.54f },
    { electry::parameters::ampPresence, 0.50f },
    { electry::parameters::ampMaster, 0.74f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 3.0f },
    { electry::parameters::micLeftPosition, 3.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -0.50f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 5.0f },
    { electry::parameters::micRightPosition, 6.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.40f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.00f },
    { electry::parameters::room, 0.36f },
}};

constexpr std::array<FactoryParameterValue, 41> sWarmBluesValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 0.94f },
    { electry::parameters::toneNeck, 0.74f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 135.0f },
    { electry::parameters::pick, 0.58f },
    { electry::parameters::strum, 9.0f },
    { electry::parameters::output, 5.50f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.46f },
    { electry::parameters::ampBass, 0.54f },
    { electry::parameters::ampMiddle, 0.62f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.44f },
    { electry::parameters::ampMaster, 0.62f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 2.0f },
    { electry::parameters::micLeftPosition, 4.50f },
    { electry::parameters::micLeftDistance, 9.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -1.90f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 8.00f },
    { electry::parameters::micRightDistance, 11.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.28f },
    { electry::parameters::room, 0.46f },
}};

constexpr std::array<FactoryParameterValue, 41> tWarmBluesValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 2.0f },
    { electry::parameters::volume, 0.94f },
    { electry::parameters::toneNeck, 0.70f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 128.0f },
    { electry::parameters::pick, 0.60f },
    { electry::parameters::strum, 9.0f },
    { electry::parameters::output, 6.60f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.46f },
    { electry::parameters::ampBass, 0.54f },
    { electry::parameters::ampMiddle, 0.62f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.44f },
    { electry::parameters::ampMaster, 0.62f },
    { electry::parameters::cabinet, 0.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 2.0f },
    { electry::parameters::micLeftPosition, 4.50f },
    { electry::parameters::micLeftDistance, 9.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -2.10f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 8.00f },
    { electry::parameters::micRightDistance, 11.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::spring, 0.28f },
    { electry::parameters::room, 0.46f },
}};

constexpr std::array<FactoryParameterValue, 40> sBritishCrunchValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 0.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 72.0f },
    { electry::parameters::pick, 0.68f },
    { electry::parameters::strum, 7.0f },
    { electry::parameters::output, 2.10f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.45f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.58f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.64f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.72f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 4.50f },
    { electry::parameters::micLeftDistance, 7.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -2.00f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 2.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 9.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.40f },
}};

constexpr std::array<FactoryParameterValue, 40> tBritishCrunchValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.78f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 68.0f },
    { electry::parameters::pick, 0.70f },
    { electry::parameters::strum, 7.0f },
    { electry::parameters::output, 2.50f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.45f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.58f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.64f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.72f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 4.50f },
    { electry::parameters::micLeftDistance, 7.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -1.20f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 2.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 9.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.40f },
}};

constexpr std::array<FactoryParameterValue, 40> sVintageDriveValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 2.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 0.80f },
    { electry::parameters::pickPosition, 92.0f },
    { electry::parameters::pick, 0.64f },
    { electry::parameters::strum, 8.0f },
    { electry::parameters::output, 0.20f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.54f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.58f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.62f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 1.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 8.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -1.10f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 3.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 10.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.42f },
}};

constexpr std::array<FactoryParameterValue, 40> tVintageDriveValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 1.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.74f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 86.0f },
    { electry::parameters::pick, 0.66f },
    { electry::parameters::strum, 8.0f },
    { electry::parameters::output, 0.60f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 1.0f },
    { electry::parameters::ampGain, 0.54f },
    { electry::parameters::ampBass, 0.50f },
    { electry::parameters::ampMiddle, 0.58f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.62f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 1.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 8.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -1.10f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 3.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 10.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.42f },
}};

constexpr std::array<FactoryParameterValue, 40> sHotRodLeadValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.82f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 98.0f },
    { electry::parameters::pick, 0.74f },
    { electry::parameters::strum, 6.0f },
    { electry::parameters::output, 2.70f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.60f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.62f },
    { electry::parameters::ampBass, 0.48f },
    { electry::parameters::ampMiddle, 0.66f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.58f },
    { electry::parameters::cabinet, 2.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 5.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -0.40f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 8.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.38f },
}};

constexpr std::array<FactoryParameterValue, 40> tHotRodLeadValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 2.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.78f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 92.0f },
    { electry::parameters::pick, 0.76f },
    { electry::parameters::strum, 6.0f },
    { electry::parameters::output, 2.90f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.60f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 0.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.62f },
    { electry::parameters::ampBass, 0.48f },
    { electry::parameters::ampMiddle, 0.66f },
    { electry::parameters::ampTreble, 0.50f },
    { electry::parameters::ampPresence, 0.48f },
    { electry::parameters::ampMaster, 0.58f },
    { electry::parameters::cabinet, 2.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 5.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 15.0f },
    { electry::parameters::micLeftVolume, -0.50f },
    { electry::parameters::micLeftPan, -50.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 4.0f },
    { electry::parameters::micRightPosition, 8.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 50.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.38f },
}};

constexpr std::array<FactoryParameterValue, 40> sBritishRockValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 0.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 62.0f },
    { electry::parameters::pick, 0.78f },
    { electry::parameters::strum, 5.0f },
    { electry::parameters::output, 1.60f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.68f },
    { electry::parameters::ampBass, 0.52f },
    { electry::parameters::ampMiddle, 0.60f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.64f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 1.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -2.20f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 2.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.34f },
}};

constexpr std::array<FactoryParameterValue, 40> tBritishRockValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.72f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 58.0f },
    { electry::parameters::pick, 0.80f },
    { electry::parameters::strum, 5.0f },
    { electry::parameters::output, 2.00f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 1.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.68f },
    { electry::parameters::ampBass, 0.52f },
    { electry::parameters::ampMiddle, 0.60f },
    { electry::parameters::ampTreble, 0.48f },
    { electry::parameters::ampPresence, 0.46f },
    { electry::parameters::ampMaster, 0.64f },
    { electry::parameters::cabinet, 1.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 1.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 6.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -1.70f },
    { electry::parameters::micLeftPan, -55.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 2.0f },
    { electry::parameters::micRightPosition, 7.50f },
    { electry::parameters::micRightDistance, 8.00f },
    { electry::parameters::micRightAngle, 25.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 55.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.34f },
}};

constexpr std::array<FactoryParameterValue, 40> sModernMetalValues {{
    { electry::parameters::guitar, 0.0f },
    { electry::parameters::pickupSelector, 0.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 1.00f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 52.0f },
    { electry::parameters::pick, 0.86f },
    { electry::parameters::strum, 4.0f },
    { electry::parameters::output, 0.30f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.74f },
    { electry::parameters::ampBass, 0.54f },
    { electry::parameters::ampMiddle, 0.46f },
    { electry::parameters::ampTreble, 0.52f },
    { electry::parameters::ampPresence, 0.52f },
    { electry::parameters::ampMaster, 0.58f },
    { electry::parameters::cabinet, 2.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 5.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -2.00f },
    { electry::parameters::micLeftPan, -60.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 3.0f },
    { electry::parameters::micRightPosition, 7.00f },
    { electry::parameters::micRightDistance, 7.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 60.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.22f },
}};

constexpr std::array<FactoryParameterValue, 40> tModernMetalValues {{
    { electry::parameters::guitar, 1.0f },
    { electry::parameters::pickupSelector, 4.0f },
    { electry::parameters::telePickup, 0.0f },
    { electry::parameters::volume, 1.00f },
    { electry::parameters::toneNeck, 0.76f },
    { electry::parameters::toneMiddle, 1.00f },
    { electry::parameters::pickPosition, 50.0f },
    { electry::parameters::pick, 0.88f },
    { electry::parameters::strum, 4.0f },
    { electry::parameters::output, 0.30f },
    { electry::parameters::timingSync, 0.0f },
    { electry::parameters::articulationTiming, 0.50f },
    { electry::parameters::ampEnabled, 1.0f },
    { electry::parameters::cabinetEnabled, 1.0f },
    { electry::parameters::ampModel, 2.0f },
    { electry::parameters::ampChannel, 2.0f },
    { electry::parameters::ampGain, 0.74f },
    { electry::parameters::ampBass, 0.54f },
    { electry::parameters::ampMiddle, 0.46f },
    { electry::parameters::ampTreble, 0.52f },
    { electry::parameters::ampPresence, 0.52f },
    { electry::parameters::ampMaster, 0.58f },
    { electry::parameters::cabinet, 2.0f },
    { electry::parameters::micLeftEnabled, 1.0f },
    { electry::parameters::micLeftType, 0.0f },
    { electry::parameters::micLeftPosition, 4.00f },
    { electry::parameters::micLeftDistance, 5.00f },
    { electry::parameters::micLeftAngle, 12.0f },
    { electry::parameters::micLeftVolume, -1.70f },
    { electry::parameters::micLeftPan, -60.0f },
    { electry::parameters::micLeftPhase, 0.0f },
    { electry::parameters::micRightEnabled, 1.0f },
    { electry::parameters::micRightType, 3.0f },
    { electry::parameters::micRightPosition, 7.00f },
    { electry::parameters::micRightDistance, 7.00f },
    { electry::parameters::micRightAngle, 22.0f },
    { electry::parameters::micRightVolume, 0.00f },
    { electry::parameters::micRightPan, 60.0f },
    { electry::parameters::micRightPhase, 0.0f },
    { electry::parameters::room, 0.22f },
}};

std::span<const FactoryParameterValue> valuesForProgram (int index) noexcept
{
    switch (index)
    {
        case 1:  return sCleanStudioValues;
        case 2:  return tCleanStudioValues;
        case 3:  return sGlassyChimeValues;
        case 4:  return tGlassyChimeValues;
        case 5:  return sFunkQuackValues;
        case 6:  return tFunkQuackValues;
        case 7:  return sWarmBluesValues;
        case 8:  return tWarmBluesValues;
        case 9:  return sBritishCrunchValues;
        case 10:  return tBritishCrunchValues;
        case 11:  return sVintageDriveValues;
        case 12:  return tVintageDriveValues;
        case 13:  return sHotRodLeadValues;
        case 14:  return tHotRodLeadValues;
        case 15:  return sBritishRockValues;
        case 16:  return tBritishRockValues;
        case 17:  return sModernMetalValues;
        case 18:  return tModernMetalValues;
        default: return {};
    }
}

constexpr auto factoryProgramProperty = "factoryProgram";

bool isValidChannelMidiData (const juce::uint8* data, int numBytes) noexcept
{
    if (data == nullptr || numBytes < 1 || data[0] < 0x80u || data[0] >= 0xf0u)
        return false;
    const auto kind = data[0] & 0xf0u;
    const int required = kind == 0xc0u || kind == 0xd0u ? 2 : 3;
    return numBytes >= required && data[1] < 0x80u
        && (required == 2 || data[2] < 0x80u);
}

bool isConditioningKeyswitchNote (int note) noexcept
{
    return (note >= electry::StratPerformer::firstSoloKey
            && note < electry::StratPerformer::soloKeyEnd)
        || (note >= electry::StratPerformer::firstArticulationKey
            && note <= electry::StratPerformer::fingerKey)
        || (note >= electry::StratPerformer::firstGestureKey
            && note < electry::StratPerformer::firstGestureKey
                      + electry::StratPerformer::gestureCount);
}

bool isRpnStateMidiEvent (const juce::MidiMessageMetadata& metadata) noexcept
{
    if (! isValidChannelMidiData (metadata.data, metadata.numBytes)
        || (metadata.data[0] & 0xf0u) != 0xb0u)
        return false;

    const auto controller = metadata.data[1] & 0x7fu;
    return controller == 6u || controller == 38u || controller == 98u
        || controller == 99u || controller == 100u || controller == 101u;
}

bool isAttackConditioningMidiEvent (
    const juce::MidiMessageMetadata& metadata) noexcept
{
    if (! isValidChannelMidiData (metadata.data, metadata.numBytes))
        return false;

    const auto kind = static_cast<unsigned> (metadata.data[0]) & 0xf0u;
    if ((kind == 0x90u || kind == 0x80u) && metadata.numBytes >= 3)
    {
        const int note = static_cast<int> (metadata.data[1] & 0x7fu);
        return isConditioningKeyswitchNote (note);
    }
    if (kind != 0xb0u || metadata.numBytes < 3)
        return false;
    const auto controller = metadata.data[1] & 0x7fu;
    return controller == 1u || controller == 64u || controller == 121u
        || isRpnStateMidiEvent (metadata);
}

bool isChannelResetMidiEvent (
    const juce::MidiMessageMetadata& metadata) noexcept
{
    if (! isValidChannelMidiData (metadata.data, metadata.numBytes)
        || (metadata.data[0] & 0xf0u) != 0xb0u)
        return false;
    const auto controller = metadata.data[1] & 0x7fu;
    return controller == 120u || controller == 123u;
}

float valueOf (const std::atomic<float>* value, float minimum = 0.0f,
               float maximum = 1.0f, float fallback = 0.0f) noexcept
{
    const float raw = value->load (std::memory_order_relaxed);
    return juce::jlimit (minimum, maximum, std::isfinite (raw) ? raw : fallback);
}

juce::String percentText (float value, int)
{
    return juce::String (juce::roundToInt (value * 100.0f)) + "%";
}

float percentValue (const juce::String& text)
{
    return juce::jlimit (0.0f, 1.0f,
        text.retainCharacters ("0123456789.-").getFloatValue() / 100.0f);
}

juce::String tenScaleText (float value, int)
{
    return juce::String (value * 10.0f, 1);
}

float tenScaleValue (const juce::String& text)
{
    return juce::jlimit (0.0f, 1.0f,
        text.retainCharacters ("0123456789.-").getFloatValue() / 10.0f);
}

juce::String decibelsText (float value, int)
{
    return (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
}

float plainNumericValue (const juce::String& text)
{
    return text.retainCharacters ("0123456789.-").getFloatValue();
}

juce::String panText (float value, int)
{
    const int rounded = juce::roundToInt (value);
    if (rounded == 0)
        return "C";
    return (rounded < 0 ? "L " : "R ") + juce::String (std::abs (rounded));
}

float panValue (const juce::String& text)
{
    const auto trimmed = text.trim().toUpperCase();
    if (trimmed == "C" || trimmed == "CENTER" || trimmed == "CENTRE")
        return 0.0f;
    const float raw = text.retainCharacters ("0123456789.-").getFloatValue();
    if (trimmed.startsWithChar ('L') && raw >= 0.0f)
        return juce::jlimit (-100.0f, 100.0f, -raw);
    if (trimmed.startsWithChar ('R') && raw >= 0.0f)
        return juce::jlimit (-100.0f, 100.0f, raw);
    return juce::jlimit (-100.0f, 100.0f, raw);
}

juce::AudioParameterFloatAttributes percentAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("%")
        .withStringFromValueFunction (percentText)
        .withValueFromStringFunction (percentValue);
}

juce::AudioParameterFloatAttributes knob10Attributes()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction (tenScaleText)
        .withValueFromStringFunction (tenScaleValue);
}

std::uint32_t packString (int note, int fret, bool sounding, bool driven) noexcept
{
    const auto noteField = static_cast<std::uint32_t> (
        juce::jlimit (0, 255, note + 1));
    const auto fretField = static_cast<std::uint32_t> (
        juce::jlimit (0, 31, fret));
    return noteField
         | (fretField << 8u)
         | (sounding ? (1u << 16u) : 0u)
         | (driven ? (1u << 17u) : 0u);
}

StringDisplaySnapshot unpackString (std::uint32_t packed) noexcept
{
    StringDisplaySnapshot snap;
    snap.note = static_cast<int> (packed & 0xffu) - 1;
    snap.fret = static_cast<int> ((packed >> 8u) & 0x1fu);
    snap.sounding = (packed & (1u << 16u)) != 0u;
    snap.driven = (packed & (1u << 17u)) != 0u;
    return snap;
}
struct NonAutomatableChoiceParameter final : juce::AudioParameterChoice
{
    using juce::AudioParameterChoice::AudioParameterChoice;
    bool isAutomatable() const override { return false; }
};
} // namespace

ElectryAudioProcessor::ElectryAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "ELECTRY_STATE", createParameterLayout (&timingSyncForFormatting))
{
    using namespace electry::parameters;

    parameterPointers.guitar           = parameters.getRawParameterValue (guitar);
    parameterPointers.pickupSelector   = parameters.getRawParameterValue (pickupSelector);
    parameterPointers.telePickup       = parameters.getRawParameterValue (telePickup);
    parameterPointers.volume           = parameters.getRawParameterValue (volume);
    parameterPointers.toneNeck         = parameters.getRawParameterValue (toneNeck);
    parameterPointers.toneMiddle       = parameters.getRawParameterValue (toneMiddle);
    parameterPointers.pickPosition     = parameters.getRawParameterValue (pickPosition);
    parameterPointers.pick             = parameters.getRawParameterValue (pick);
    parameterPointers.strum            = parameters.getRawParameterValue (strum);
    parameterPointers.releaseNoise     = parameters.getRawParameterValue (releaseNoise);
    parameterPointers.playerNoise      = parameters.getRawParameterValue (playerNoise);
    parameterPointers.timingSync       = parameters.getRawParameterValue (timingSync);
    parameterPointers.articulationTiming = parameters.getRawParameterValue (articulationTiming);
    parameterPointers.fingerBend       = parameters.getRawParameterValue (fingerBend);
    parameterPointers.lookahead        = parameters.getRawParameterValue (lookahead);
    parameterPointers.output           = parameters.getRawParameterValue (output);

    parameterPointers.ampEnabled       = parameters.getRawParameterValue (ampEnabled);
    parameterPointers.cabinetEnabled   = parameters.getRawParameterValue (cabinetEnabled);
    parameterPointers.ampModel         = parameters.getRawParameterValue (ampModel);
    parameterPointers.ampChannel       = parameters.getRawParameterValue (ampChannel);
    parameterPointers.ampGain          = parameters.getRawParameterValue (ampGain);
    parameterPointers.ampBass          = parameters.getRawParameterValue (ampBass);
    parameterPointers.ampMiddle        = parameters.getRawParameterValue (ampMiddle);
    parameterPointers.ampTreble        = parameters.getRawParameterValue (ampTreble);
    parameterPointers.ampPresence      = parameters.getRawParameterValue (ampPresence);
    parameterPointers.ampMaster        = parameters.getRawParameterValue (ampMaster);
    parameterPointers.cabinet          = parameters.getRawParameterValue (cabinet);

    parameterPointers.micLeftEnabled   = parameters.getRawParameterValue (micLeftEnabled);
    parameterPointers.micLeftType      = parameters.getRawParameterValue (micLeftType);
    parameterPointers.micLeftPosition  = parameters.getRawParameterValue (micLeftPosition);
    parameterPointers.micLeftDistance  = parameters.getRawParameterValue (micLeftDistance);
    parameterPointers.micLeftAngle     = parameters.getRawParameterValue (micLeftAngle);
    parameterPointers.micLeftVolume    = parameters.getRawParameterValue (micLeftVolume);
    parameterPointers.micLeftPan       = parameters.getRawParameterValue (micLeftPan);
    parameterPointers.micLeftPhase     = parameters.getRawParameterValue (micLeftPhase);

    parameterPointers.micRightEnabled  = parameters.getRawParameterValue (micRightEnabled);
    parameterPointers.micRightType     = parameters.getRawParameterValue (micRightType);
    parameterPointers.micRightPosition = parameters.getRawParameterValue (micRightPosition);
    parameterPointers.micRightDistance = parameters.getRawParameterValue (micRightDistance);
    parameterPointers.micRightAngle    = parameters.getRawParameterValue (micRightAngle);
    parameterPointers.micRightVolume   = parameters.getRawParameterValue (micRightVolume);
    parameterPointers.micRightPan      = parameters.getRawParameterValue (micRightPan);
    parameterPointers.micRightPhase    = parameters.getRawParameterValue (micRightPhase);

    parameterPointers.room             = parameters.getRawParameterValue (room);
    parameterPointers.spring           = parameters.getRawParameterValue (spring);
    parameterPointers.doubleMode       = parameters.getRawParameterValue (doubleMode);
    parameterPointers.oversampling     = parameters.getRawParameterValue (oversampling);
    parameterPointers.ampMix           = parameters.getRawParameterValue (ampMix);
    parameterPointers.ampDryPhase      = parameters.getRawParameterValue (ampDryPhase);
    parameterPointers.cabinetMix       = parameters.getRawParameterValue (cabinetMix);
    parameterPointers.cabinetDryPhase  = parameters.getRawParameterValue (cabinetDryPhase);
    parameterPointers.stringMicMix     = parameters.getRawParameterValue (stringMicMix);
    parameterPointers.stringMicPhase   = parameters.getRawParameterValue (stringMicPhase);

    parameters.addParameterListener (timingSync, this);
    keyboardState.addListener (this);
}

ElectryAudioProcessor::~ElectryAudioProcessor()
{
    parameters.removeParameterListener (electry::parameters::timingSync, this);
    cancelPendingUpdate();
    keyboardState.removeListener (this);
}

int ElectryAudioProcessor::getNumPrograms()
{
    return static_cast<int> (factoryProgramNames.size());
}

int ElectryAudioProcessor::getCurrentProgram()
{
    return currentProgram.load (std::memory_order_relaxed);
}

void ElectryAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;

    currentProgram.store (index, std::memory_order_relaxed);
    const auto overrides = valuesForProgram (index);

    for (auto* hostParameter : getParameters())
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (hostParameter);
        jassert (parameter != nullptr);
        if (parameter == nullptr)
            continue;

        bool hasOverride = false;
        auto target = parameter->getDefaultValue();
        for (const auto& value : overrides)
            if (parameter->paramID == value.id)
            {
                target = parameter->convertTo0to1 (value.plainValue);
                hasOverride = true;
                break;
            }
        if (! hasOverride && parameter->paramID == electry::parameters::oversampling)
            continue;

        if (! juce::approximatelyEqual (parameter->getValue(), target))
            parameter->setValueNotifyingHost (target);
    }

    updateHostDisplay (
        juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
}

const juce::String ElectryAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return {};
    return factoryProgramNames[static_cast<std::size_t> (index)];
}

juce::AudioProcessorValueTreeState::ParameterLayout
ElectryAudioProcessor::createParameterLayout (const std::atomic<bool>* syncState)
{
    using namespace electry::parameters;
    const electry::StratControls defaults {};
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> result;
    result.reserve (54);

    const auto addFloat = [&result] (const char* id, const char* name,
                                     juce::NormalisableRange<float> range,
                                     float defaultValue,
                                     juce::AudioParameterFloatAttributes attributes = {})
    {
        result.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, defaultValue,
            std::move (attributes)));
    };
    const auto addPercent = [&addFloat] (const char* id, const char* name,
                                         float defaultValue)
    {
        addFloat (id, name, { 0.0f, 1.0f, 0.001f }, defaultValue,
                  percentAttributes());
    };
    const auto addKnob10 = [&addFloat] (const char* id, const char* name,
                                        float defaultValue)
    {
        addFloat (id, name, { 0.0f, 1.0f, 0.001f }, defaultValue,
                  knob10Attributes());
    };

    const juce::StringArray micNames {
        "Dynamic", "Large Dynamic", "Ribbon",
        "FET Condenser", "Tube Condenser", "Omni Condenser"
    };

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { guitar, 1 }, "Guitar",
        juce::StringArray { "S-Style", "T-Style" },
        defaults.circuit.guitar == electry::StratCircuit::Guitar::tele ? 1 : 0));

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { pickupSelector, 1 }, "S pickup",
        juce::StringArray { "Bridge", "Bridge + Mid", "Middle", "Mid + Neck", "Neck" },
        static_cast<int> (defaults.circuit.position)));

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { telePickup, 1 }, "T pickup",
        juce::StringArray { "Bridge", "Bridge + Neck", "Neck" }, 0));

    addKnob10 (volume, "Volume", static_cast<float> (defaults.circuit.volume));
    addKnob10 (toneNeck, "Tone neck", static_cast<float> (defaults.circuit.toneNeck));
    addKnob10 (toneMiddle, "Tone middle", static_cast<float> (defaults.circuit.toneMiddle));

    addFloat (pickPosition, "Pick position", { 25.0f, 250.0f, 1.0f },
              static_cast<float> (defaults.pickMetres * 1000.0),
              juce::AudioParameterFloatAttributes()
                  .withLabel ("mm")
                  .withStringFromValueFunction ([] (float v, int)
                  {
                      return juce::String (juce::roundToInt (v)) + " mm";
                  })
                  .withValueFromStringFunction (plainNumericValue));

    addPercent (pick, "Pick", static_cast<float> (defaults.pick));

    addFloat (strum, "Strum", { 0.0f, 40.0f, 0.1f },
              static_cast<float> (defaults.strumSeconds * 1000.0),
              juce::AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int)
                  {
                      return v < 0.05f ? juce::String ("Block chord")
                                       : juce::String (v, 1) + " ms";
                  })
                  .withValueFromStringFunction (plainNumericValue));

    addPercent (releaseNoise, "Release noise", static_cast<float> (defaults.releaseNoise));
    addPercent (playerNoise, "Player feel", static_cast<float> (defaults.playerNoise));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { timingSync, 1 }, "Timing sync", defaults.timingSync));

    addFloat (articulationTiming, "Articulation timing", { 0.0f, 1.0f, 0.01f },
              static_cast<float> (defaults.articulationTiming),
              juce::AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([syncState] (float v, int)
                  {
                      if (syncState != nullptr && syncState->load (std::memory_order_relaxed))
                      {
                          static constexpr std::array<const char*, 5> names { "1/32", "1/16", "1/8T", "1/8", "1/4" };
                          const int idx = juce::jlimit (0, 4, juce::roundToInt (v * 4.0f));
                          return juce::String (names[static_cast<std::size_t> (idx)]);
                      }
                      const float factor = std::pow (2.0f, 2.0f * juce::jlimit (0.0f, 1.0f, v) - 1.0f);
                      return juce::String (factor, 2) + "x";
                  })
                  .withValueFromStringFunction ([] (const juce::String& text)
                  {
                      const auto trimmed = text.trim().toLowerCase();
                      if (trimmed == "1/32") return 0.0f;
                      if (trimmed == "1/16") return 0.25f;
                      if (trimmed == "1/8t") return 0.50f;
                      if (trimmed == "1/8")  return 0.75f;
                      if (trimmed == "1/4")  return 1.0f;
                      if (trimmed.endsWithChar ('x'))
                      {
                          const float f = juce::jlimit (0.5f, 2.0f, trimmed.dropLastCharacters (1).getFloatValue());
                          return juce::jlimit (0.0f, 1.0f, 0.5f * (std::log2 (f) + 1.0f));
                      }
                      return juce::jlimit (0.0f, 1.0f, trimmed.getFloatValue());
                  }));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { fingerBend, 1 }, "Finger bend wheel", defaults.fingerBendWheel));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { lookahead, 1 }, "Lookahead", defaults.lookahead));

    addFloat (output, "Output level", { -24.0f, 12.0f, 0.1f },
              static_cast<float> (defaults.outputDecibels),
              juce::AudioParameterFloatAttributes()
                  .withLabel ("dB")
                  .withStringFromValueFunction (decibelsText)
                  .withValueFromStringFunction (plainNumericValue));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ampEnabled, 1 }, "Amp enabled", defaults.amp.on));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { cabinetEnabled, 1 }, "Cabinet enabled", defaults.amp.cabinetOn));

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ampModel, 1 }, "Amp model",
        juce::StringArray { "American", "British", "California" },
        static_cast<int> (defaults.amp.amp)));

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ampChannel, 1 }, "Amp channel",
        juce::StringArray { "Clean", "Overdrive", "Distortion" },
        defaults.amp.controls.channel));

    addKnob10 (ampGain, "Gain", static_cast<float> (defaults.amp.controls.gain));
    addKnob10 (ampBass, "Bass", static_cast<float> (defaults.amp.controls.bass));
    addKnob10 (ampMiddle, "Middle", static_cast<float> (defaults.amp.controls.middle));
    addKnob10 (ampTreble, "Treble", static_cast<float> (defaults.amp.controls.treble));
    addKnob10 (ampPresence, "Presence", static_cast<float> (defaults.amp.controls.presence));
    addKnob10 (ampMaster, "Master", static_cast<float> (defaults.amp.controls.master));

    result.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { cabinet, 1 }, "Cabinet",
        juce::StringArray { "1x12 Open", "4x12 T", "4x12 V" },
        static_cast<int> (defaults.amp.cabinet)));

    const auto addMic = [&] (const char* onId, const char* onName,
                             const char* typeId, const char* typeName,
                             const char* posId, const char* posName,
                             const char* distId, const char* distName,
                             const char* angleId, const char* angleName,
                             const char* volId, const char* volName,
                             const char* panId, const char* panName,
                             const char* phaseId, const char* phaseName,
                             const protocodus::dsp::rigs::MicPlacement& micDefaults)
    {
        result.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { onId, 1 }, onName, micDefaults.on));

        result.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { typeId, 1 }, typeName, micNames, 0));

        addFloat (posId, posName, { 0.0f, 15.0f, 0.1f },
                  static_cast<float> (micDefaults.position * 100.0),
                  juce::AudioParameterFloatAttributes()
                      .withLabel ("cm")
                      .withStringFromValueFunction ([] (float v, int)
                      {
                          return juce::String (v, 1) + " cm";
                      })
                      .withValueFromStringFunction (plainNumericValue));

        auto distRange = juce::NormalisableRange<float> { 1.0f, 100.0f, 0.1f };
        distRange.setSkewForCentre (10.0f);
        addFloat (distId, distName, distRange,
                  static_cast<float> (micDefaults.distance * 100.0),
                  juce::AudioParameterFloatAttributes()
                      .withLabel ("cm")
                      .withStringFromValueFunction ([] (float v, int)
                      {
                          return juce::String (v, 1) + " cm";
                      })
                      .withValueFromStringFunction (plainNumericValue));

        addFloat (angleId, angleName, { 0.0f, 90.0f, 1.0f },
                  static_cast<float> (micDefaults.angle * (180.0 / 3.14159265358979323846)),
                  juce::AudioParameterFloatAttributes()
                      .withLabel ("deg")
                      .withStringFromValueFunction ([] (float v, int)
                      {
                          return juce::String (juce::roundToInt (v)) + " deg";
                      })
                      .withValueFromStringFunction (plainNumericValue));

        const float defaultVolDb = juce::jlimit (-24.0f, 6.0f,
            static_cast<float> (20.0 * std::log10 (std::max (micDefaults.volume, 1.0e-4))));
        addFloat (volId, volName, { -24.0f, 6.0f, 0.1f },
                  defaultVolDb,
                  juce::AudioParameterFloatAttributes()
                      .withLabel ("dB")
                      .withStringFromValueFunction (decibelsText)
                      .withValueFromStringFunction (plainNumericValue));

        addFloat (panId, panName, { -100.0f, 100.0f, 1.0f },
                  static_cast<float> (micDefaults.pan * 100.0),
                  juce::AudioParameterFloatAttributes()
                      .withStringFromValueFunction (panText)
                      .withValueFromStringFunction (panValue));

        result.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { phaseId, 1 }, phaseName, micDefaults.phaseInvert));
    };

    addMic (micLeftEnabled, "Mic L enabled",
            micLeftType, "Mic L type",
            micLeftPosition, "Mic L position",
            micLeftDistance, "Mic L distance",
            micLeftAngle, "Mic L angle",
            micLeftVolume, "Mic L volume",
            micLeftPan, "Mic L pan",
            micLeftPhase, "Mic L phase",
            defaults.amp.mics[0]);

    addMic (micRightEnabled, "Mic R enabled",
            micRightType, "Mic R type",
            micRightPosition, "Mic R position",
            micRightDistance, "Mic R distance",
            micRightAngle, "Mic R angle",
            micRightVolume, "Mic R volume",
            micRightPan, "Mic R pan",
            micRightPhase, "Mic R phase",
            defaults.amp.mics[1]);

    addPercent (room, "Room", static_cast<float> (defaults.amp.room));
    addPercent (spring, "Spring Reverb", static_cast<float> (defaults.amp.spring));

    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { doubleMode, 1 }, "Double", defaults.doubleMode));

    result.push_back (std::make_unique<NonAutomatableChoiceParameter> (
        juce::ParameterID { oversampling, 1 }, "Oversampling",
        juce::StringArray { "1x", "2x", "4x" }, 0));

    // 3.3.0: each section's dry/wet mix, all wet by default, so a session
    // from before the mix sounds as it did.
    addPercent (ampMix, "Amp mix", static_cast<float> (defaults.amp.ampBlend));
    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ampDryPhase, 1 }, "Amp dry phase", defaults.amp.ampDryInvert));
    addPercent (cabinetMix, "Cabinet mix", static_cast<float> (defaults.amp.cabBlend));
    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { cabinetDryPhase, 1 }, "Cabinet dry phase", defaults.amp.cabDryInvert));

    // 3.5.0: the microphone over the strings, off by default, so a session
    // from before it sounds as it did.
    addPercent (stringMicMix, "String mic level", static_cast<float> (defaults.micLevel));
    result.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { stringMicPhase, 1 }, "String mic phase", defaults.micInvert));

    return { result.begin(), result.end() };
}

void ElectryAudioProcessor::prepareToPlay (double sampleRate, int)
{
    panicRequested.store (false, std::memory_order_release);
    engineReady.store (false, std::memory_order_release);
    sampleRate = juce::jlimit (8000.0, 384000.0,
        std::isfinite (sampleRate) ? sampleRate : 44100.0);
    performer.prepare (sampleRate);

    updatePerformerControls();
    discardUiMidiEvents();
    performer.reset();
    mpeRpnDetector.reset();
    mpeMemberPressure.fill (0.0f);
    clearActiveMidiNotes();
    midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
    displaySampleRate.store (sampleRate, std::memory_order_relaxed);
    const int initialLatency = performer.latencySamples();
    reportedLatencySamples.store (initialLatency, std::memory_order_relaxed);
    setLatencySamples (initialLatency);
    publishDisplayState();
    engineReady.store (true, std::memory_order_release);
}

void ElectryAudioProcessor::releaseResources()
{
    const bool wasReady = engineReady.exchange (false, std::memory_order_acq_rel);
    mpeRpnDetector.reset();
    mpeMemberPressure.fill (0.0f);
    clearActiveMidiNotes();
    if (wasReady)
        performer.reset();
    midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
    discardUiMidiEvents();
    panicRequested.store (false, std::memory_order_release);
    displaySampleRate.store (0.0, std::memory_order_relaxed);
    publishDisplayState();
}

bool ElectryAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet().isDisabled()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ElectryAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    if (! engineReady.load (std::memory_order_acquire))
        return;

    if (buffer.getNumChannels() < 2)
    {
        requestPanic();
        return;
    }

    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto bpm = pos->getBpm(); bpm.hasValue() && std::isfinite (*bpm) && *bpm > 0.0)
                performer.setTempoBpm (*bpm);

    updatePerformerControls();

    if (panicRequested.exchange (false, std::memory_order_acq_rel))
    {
        discardUiMidiEvents();
        performer.reset();
        mpeMemberPressure.fill (0.0f);
        clearActiveMidiNotes();
        midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
        publishDisplayState();
    }

    drainUiMidiEvents();

    const int numSamples = buffer.getNumSamples();
    int renderedTo = 0;

    for (auto event = midiMessages.begin(); event != midiMessages.end();)
    {
        const int eventSample = juce::jlimit (0, numSamples, (*event).samplePosition);
        if (eventSample > renderedTo)
        {
            performer.render (buffer.getWritePointer (0, renderedTo),
                              buffer.getWritePointer (1, renderedTo),
                              eventSample - renderedTo);
            renderedTo = eventSample;
        }

        auto groupEnd = event;
        while (groupEnd != midiMessages.end()
               && (*groupEnd).samplePosition == (*event).samplePosition)
            ++groupEnd;

        // Channel reset messages (CC 120 All Sound Off, CC 123 All Notes Off)
        // settle first so a DAW loop-start reset at sample 0 cannot wipe out
        // same-sample keyswitches or Note Ons.
        for (auto current = event; current != groupEnd; ++current)
        {
            const auto metadata = *current;
            if (isChannelResetMidiEvent (metadata))
                dispatchMidiData (metadata.data, metadata.numBytes);
        }

        // Conditioning events (keyswitches, CCs, MPE RPNs) settle before
        // same-sample playable Note Ons regardless of DAW buffer ordering.
        for (auto current = event; current != groupEnd; ++current)
        {
            const auto metadata = *current;
            if (! isChannelResetMidiEvent (metadata)
                && isAttackConditioningMidiEvent (metadata))
            {
                if (isRpnStateMidiEvent (metadata))
                    static_cast<void> (processMpeController (metadata.data, metadata.numBytes));
                else
                    dispatchMidiData (metadata.data, metadata.numBytes);
            }
        }
        for (auto current = event; current != groupEnd; ++current)
        {
            const auto metadata = *current;
            if (! isChannelResetMidiEvent (metadata)
                && ! isAttackConditioningMidiEvent (metadata))
                dispatchMidiData (metadata.data, metadata.numBytes);
        }

        event = groupEnd;
    }

    if (renderedTo < numSamples)
        performer.render (buffer.getWritePointer (0, renderedTo),
                          buffer.getWritePointer (1, renderedTo),
                          numSamples - renderedTo);

    // StratPerformer renders at 10 V = full scale (holding the limiter ceiling
    // at -0.5 dBFS there); convert to [-1, +1] DAW full scale.
    constexpr float jackToHostScale = 0.1f;
    buffer.applyGain (0, 0, numSamples, jackToHostScale);
    buffer.applyGain (1, 0, numSamples, jackToHostScale);

    publishDisplayState();
}

void ElectryAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (! engineReady.load (std::memory_order_acquire))
        return;
    panicRequested.store (false, std::memory_order_release);
    discardUiMidiEvents();
    mpeRpnDetector.reset();
    mpeMemberPressure.fill (0.0f);
    clearActiveMidiNotes();
    midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
    performer.reset();
    publishDisplayState();
}

int ElectryAudioProcessor::performerChannelForMidiChannel (int midiChannel) const noexcept
{
    const auto lower = mpeZoneLayout.getLowerZone();
    const auto upper = mpeZoneLayout.getUpperZone();
    if ((lower.isActive() && lower.isUsingChannelAsMemberChannel (midiChannel))
        || (upper.isActive() && upper.isUsingChannelAsMemberChannel (midiChannel)))
        return juce::jlimit (1, 15, midiChannel - 1);
    return 0;
}

void ElectryAudioProcessor::dispatchMidiData (const juce::uint8* data, int numBytes) noexcept
{
    if (! isValidChannelMidiData (data, numBytes))
        return;

    const auto status = static_cast<unsigned> (data[0]);
    const auto kind = status & 0xf0u;
    const int midiChannel = static_cast<int> (status & 0x0fu) + 1;
    const int performerChannel = performerChannelForMidiChannel (midiChannel);

    if (kind == 0x90u && numBytes >= 3)
    {
        const int note = static_cast<int> (data[1] & 0x7fu);
        const int velocity = static_cast<int> (data[2] & 0x7fu);
        if (velocity > 0)
        {
            setActiveMidiNote (midiChannel, note, true);
            performer.noteOn (performerChannel, note, velocity);
        }
        else
        {
            setActiveMidiNote (midiChannel, note, false);
            performer.noteOff (performerChannel, note);
            clearChannelPressureIfReleased (midiChannel);
        }
    }
    else if (kind == 0x80u && numBytes >= 3)
    {
        const int note = static_cast<int> (data[1] & 0x7fu);
        setActiveMidiNote (midiChannel, note, false);
        performer.noteOff (performerChannel, note);
        clearChannelPressureIfReleased (midiChannel);
    }
    else if (kind == 0xb0u && numBytes >= 3)
    {
        static_cast<void> (processMpeController (data, numBytes));
        const auto controller = data[1] & 0x7fu;
        const auto value = data[2] & 0x7fu;
        if (controller == 1u)
        {
            midiMutePressureForDisplay.store (static_cast<int> (value),
                                              std::memory_order_relaxed);
            performer.modWheel (static_cast<double> (value) / 127.0);
        }
        else if (controller == 64u)
        {
            performer.sustain (value >= 64u);
        }
        else if (controller == 121u)
        {
            mpeRpnDetector.reset();
            mpeMemberPressure.fill (0.0f);
            performer.modWheel (0.0);
            performer.channelPressure (0.0);
            performer.sustain (false);
            for (int ch = 0; ch < 16; ++ch)
                performer.pitchBend (ch, 0.0);
            midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
        }
        else if (controller == 120u)
        {
            mpeMemberPressure.fill (0.0f);
            clearActiveMidiNotes();
            performer.reset();
            midiMutePressureForDisplay.store (0, std::memory_order_relaxed);
        }
        else if (controller == 123u)
        {
            mpeMemberPressure.fill (0.0f);
            clearActiveMidiNotes();
            performer.allNotesOff();
            performer.channelPressure (0.0);
        }
    }
    else if (kind == 0xd0u && numBytes >= 2)
    {
        const float pressure = static_cast<float> (data[1] & 0x7fu) / 127.0f;
        mpeMemberPressure[static_cast<std::size_t> (midiChannel - 1)] = pressure;
        const float maxPressure = *std::max_element (mpeMemberPressure.begin(), mpeMemberPressure.end());
        performer.channelPressure (static_cast<double> (maxPressure));
    }
    else if (kind == 0xe0u && numBytes >= 3)
    {
        dispatchPitchWheel (midiChannel, decodePitchBend14 (data[1], data[2]));
    }
}

bool ElectryAudioProcessor::processMpeController (const juce::uint8* data,
                                                  int numBytes) noexcept
{
    if (data == nullptr || numBytes < 3)
        return false;

    const int midiChannel = static_cast<int> (data[0] & 0x0fu) + 1;
    const int controller = static_cast<int> (data[1] & 0x7fu);
    const int value = static_cast<int> (data[2] & 0x7fu);
    const auto parsed = mpeRpnDetector.tryParse (midiChannel, controller, value);
    if (! parsed.has_value() || parsed->isNRPN)
        return false;

    if (parsed->parameterNumber == juce::MPEMessages::zoneLayoutMessagesRpnNumber)
    {
        if (parsed->value < 16 && (parsed->channel == 1 || parsed->channel == 16))
        {
            std::array<int, 16> oldPerformerChannels {};
            for (int ch = 1; ch <= 16; ++ch)
                oldPerformerChannels[static_cast<std::size_t> (ch - 1)] = performerChannelForMidiChannel (ch);

            if (parsed->channel == 1)
            {
                mpeZoneLayout.setLowerZone (parsed->value);
                lowerPerNotePitchBendRange = 48.0f;
                lowerMasterPitchBendRange = 2.0f;
            }
            else
            {
                mpeZoneLayout.setUpperZone (parsed->value);
                upperPerNotePitchBendRange = 48.0f;
                upperMasterPitchBendRange = 2.0f;
            }

            bool pressureDirty = false;
            for (int ch = 1; ch <= 16; ++ch)
            {
                const int oldPerf = oldPerformerChannels[static_cast<std::size_t> (ch - 1)];
                const int newPerf = performerChannelForMidiChannel (ch);
                if (oldPerf == newPerf)
                    continue;
                const auto chBit = static_cast<std::uint16_t> (1u << (ch - 1));
                for (int n = 0; n < 128; ++n)
                    if ((activeMidiChannelMask[static_cast<std::size_t> (n)] & chBit) != 0u)
                    {
                        performer.noteOff (oldPerf, n);
                        setActiveMidiNote (ch, n, false);
                    }
                if (mpeMemberPressure[static_cast<std::size_t> (ch - 1)] > 0.0f)
                {
                    mpeMemberPressure[static_cast<std::size_t> (ch - 1)] = 0.0f;
                    pressureDirty = true;
                }
            }
            if (pressureDirty)
                performer.channelPressure (static_cast<double> (
                    *std::max_element (mpeMemberPressure.begin(), mpeMemberPressure.end())));
            return true;
        }
    }
    else if (parsed->parameterNumber == 0)
    {
        const int range = juce::jlimit (
            0, 96, parsed->is14BitValue ? parsed->value / 128 : parsed->value);
        const float exactRange = juce::jlimit (
            0.0f, 96.0f,
            static_cast<float> (range)
                + (parsed->is14BitValue
                       ? 0.01f * static_cast<float> (parsed->value % 128)
                       : 0.0f));
        const auto lower = mpeZoneLayout.getLowerZone();
        const auto upper = mpeZoneLayout.getUpperZone();
        if (lower.isActive() && lower.isUsingChannelAsMemberChannel (parsed->channel))
        {
            mpeZoneLayout.setLowerZone (lower.numMemberChannels, range,
                                        lower.masterPitchbendRange);
            lowerPerNotePitchBendRange = exactRange;
            return true;
        }
        if (upper.isActive() && upper.isUsingChannelAsMemberChannel (parsed->channel))
        {
            mpeZoneLayout.setUpperZone (upper.numMemberChannels, range,
                                        upper.masterPitchbendRange);
            upperPerNotePitchBendRange = exactRange;
            return true;
        }
        if (parsed->channel == 1)
        {
            if (lower.isActive())
                mpeZoneLayout.setLowerZone (lower.numMemberChannels,
                                            lower.perNotePitchbendRange, range);
            lowerMasterPitchBendRange = exactRange;
            return true;
        }
        if (parsed->channel == 16)
        {
            if (upper.isActive())
                mpeZoneLayout.setUpperZone (upper.numMemberChannels,
                                            upper.perNotePitchbendRange, range);
            upperMasterPitchBendRange = exactRange;
            return true;
        }
    }
    return false;
}

void ElectryAudioProcessor::dispatchPitchWheel (int midiChannel, float bend) noexcept
{
    if (midiChannel < 1 || midiChannel > 16)
        return;

    const auto lower = mpeZoneLayout.getLowerZone();
    const auto upper = mpeZoneLayout.getUpperZone();
    if (lower.isActive() && lower.isUsingChannelAsMemberChannel (midiChannel))
    {
        performer.pitchBend (midiChannel - 1,
                             static_cast<double> (bend) * (lowerPerNotePitchBendRange / 48.0));
        return;
    }
    if (upper.isActive() && upper.isUsingChannelAsMemberChannel (midiChannel))
    {
        performer.pitchBend (midiChannel - 1,
                             static_cast<double> (bend) * (upperPerNotePitchBendRange / 48.0));
        return;
    }
    const float masterRange = (upper.isActive() && midiChannel == 16)
        ? upperMasterPitchBendRange
        : lowerMasterPitchBendRange;
    performer.pitchBend (0, static_cast<double> (bend) * (static_cast<double> (masterRange) / 2.0));
}

void ElectryAudioProcessor::setActiveMidiNote (int midiChannel, int note, bool down) noexcept
{
    if (midiChannel < 1 || midiChannel > 16 || note < 0 || note > 127)
        return;
    auto& channelMask = activeMidiChannelMask[static_cast<std::size_t> (note)];
    const auto channelBit = static_cast<std::uint16_t> (1u << (midiChannel - 1));
    if (down)
        channelMask = static_cast<std::uint16_t> (channelMask | channelBit);
    else
        channelMask = static_cast<std::uint16_t> (channelMask & ~channelBit);
    const bool noteDown = channelMask != 0u;
    const auto noteBit = std::uint64_t { 1 } << (note & 63);
    auto& word = note < 64 ? activeMidiNotesLo : activeMidiNotesHi;
    auto current = word.load (std::memory_order_relaxed);
    current = noteDown ? (current | noteBit) : (current & ~noteBit);
    word.store (current, std::memory_order_relaxed);
}

void ElectryAudioProcessor::clearChannelPressureIfReleased (int midiChannel) noexcept
{
    if (midiChannel < 1 || midiChannel > 16)
        return;
    const auto idx = static_cast<std::size_t> (midiChannel - 1);
    if (! (mpeMemberPressure[idx] > 0.0f))
        return;
    const auto chBit = static_cast<std::uint16_t> (1u << (midiChannel - 1));
    for (int n = 0; n < 128; ++n)
        if ((activeMidiChannelMask[static_cast<std::size_t> (n)] & chBit) != 0u)
            return;
    mpeMemberPressure[idx] = 0.0f;
    const float maxPressure = *std::max_element (mpeMemberPressure.begin(), mpeMemberPressure.end());
    performer.channelPressure (static_cast<double> (maxPressure));
}

void ElectryAudioProcessor::clearActiveMidiNotes() noexcept
{
    activeMidiChannelMask.fill (0u);
    activeMidiNotesLo.store (0u, std::memory_order_relaxed);
    activeMidiNotesHi.store (0u, std::memory_order_relaxed);
}

float ElectryAudioProcessor::decodePitchBend14 (juce::uint8 data1, juce::uint8 data2) noexcept
{
    const auto value14 = static_cast<int> (data1 & 0x7fu)
                       | (static_cast<int> (data2 & 0x7fu) << 7);
    const auto bend = value14 < 8192
        ? static_cast<float> (value14 - 8192) / 8192.0f
        : static_cast<float> (value14 - 8192) / 8191.0f;
    return juce::jlimit (-1.0f, 1.0f, bend);
}

void ElectryAudioProcessor::updatePerformerControls() noexcept
{
    electry::StratControls next;
    using Guitar = electry::StratCircuit::Guitar;
    using Position = electry::StratCircuit::Position;

    const bool isTele = juce::roundToInt (valueOf (parameterPointers.guitar, 0.0f, 1.0f)) >= 1;
    next.circuit.guitar = isTele ? Guitar::tele : Guitar::strat;
    if (isTele)
    {
        static constexpr std::array<Position, 3> telePositions {
            Position::bridge, Position::bridgeNeck, Position::neck
        };
        const int idx = juce::jlimit (0, 2,
            juce::roundToInt (valueOf (parameterPointers.telePickup, 0.0f, 2.0f)));
        next.circuit.position = telePositions[static_cast<std::size_t> (idx)];
    }
    else
    {
        const int idx = juce::jlimit (0, 4,
            juce::roundToInt (valueOf (parameterPointers.pickupSelector, 0.0f, 4.0f, 4.0f)));
        next.circuit.position = static_cast<Position> (idx);
    }

    next.circuit.volume = valueOf (parameterPointers.volume, 0.0f, 1.0f, 1.0f);
    next.circuit.toneNeck = valueOf (parameterPointers.toneNeck, 0.0f, 1.0f, 1.0f);
    next.circuit.toneMiddle = valueOf (parameterPointers.toneMiddle, 0.0f, 1.0f, 1.0f);

    next.pickMetres = 0.001 * valueOf (parameterPointers.pickPosition, 25.0f, 250.0f, 109.0f);
    next.pick = valueOf (parameterPointers.pick, 0.0f, 1.0f, 0.5f);
    next.strumSeconds = 0.001 * valueOf (parameterPointers.strum, 0.0f, 40.0f, 8.0f);
    next.releaseNoise = valueOf (parameterPointers.releaseNoise, 0.0f, 1.0f, 0.5f);
    next.playerNoise = valueOf (parameterPointers.playerNoise, 0.0f, 1.0f, 0.0f);
    next.timingSync = valueOf (parameterPointers.timingSync) >= 0.5f;
    next.articulationTiming = valueOf (parameterPointers.articulationTiming, 0.0f, 1.0f, 0.5f);
    timingSyncForFormatting.store (next.timingSync, std::memory_order_relaxed);
    next.fingerBendWheel = valueOf (parameterPointers.fingerBend) >= 0.5f;
    next.lookahead = valueOf (parameterPointers.lookahead) >= 0.5f;
    next.outputDecibels = valueOf (parameterPointers.output, -24.0f, 12.0f, 0.0f);

    next.amp.on = valueOf (parameterPointers.ampEnabled) >= 0.5f;
    next.amp.cabinetOn = valueOf (parameterPointers.cabinetEnabled) >= 0.5f;
    static constexpr std::array<protocodus::dsp::rigs::Amp, 3> kGuitarAmps {
        protocodus::dsp::rigs::Amp::HotRod,
        protocodus::dsp::rigs::Amp::BritishCrunch,
        protocodus::dsp::rigs::Amp::CaliforniaLead
    };
    const int ampModelIdx = juce::jlimit (0, 2,
        juce::roundToInt (valueOf (parameterPointers.ampModel, 0.0f, 2.0f)));
    next.amp.amp = kGuitarAmps[static_cast<std::size_t> (ampModelIdx)];
    next.amp.controls.channel = juce::jlimit (0, 2,
        juce::roundToInt (valueOf (parameterPointers.ampChannel, 0.0f, 2.0f)));
    next.amp.controls.gain = valueOf (parameterPointers.ampGain, 0.0f, 1.0f, 0.5f);
    next.amp.controls.bass = valueOf (parameterPointers.ampBass, 0.0f, 1.0f, 0.5f);
    next.amp.controls.middle = valueOf (parameterPointers.ampMiddle, 0.0f, 1.0f, 0.5f);
    next.amp.controls.treble = valueOf (parameterPointers.ampTreble, 0.0f, 1.0f, 0.5f);
    next.amp.controls.presence = valueOf (parameterPointers.ampPresence, 0.0f, 1.0f, 0.5f);
    next.amp.controls.master = valueOf (parameterPointers.ampMaster, 0.0f, 1.0f, 0.5f);
    next.amp.cabinet = static_cast<protocodus::dsp::rigs::Cabinet> (juce::jlimit (0, 2,
        juce::roundToInt (valueOf (parameterPointers.cabinet, 0.0f, 2.0f))));

    static constexpr std::array<int, 6> kElectryMicToRig { 5, 8, 6, 9, 4, 0 };
    constexpr double degToRad = 3.14159265358979323846 / 180.0;
    next.amp.mics[0].on = valueOf (parameterPointers.micLeftEnabled, 0.0f, 1.0f, 1.0f) >= 0.5f;
    next.amp.mics[0].type = kElectryMicToRig[static_cast<std::size_t> (juce::jlimit (0, 5,
        juce::roundToInt (valueOf (parameterPointers.micLeftType, 0.0f, 5.0f, 0.0f))))];
    next.amp.mics[0].position = 0.01 * valueOf (parameterPointers.micLeftPosition, 0.0f, 15.0f, 0.0f);
    next.amp.mics[0].distance = 0.01 * valueOf (parameterPointers.micLeftDistance, 1.0f, 100.0f, 3.0f);
    next.amp.mics[0].angle = degToRad * valueOf (parameterPointers.micLeftAngle, 0.0f, 90.0f, 0.0f);
    const float micLeftVolDb = valueOf (parameterPointers.micLeftVolume, -24.0f, 6.0f, 0.0f);
    if (micLeftVolDb != cachedMicLeftVolumeDb)
    {
        cachedMicLeftVolumeDb = micLeftVolDb;
        cachedMicLeftGain = std::pow (10.0, static_cast<double> (micLeftVolDb) / 20.0);
    }
    next.amp.mics[0].volume = cachedMicLeftGain;
    next.amp.mics[0].pan = static_cast<double> (
        valueOf (parameterPointers.micLeftPan, -100.0f, 100.0f, -100.0f)) / 100.0;
    next.amp.mics[0].phaseInvert = valueOf (parameterPointers.micLeftPhase, 0.0f, 1.0f, 0.0f) >= 0.5f;

    next.amp.mics[1].on = valueOf (parameterPointers.micRightEnabled, 0.0f, 1.0f, 1.0f) >= 0.5f;
    next.amp.mics[1].type = kElectryMicToRig[static_cast<std::size_t> (juce::jlimit (0, 5,
        juce::roundToInt (valueOf (parameterPointers.micRightType, 0.0f, 5.0f, 0.0f))))];
    next.amp.mics[1].position = 0.01 * valueOf (parameterPointers.micRightPosition, 0.0f, 15.0f, 0.0f);
    next.amp.mics[1].distance = 0.01 * valueOf (parameterPointers.micRightDistance, 1.0f, 100.0f, 3.0f);
    next.amp.mics[1].angle = degToRad * valueOf (parameterPointers.micRightAngle, 0.0f, 90.0f, 0.0f);
    const float micRightVolDb = valueOf (parameterPointers.micRightVolume, -24.0f, 6.0f, 0.0f);
    if (micRightVolDb != cachedMicRightVolumeDb)
    {
        cachedMicRightVolumeDb = micRightVolDb;
        cachedMicRightGain = std::pow (10.0, static_cast<double> (micRightVolDb) / 20.0);
    }
    next.amp.mics[1].volume = cachedMicRightGain;
    next.amp.mics[1].pan = static_cast<double> (
        valueOf (parameterPointers.micRightPan, -100.0f, 100.0f, 100.0f)) / 100.0;
    next.amp.mics[1].phaseInvert = valueOf (parameterPointers.micRightPhase, 0.0f, 1.0f, 0.0f) >= 0.5f;

    next.amp.room = valueOf (parameterPointers.room, 0.0f, 1.0f, 1.0f);
    next.amp.spring = valueOf (parameterPointers.spring, 0.0f, 1.0f, 0.0f);
    next.doubleMode = valueOf (parameterPointers.doubleMode) >= 0.5f;
    next.amp.doubleMode = next.doubleMode;
    next.amp.ampBlend = valueOf (parameterPointers.ampMix, 0.0f, 1.0f, 1.0f);
    next.amp.ampDryInvert = valueOf (parameterPointers.ampDryPhase) >= 0.5f;
    next.amp.cabBlend = valueOf (parameterPointers.cabinetMix, 0.0f, 1.0f, 1.0f);
    next.amp.cabDryInvert = valueOf (parameterPointers.cabinetDryPhase) >= 0.5f;
    next.micLevel = valueOf (parameterPointers.stringMicMix, 0.0f, 1.0f, 0.0f);
    next.micInvert = valueOf (parameterPointers.stringMicPhase) >= 0.5f;

    static constexpr std::array<int, 3> kOversamplingFactors { 1, 2, 4 };
    const int osIdx = juce::jlimit (0, 2,
        juce::roundToInt (valueOf (parameterPointers.oversampling, 0.0f, 2.0f, 0.0f)));
    next.oversampling = kOversamplingFactors[static_cast<std::size_t> (osIdx)];
    next.amp.oversampling = next.oversampling;

    if (! (next == performer.controls()))
    {
        performer.setControls (next);
        const int latency = performer.latencySamples();
        if (latency != reportedLatencySamples.exchange (latency, std::memory_order_relaxed))
        {
            if (auto* mm = juce::MessageManager::getInstanceWithoutCreating();
                mm != nullptr && mm->isThisTheMessageThread())
                setLatencySamples (latency);
            else
                triggerAsyncUpdate();
        }
    }
}

void ElectryAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == electry::parameters::timingSync)
        timingSyncForFormatting.store (newValue >= 0.5f, std::memory_order_relaxed);
}

void ElectryAudioProcessor::handleAsyncUpdate()
{
    setLatencySamples (reportedLatencySamples.load (std::memory_order_relaxed));
}

void ElectryAudioProcessor::publishDisplayState() noexcept
{
    int active = 0;
    int sympathetic = 0;
    const auto& eng = performer.engine();
    for (int s = 0; s < stringCount; ++s)
    {
        const int note = performer.stringNote (s);
        const int fret = performer.stringFret (s);
        const bool sounding = eng.isSounding (s);
        const bool driven = eng.isDriven (s);
        if (note >= 0)
            ++active;
        else if (sounding)
            ++sympathetic;
        packedStrings[static_cast<std::size_t> (s)].store (
            packString (note, fret, sounding, driven), std::memory_order_relaxed);
    }
    activeVoiceCount.store (active, std::memory_order_relaxed);
    sympatheticStringCount.store (sympathetic, std::memory_order_relaxed);
    strokeIndex.store (static_cast<int> (performer.stroke()), std::memory_order_relaxed);
    articulationIndex.store (static_cast<int> (performer.articulation()), std::memory_order_relaxed);
    dampingActive.store (performer.isDamping(), std::memory_order_relaxed);
    fingerPluckingActive.store (performer.isFingerPlucking(), std::memory_order_relaxed);
    soloStringMaskForDisplay.store (performer.soloStrings(), std::memory_order_relaxed);
}

StringDisplaySnapshot ElectryAudioProcessor::getStringDisplaySnapshot (int stringIndex) const noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return {};
    return unpackString (packedStrings[static_cast<std::size_t> (stringIndex)].load (
        std::memory_order_relaxed));
}

void ElectryAudioProcessor::triggerKeyswitch (int midiNote, bool isDown)
{
    enqueueUiMidiEvent (midiNote, isDown ? 1.0f : 0.0f, isDown);
}

void ElectryAudioProcessor::handleNoteOn (juce::MidiKeyboardState*, int,
                                          int midiNoteNumber, float velocity)
{
    enqueueUiMidiEvent (midiNoteNumber, velocity, true);
}

void ElectryAudioProcessor::handleNoteOff (juce::MidiKeyboardState*, int,
                                           int midiNoteNumber, float velocity)
{
    enqueueUiMidiEvent (midiNoteNumber, velocity, false);
}

void ElectryAudioProcessor::enqueueUiMidiEvent (int note, float velocity,
                                                bool isNoteOn) noexcept
{
    if (note < 0 || note > 127 || ! std::isfinite (velocity))
        return;
    isNoteOn = isNoteOn && velocity > 0.0f;
    const auto write = uiWriteIndex.load (std::memory_order_relaxed);
    const auto next = (write + 1u) % uiQueueCapacity;
    if (next == uiReadIndex.load (std::memory_order_acquire))
    {
        panicRequested.store (true, std::memory_order_release);
        return;
    }
    uiMidiQueue[write] = { note, juce::jlimit (0.0f, 1.0f, velocity), isNoteOn };
    uiWriteIndex.store (next, std::memory_order_release);
}

void ElectryAudioProcessor::discardUiMidiEvents() noexcept
{
    uiReadIndex.store (uiWriteIndex.load (std::memory_order_acquire),
                       std::memory_order_release);
}

void ElectryAudioProcessor::drainUiMidiEvents() noexcept
{
    const auto begin = uiReadIndex.load (std::memory_order_relaxed);
    const auto end = uiWriteIndex.load (std::memory_order_acquire);
    auto read = begin;
    while (read != end)
    {
        const auto& e = uiMidiQueue[read];
        if (e.noteOn)
        {
            const int vel = juce::jlimit (1, 127, juce::roundToInt (e.velocity * 127.0f));
            performer.noteOn (0, e.note, vel);
        }
        else
        {
            performer.noteOff (0, e.note);
        }
        read = (read + 1u) % uiQueueCapacity;
    }
    uiReadIndex.store (end, std::memory_order_release);
}

void ElectryAudioProcessor::getStateInformation (juce::MemoryBlock& destinationData)
{
    auto state = parameters.copyState();
    for (auto child : state)
        if (const auto* parameter = parameters.getParameter (
                child.getProperty ("id").toString()))
            child.setProperty ("value", parameter->getNormalisableRange()
                .snapToLegalValue (static_cast<float> (child.getProperty ("value"))),
                nullptr);
    state.setProperty (factoryProgramProperty,
                       currentProgram.load (std::memory_order_relaxed), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destinationData);
}

void ElectryAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    constexpr int maximumStateBytes = 1024 * 1024;
    constexpr int maximumXmlTags = 256;
    if (data == nullptr || sizeInBytes <= 8 || sizeInBytes > maximumStateBytes)
        return;
    const std::string_view document (static_cast<const char*> (data) + 8,
                                     static_cast<std::size_t> (sizeInBytes - 8));
    if (std::count (document.begin(), document.end(), '<') > maximumXmlTags
        || document.find ("<!DOCTYPE") != std::string_view::npos
        || document.find ("<!ENTITY") != std::string_view::npos)
        return;
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml != nullptr && xml->hasTagName (parameters.state.getType()))
    {
        auto restoredState = juce::ValueTree::fromXml (*xml);
        juce::ValueTree validatedState { parameters.state.getType() };
        validatedState.copyPropertiesFrom (restoredState, nullptr);
        for (const auto& liveChild : parameters.state)
        {
            auto* parameter = parameters.getParameter (
                liveChild.getProperty ("id").toString());
            if (parameter == nullptr)
                continue;
            const float defaultValue = parameter->convertFrom0to1 (
                parameter->getDefaultValue());
            const auto source = restoredState.getChildWithProperty (
                "id", parameter->paramID);
            const double raw = static_cast<double> (
                source.getProperty ("value", defaultValue));
            const auto& range = parameter->getNormalisableRange();
            const float bounded = std::isfinite (raw)
                ? static_cast<float> (juce::jlimit (
                    static_cast<double> (range.start),
                    static_cast<double> (range.end), raw))
                : defaultValue;
            juce::ValueTree child { "PARAM" };
            child.setProperty ("id", parameter->paramID, nullptr);
            child.setProperty ("value", range.snapToLegalValue (bounded), nullptr);
            validatedState.appendChild (child, nullptr);
        }
        const double rawProgram = static_cast<double> (
            validatedState.getProperty (factoryProgramProperty, 0));
        const int restoredProgram = std::isfinite (rawProgram) && rawProgram >= 0.0
            && rawProgram < static_cast<double> (getNumPrograms())
                ? static_cast<int> (rawProgram) : 0;
        parameters.replaceState (validatedState);
        // JUCE stores the raw host float for switches and choices, but replaceState
        // compares rounded values. Restoring Off over 0.25 or choice 1 over 0.6f
        // would otherwise report stale fractional floats back to the host.
        for (auto* parameter : getParameters())
        {
            if (auto* toggle = dynamic_cast<juce::AudioParameterBool*> (parameter))
            {
                if (const float restored = toggle->get() ? 1.0f : 0.0f;
                    ! juce::exactlyEqual (parameter->getValue(), restored))
                    toggle->setValueNotifyingHost (restored);
            }
            else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter))
            {
                const float restored = choice->convertTo0to1 (
                    static_cast<float> (choice->getIndex()));
                if (! juce::exactlyEqual (parameter->getValue(), restored))
                    choice->setValueNotifyingHost (restored);
            }
        }
        timingSyncForFormatting.store (
            valueOf (parameterPointers.timingSync) >= 0.5f,
            std::memory_order_relaxed);

        currentProgram.store (restoredProgram, std::memory_order_relaxed);
        requestPanic();
        updateHostDisplay (
            juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
    }
}

juce::AudioProcessorEditor* ElectryAudioProcessor::createEditor()
{
    return new ElectryAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ElectryAudioProcessor();
}
