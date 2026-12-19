#pragma once

#include "ProtocodusDSP/Dynamics/OutputStage.h"
#include "ProtocodusDSP/Filters/DelayLine.h"
#include "ProtocodusDSP/Math/Random.h"
#include "ProtocodusDSP/Math/Simd.h"
#include "StratAmp.h"
#include "StratEngine.h"

#include <array>
#include <cstdint>
#include <memory>

namespace electry
{

// The player's settings: the guitar's own switch and knobs, then the hands.
struct StratControls
{
    StratCircuit::Controls circuit {};
    double pickMetres = 0.109;    // pick position from the bridge, mean over the strings, 0.025 to 0.250
    double pick = 0.5;            // plectrum, 0 thin to 1 heavy
    double strumSeconds = 0.008;  // pick travel from one string to the next at an ordinary stroke, 0 to 0.040
    double releaseNoise = 0.5;    // finger-lift release noise, 0 silent to 1 full
    AmpSettings amp {};           // the amp the jack goes to; off, the jack is the output
    double outputDecibels = 0.0;  // -24 to +12
    // Play everything lookaheadSeconds late, so the fretting hand can reach
    // each note before it is picked: it lands on the fret, sliding along
    // the string from the last one when it was there (StratPerformer).
    bool lookahead = false;
    bool fingerBendWheel = false; // positive wheel pulls the most recently played string
    double playerNoise = 0.0;     // extra pick and fretting-hand movement, 0 to 1
    bool timingSync = false;      // false: Free (0.5x..2.0x), true: Tempo Sync (1/32..1/4)
    double articulationTiming = 0.5; // normalized 0..1 (0.5 = 1.0x Free / 1/8T Sync, 0.75 = 1/8 Sync)
    int oversampling = 1;         // 1 = 1x (default), 2 = 2x, 4 = 4x
    bool doubleMode = false;      // true: independent dual guitars & opposite cabinets/mics
    // The microphone over the strings (StringMic): its level, 0 (off) to 1
    // (as loud as the jack alone), added on top of the guitar's own sound
    // (the jack, or the amp after its cabinet), and its polarity.
    double micLevel = 0.0;
    bool micInvert = false;
    double micRoom = 0.0, micAmp = 0.0, micCab = 0.0;

    bool operator==(const StratControls& o) const noexcept
    {
        return circuit == o.circuit && pickMetres == o.pickMetres && pick == o.pick
            && strumSeconds == o.strumSeconds && releaseNoise == o.releaseNoise
            && playerNoise == o.playerNoise
            && amp == o.amp && outputDecibels == o.outputDecibels
            && fingerBendWheel == o.fingerBendWheel && lookahead == o.lookahead
            && timingSync == o.timingSync && articulationTiming == o.articulationTiming
            && oversampling == o.oversampling && doubleMode == o.doubleMode
            && micLevel == o.micLevel && micInvert == o.micInvert
            && micRoom == o.micRoom && micAmp == o.micAmp && micCab == o.micCab;
    }
};

// MIDI to a guitarist's hands. Notes 40 to 85 sound at concert pitch on the
// six strings and 21 frets, and a key no guitar can play is silent (owner,
// 2026-12-01: only what is physically possible): Bend and Half bend push the
// 21st fret up to 87 and 86, and Harmonic reaches 97, the octave harmonic
// over the high E's 21st fret (plays()). Keyswitches:
//   C1 to F#1 (24 to 30) latch Sustain (ordinary notes), Mute (a dead note),
//     Hammer-on (and pull-off), Slide, Harmonic, Pinch harmonic and Bend
//     (struck a whole tone low and bent up to the note);
//   G1, G#1 and A1 (31 to 33) latch Downstrokes, Upstrokes and Alternate
//     strokes (down from rest, alternating while the hand keeps moving);
//   A#1 (34), held, lays the fretting hand across all six strings: it stops
//     what rings, and strokes under it are muted;
//   B1 (35) latches plucking with the fingers, which pluck a chord from its
//     lowest string up whatever stroke is latched; G1 to A1 take the pick
//     back;
//   C2 to D2 (36 to 38) latch Slide in (slid up into the note from below),
//     Vibrato (a fretted note the hand rocks as channel pressure's median
//     player does) and Half bend (struck a semitone low), articulations like
//     C1 to F#1, which they take over and give back;
//   C0 to F0 (12 to 17) solo the low E to the high E string while held
//     (not latched); F#0 (18), which cleared them while solos latched, is no
//     key since 2.6.1. While any string is
//     soloed, every note goes to a soloed string that can play it, a free
//     one first; only a note none of them can reach, or a chord's notes
//     beyond them, go to the other strings, as they would without the solo.
// reset() starts the sound and the held keys again (Damp and the solos) and
// keeps what the keyswitches latched.
// Channel 1 uses the tremolo arm by default. With fingerBendWheel enabled,
// positive wheel pulls the most recently struck fretted string by up to a tone
// and negative wheel still dips the arm. With a dive-only T-style bridge,
// the upper half always pulls the last fretted string.
// Pitch bend on channels 2 to 16 bends that channel's string at MPE's 48-semitone range. The mod wheel lays
// the picking hand's palm on the strings across all play modes, from off to
// a full palm mute at the top; channel pressure adds fretting-hand vibrato;
// the sustain pedal lets released notes ring. A held chord's key-up carries its
// string through to the next strum, for up to strumGraceSeconds
// (StratPerformer.cpp), as a strumming hand keeps the shape between strokes.
//
// Events take effect where they are called: render up to an event's sample,
// then send it; with the lookahead on, latencySamples() later. prepare()
// allocates; nothing after it does.
class StratPerformer
{
public:
    static constexpr int lowestNote = 40;
    static constexpr int highestNote = 85;
    static constexpr int frets = 21;
    static constexpr int highestHarmonic = highestNote + 12;
    static constexpr double lookaheadSeconds = 0.050;
    // The pick's travel from one string to the next on a stroke of this
    // velocity (the stroke's mean), for a Strum setting: StratPerformer.cpp.
    static double strumTravelSeconds(double strumSeconds, double velocity) noexcept;
    // Where the pick strikes each string, metres nearer the neck than the
    // Pick Position control (the hand's slant across the strings).
    static double pickLineMetres(int stringIndex) noexcept;

    enum class Articulation : std::uint8_t
    {
        sustain,
        deadNote,
        legato,
        slide,
        harmonic,
        pinch,
        bend,
        slideIn,
        vibrato,
        halfBend
    };
    static constexpr int firstArticulationKey = 24;
    static constexpr int articulationCount = 7;
    // Slide in, Vibrato and Half bend, on the keys above the finger key.
    static constexpr int firstGestureKey = 36;
    static constexpr int gestureCount = 3;

    enum class Stroke : std::uint8_t
    {
        down,
        up,
        alternate
    };
    static constexpr int firstStrokeKey = firstArticulationKey + articulationCount;
    static constexpr int strokeCount = 3;
    static constexpr int dampKey = firstStrokeKey + strokeCount;
    static constexpr int fingerKey = dampKey + 1;
    static constexpr int firstSoloKey = 12;
    static constexpr int soloKeyEnd = firstSoloKey + StratEngine::stringCount; // one past the high E's
    static_assert(soloKeyEnd < firstArticulationKey, "the solo keys sit below the articulations");
    static_assert(firstGestureKey + gestureCount <= lowestNote, "no keyswitch is a note");
    // Whether a key sounds with what is latched now: lowestNote to
    // highestNote fretted, and above them a bend or a harmonic.
    bool plays(int note) const noexcept;

    explicit StratPerformer(bool doublePartnerMode = false);
    void prepare(double sampleRate, StratEngine::TeleBridge bridgeType = StratEngine::TeleBridge::diveOnly);
    void reset() noexcept;
    void setControls(const StratControls& controls) noexcept;
    const StratControls& controls() const noexcept { return current; }

    // channel 0 to 15; velocity 1 to 127 (0 is a note-off); stringIndex,
    // 0 the low E to 5, plays the note there if it can, as a tab says.
    void noteOn(int channel, int note, int velocity, int stringIndex = -1) noexcept;
    void noteOff(int channel, int note) noexcept;
    // -1 to +1.
    void pitchBend(int channel, double position) noexcept;
    // 0 to 1.
    void modWheel(double position) noexcept;
    // 0 to 1, any channel.
    void channelPressure(double position) noexcept;
    void sustain(bool down) noexcept;
    // -100 to +100 cents on every string; not played, so never held back by
    // the lookahead.
    void setMasterTune(double cents) noexcept;
    void setTempoBpm(double bpm) noexcept;
    void allNotesOff() noexcept;

    // Each side: the amp's microphones, or with the amp off the jack on both.
    using Taps = protocodus::dsp::rigs::InstrumentTaps;
    // Recording feeds are pre-fader volts. The host can compensate the
    // stages after the tap without changing the main limiter or its gain.
    void render(float* left, float* right, int samples, Taps taps = {}) noexcept;
    int limiterDelay() const noexcept { return limiter.DelaySamples(); }
    int ampDelay() const noexcept { return amp.delaySamples(); }
    // Both sides' mean; with the amp off, the jack.
    void render(float* out, int samples) noexcept;
    // What the output is delayed by: lookahead (when on), string-engine
    // oversampling decimation, output limiter (2 ms), and amp oversampling.
    int latencySamples() const noexcept
    {
        return latency + (guitar ? guitar->delaySamples() : 0) + limiter.DelaySamples() + amp.delaySamples();
    }
    // The highest sample the output limiter lets through, of the host's
    // full scale: -0.5 dBFS.
    static constexpr double outputCeiling = 0.9440608762859234;

    Articulation articulation() const noexcept { return latched; }
    Stroke stroke() const noexcept { return strokes; }
    bool lastStrokeWasUp() const noexcept { return lastStroke >= 0 && !nextStrokeUp; }
    bool isDamping() const noexcept { return damping; }
    bool isFingerPlucking() const noexcept { return fingers; }
    // Bit s set: string s (0 the low E) is soloed.
    std::uint8_t soloStrings() const noexcept { return solo; }
    const StratEngine& engine() const noexcept { return *guitar; }
    // The note a string is playing, or -1.
    int stringNote(int stringIndex) const noexcept;
    int stringFret(int stringIndex) const noexcept;
    // Before changing the string clock, also check both hands' queued
    // attacks, the other guitar in Double and any ringing strings.
    bool hasActiveNotes() const noexcept;

private:
    struct StringState
    {
        int note = -1;          // key that owns the string, -1 none
        int channel = 0;
        bool keyDown = false;
        bool sustained = false; // key up while the pedal is down
        bool chord = false;     // struck in a stroke across two strings or more
        std::int64_t keyDownAt = 0; // before the pick travels across the chord
        bool strumHeld = false; // a chord's key up, held for the next strum
        double fret = 0.0;      // where the fretting hand is
        // Where its fingertip lies behind the fret, a share of the way to
        // the next one toward the nut (StratPerformer.cpp, placeShare).
        double place = 1.0 / 3.0;
        bool fretted = false;   // pressed to the fret (not touching)
        bool released = false;  // let go, the finger still on it
        bool stoppedByDamp = false; // another string cannot lift this contact
        bool handResting = false; // free, under the hand that let a note go
        double bend = 1.0;      // finger bend and vibrato, pitch ratio
        double wheelPull = 0.0, wheelMotion = 0.0; // finger travel in semitones and its smoothed target
        bool slide = false;
        double rubNewtons = 0.0; // the finger's press as it slides or glides
        // Bend: the finger pushes the string up by bendSemitones over
        // bendLength samples from bendStart.
        double bendSemitones = 0.0;
        std::int64_t bendStart = 0, bendLength = 0;
        double slideFrom = 0.0, slideTo = 0.0;
        std::int64_t slideStart = 0, slideLength = 0;
        std::uint64_t order = 0;
        // Where a released note's finger rests on it.
        double restFret = 0.0;
        // When a hand stopped it: the fretting finger's release at the end
        // of its lift, the Damp hand, a muted stroke. -1 not stopped.
        std::int64_t stoppedAt = -1;
        double extraPressMetres = 0.0; // extra initial string stretch, relaxed after landing
        // The finger gliding along it to the next fret (lookahead).
        bool shifting = false;
        double shiftFrom = 0.0, shiftTo = 0.0;
        std::int64_t shiftStart = 0, shiftLength = 0;
        // The fingertip brushing off the string as it releases a note.
        bool releasing = false;
        double releaseAt = 0.0;
        std::int64_t releaseStart = 0, releaseLength = 0;
        // The note the fretting hand has gone ahead to, -1 none.
        int prepared = -1;
        std::int64_t preparedDue = 0;
        std::int64_t struckAt = -1;
        double vibratoFrom = 0.0;
        std::int64_t vibratoSettleStart = 0;
    };

    enum class EventKind : std::uint8_t
    {
        strike,
        liftTouch,
        leaveString,
        prepare,   // the fretting hand reads the notes due at `due`
        shift,     // a finger glides along the string to the next fret
        press,     // and presses the string down onto it
        letGo      // a chord's finger lets go when no strum came for it
    };
    struct Event
    {
        std::int64_t time = 0;
        EventKind kind = EventKind::strike;
        int string = 0;
        double fret = 0.0;
        double force = 0.0;
        double touchMetres = 0.0;
        double touchResistance = 0.0;
        double touchWidth = 0.0;
        bool pinch = false;
        bool fingerStroke = false; // a keyswitch cannot change a strum already in flight
        int harmonicPartial = 0; // natural harmonic partial (2..6), 0 otherwise
        double edge = 0.0;       // roll of the pick at the start of this stroke
        double pickOffset = 0.0; // the hand's wander this stroke
        std::int64_t due = 0;    // prepare: when the notes are picked
        double from = 0.0, to = 0.0; // shift: fingertip metres from the bridge
        std::int64_t length = 0;     // shift or press: samples
        double place = 1.0 / 3.0;    // press: where the fingertip lands
        double slideFrets = 0.0;     // strike: frets it slides after the pick, down below 0
        double bendSemitones = 0.0;  // strike: how far the finger bends it up
        double mutedTightness = 0.0;
        double strokeNoiseSeed = 0.0;
        double mutePressure = 0.0;
        double muteShift = 0.0;
    };

    // MIDI held back by the lookahead, in arrival order.
    enum class MidiKind : std::uint8_t
    {
        noteOn,
        noteOff,
        bend,
        wheel,
        pressure,
        pedal
    };
    struct Midi
    {
        std::int64_t time = 0;
        MidiKind kind = MidiKind::noteOn;
        int channel = 0;
        int note = 0;
        int velocity = 0;
        double value = 0.0;
        int string = -1;
        bool prepared = false;
    };

    struct Pending
    {
        int note = 0;
        int channel = 0;
        int velocity = 0;
        int string = -1;
    };

    double velocityForce(int velocity) const noexcept;
    double releaseSeconds(int stringIndex, double force, bool fingerStroke) const noexcept;
    double mutedStroke(double position, double pressure, double amount) noexcept;
    void startStroke() noexcept;
    bool playOnSoundingString(const Pending& p) noexcept;
    // The string of the latest line that reaches p's note, -1 none, and the
    // fret its finger is on or rests at. ringing: only a line the finger has
    // not stopped yet (StringState::stoppedAt).
    int lineFor(const Pending& p, bool ringing, double& fret) const noexcept;
    bool prepareHarmonic(const Pending& p, double force, Event& e) noexcept;
    // held: the strings a key holds through the stroke.
    // soloMask: the strings soloed when the notes are picked.
    // style: the articulation the notes are played with.
    bool descendingOrnament(const Pending& lead, Articulation initial, int start) const noexcept;
    void assign(const Pending* notes, int count, const std::array<bool, 6>& held,
                std::uint8_t soloMask, Articulation style, std::array<int, 6>& stringFor,
                std::uint8_t reserved, int afterLead = 0) const noexcept;
    void schedule(const Event& e) noexcept;
    void cancelEvents(int stringIndex, EventKind kind) noexcept;
    bool strikeQueued(int stringIndex) const noexcept;
    bool queue(const Midi& m) noexcept;
    void dispatch(const Midi& m) noexcept;
    void playNoteOn(int channel, int note, int velocity, int stringIndex) noexcept;
    void playNoteOff(int channel, int note) noexcept;
    void playPitchBend(int channel, double position) noexcept;
    double armPosition() const noexcept;
    void playSustain(bool down) noexcept;
    void prepareNotes(std::int64_t due) noexcept;
    void unprepare() noexcept;
    void runEvent(const Event& e) noexcept;
    void stopRub(int stringIndex) noexcept;
    void release(int stringIndex) noexcept;
    void liftRestingHand() noexcept;
    void dampStrings(bool down) noexcept;
    bool nextTiltOpposed() noexcept;
    static constexpr std::uint32_t tiltSeed = 0x9E3779B9u;
    double nextScatter() noexcept;
    double strokeForce(int velocity) noexcept;
    static constexpr std::uint32_t scatterSeed = 0x85EBCA6Bu;
    static constexpr std::uint32_t wobbleSeed = 0xC2B2AE35u;
    static constexpr std::uint32_t pressSeed = 0x165667B1u;
    static constexpr std::uint32_t fretHandSeed = 0xD3A2646Cu;
    // The fretting hand's scatter (StratPerformer.cpp): where a finger lands
    // behind its fret, how fast it lands and how hard it rubs, and how it
    // lifts; as the controls put them on the first stroke after a reset.
    double nextPlace() noexcept;
    double handScale(double logSpread) noexcept;
    double rubForce(int stringIndex, double newtons) noexcept;
    void pressForAttack(int stringIndex, double force) noexcept;
    std::uint32_t playerHand = 0xA511E9B3u;
    // The palm as the Palm mute key, the mod wheel and this stroke's
    // pressure off the Palm control (palmOffset) put it.
    void updateTimingScale() noexcept;
    double timingDurationScale() const noexcept;
    double slideTimingScale() const noexcept;
    double bendTimingScale() const noexcept;
    double vibratoRateHz() const noexcept;
    double vibratoDelayScaledSeconds() const noexcept;
    double effectiveStrumSeconds(double baseSeconds, double velocity) const noexcept;
    void applyPalm() noexcept;
    void setTouchDamper(int s, double metres, double resistance,
                        double width = 0.0, double rampSeconds = 0.0) noexcept;
    bool controlUpdateIdle() const noexcept;
    void controlUpdate() noexcept;
    // micOut, where given, takes the microphone over the strings, pascals.
    void renderRawJack(float* jackOut, int samples, bool includeRigFloor, float* micOut,
                       StratEngine::CoilBuffers coils) noexcept;
    void syncDoublePartnerState() noexcept;
    // Adds each side's microphone to the rig's output by its level: in Double,
    // each guitar's microphone on that guitar's side.
    void routeMic(const float* micLeft, const float* micRight, int samples) noexcept;
    void addMic(float* left, float* right, int samples) noexcept;

    bool isDoublePartner = false;
    std::unique_ptr<StratPerformer> doublePartner;
    std::array<float, 64> partnerBuf {};
    // The microphone over the strings, this guitar's and the double's, and
    // each held back by the amp's own delay (StratAmp::delaySamples) so it
    // lines up with what the amp sends. Tap, level and polarity glide over
    // 10 ms, as the amp's mixes do.
    // Pascals to volts on the jack's scale (ours): the microphone alone reads
    // on Reason's meter as the jack alone does at the defaults, -15.5 VU
    // (ElectryStratLevels --mic-level 1 --mic-alone). The neck and body,
    // which radiate into it from 3.6.0, made it 29 dB louder than the
    // strings alone did (89.5 V/Pa before).
    static constexpr double micVoltsPerPascal = 3.05;
    static constexpr int micDelaySize = 64;
    std::array<float, 64> micBuf {};
    std::array<float, 64> partnerMicBuf {};
    protocodus::dsp::filters::LazyRing<protocodus::dsp::math::Float2, micDelaySize> micDelay {};
    int micTap = 0, micNextTap = 0;
    double micTapMix = 0.0;
    struct MicBus
    {
        std::array<float, 64> amp {}, cab {};
        std::array<double, 64> direct {};
        StratAmp::Sends sends() const noexcept { return {amp.data(), cab.data()}; }
    };
    MicBus micL, micR;
    protocodus::dsp::rigs::AmpStage::RoomSend micRoom;
    double micAmpNow = 0.0, micCabNow = 0.0, micRoomNow = 0.0;
    double micLevelNow = 0.0;
    double micSignNow = 1.0;
    double micStep = 1.0;
    bool micRan = false;
    std::unique_ptr<StratEngine> guitar;
    StratControls current;
    bool reqDoubleMode = false;
    bool reqAmpDoubleMode = false;
    double tempoBpm = 120.0;
    // The main wheel bends the last struck string rather than moving an arm.
    bool fingerWheel() const noexcept
    {
        return current.fingerBendWheel || !guitar->allowsPullUp(current.circuit.guitar);
    }
    double sampleRate = 48000.0;
    double wheelAlpha = 0.35;
    double cachedTimingScale = 1.0;
    double masterTuneCents = 0.0;
    double cachedOutputDecibels = -9999.0;
    double outputGain = 1.0;
    double outputGainCurrent = 1.0;
    double outputGainAlpha = 1.0;
    StratAmp amp;
    protocodus::OutputStage<2> limiter;
    std::array<protocodus::dsp::control::SourceSwitch, 2> takeSwitch;
    int switchFadeSamples = 0;
    void finishFrame(std::array<float, 2>& frame) noexcept;
    struct TouchDamper
    {
        double metres = 0.0;
        double resistance = 0.0;
        double width = 0.0;
    };
    std::array<TouchDamper, StratEngine::stringCount> touchDamper {};
    bool palmDamperActive = true;
    double cachedPalmEngage = -1.0, cachedPalmFirm = -1.0, cachedPalmPressure = -1.0;
    double cachedPalmShift = 0.0, cachedPalmResScale = 1.0;
    std::array<double, StratEngine::stringCount> palmRestCache {};
    std::array<double, StratEngine::stringCount> palmPlainLogRatio {};
    double rigHumSin = 0.0, rigHumCos = 1.0, rigHumStepSin = 0.0, rigHumStepCos = 1.0;
    Articulation latched = Articulation::sustain;
    Stroke strokes = Stroke::alternate;
    bool damping = false;
    bool fingers = false; // plucking with the fingers, not the pick
    std::uint8_t solo = 0;

    std::array<StringState, StratEngine::stringCount> strings {};
    std::array<double, 16> channelBend {};
    // The arm, followed between channel 1's bend messages (playPitchBend).
    int lastPickedString = -1;
    double mainWheelPosition = 0.0;
    double pullRise = 1.0, pullRelease = 1.0;
    double armFrom = 0.0, armTo = 0.0, armNow = 0.0;
    std::int64_t armStart = 0, armLength = 0;
    std::int64_t lastArmMessage = -1;
    double wheel = 0.0;        // the mod wheel, 0 to 1
    double wheelTarget = 0.0;
    double palmOffset = 0.0;   // this stroke's palm pressure off the Palm control
    double vibratoDepth = 0.0;
    double vibratoTarget = 0.0;
    double vibratoPhase = 0.0;
    double vibratoCycleHz = 0.0;   // this cycle's rate and depth
    double vibratoCycleDepth = 1.0;
    std::int64_t vibratoHold = 0;  // samples before the hand starts to rock
    protocodus::dsp::math::Random wobble { wobbleSeed }; // the rocking hand's scatter
    void startVibrato() noexcept;
    bool pedal = false;
    double hand = 2.0;
    std::int64_t lastHandMoveAt = -1000000;
    bool lastWasOpen = false;
    std::uint32_t rigNoiseState = 0x5A17C3E1u;
    double rigHumPhase = 0.0;
    double rigHumStep = 60.0 / 48000.0;
    double rigHissRateScale = 1.0;
    float rigFloorEnv = 0.0f;
    int rigHoldSamples = 0;
    int rigHoldTarget = 40800;
    float rigPinkState = 0.0f;
    float rigPinkPole = 0.0f;
    float rigAttackAlpha = 0.0f;
    float rigReleaseStep = 0.0f;
    float rigHumScale = 0.0f;
    float rigHissScale = 0.0f;
    bool rigEmitFloor = false;
    int lastStrokeString = -1;
    int lastStrokeCount = 0;
    bool nextStrokeUp = false;
    std::uint32_t tilt = tiltSeed; // the picking hand's tilt from stroke to stroke
    static constexpr std::uint32_t strokeTextureSeed = 0x7F4A7C15u;
    std::uint32_t strokeTexture = strokeTextureSeed;
    protocodus::dsp::math::Random scatter { scatterSeed }; // and its place and push
    protocodus::dsp::math::Random press { pressSeed };     // and the palm's from stroke to stroke
    protocodus::dsp::math::Random fretHand { fretHandSeed }; // and the fretting hand's
    // Wrist position and roll are shared by all strings in a muted stroke.
    double heel = 0.0, roll = 0.0;
    double mutedTightness = 0.0;
    int mutedStreak = 0;
    double palmPositionOffset = 0.0;
    double palmResOffset = 0.0;
    double mutePressureOffset = 0.0;
    double muteShiftOffset = 0.0;
    bool lastMutedPick = false;
    double strokePick = 0.0;    // this stroke's pick offset from the control
    bool steadyStroke = true;   // the first stroke after a reset
    std::int64_t lastStroke = -1000000;
    // The strokes of one chord, played by hand or humanised a little apart
    // (chordWithinSeconds): when it began and the strings they struck.
    std::int64_t chordStart = -1000000;
    std::uint8_t chordStrings = 0;
    std::uint64_t orderCounter = 0;

    static constexpr int maxPending = 16;
    std::array<Pending, maxPending> pending {};
    int pendingCount = 0;

    static constexpr int maxEvents = 128;
    std::array<Event, maxEvents> events {};
    int eventCount = 0;

    static constexpr int maxMidi = 512;
    std::array<Midi, maxMidi> delayed {};
    int delayedHead = 0, delayedCount = 0;
    int latency = 0;

    // Double's late guitar (noteOn): how late it plays. An estimate, kept
    // short so the two guitars still read as one stroke (owner, 2026-12-11:
    // "very, very slightly").
    static constexpr double minLateSeconds = 0.001;
    static constexpr double maxLateSeconds = 0.005;
    std::uint32_t lateHand = 0x6C8E9CF5u;
    std::int64_t lateMoment = -1;
    bool lateIsPartner = false;
    int lateDraw = 0;
    int lateSamples = 0; // set by the master for the partner's next noteOn
    std::array<int, 128> noteLate {};

    std::int64_t now = 0;
};

} // namespace electry
