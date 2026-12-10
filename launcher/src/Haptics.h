#pragma once
// Controller haptics: effect recipes, a rumble mixer, and DualSense adaptive
// trigger effects. Pure logic: no SDL, no engine headers, so the unit tests
// cover it directly. CGamepad owns the device side.
//
// One recipe format serves every output. A recipe is a list of layers (click,
// tone, noise), each with a frequency, an envelope, a strength, a delay and a
// left/right pan. The rumble mixer plays a recipe on a pad's two rumble
// strengths: layers at or below 70 Hz drive the low (heavy, left grip)
// strength, layers at or above 180 Hz the high (light, right grip) one, and
// layers between split across both. The
// waveform mixer renders the same recipes as actuator waveforms for HD haptics,
// so callers name a recipe once and the output decides how it plays.
//
// The layer model and several starting values follow the haptic recipes in
// OldKrab/rdr2-dualsense (MIT license).

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Haptics
{
    // ---- Recipes -----------------------------------------------------------

    enum class ELayer { Click, Tone, Noise };

    struct SLayer
    {
        ELayer eType     = ELayer::Tone;
        float  fHz       = 100.0f; //click and tone frequency; a noise band's low edge
        float  fToHz     = 0.0f;   //tone sweep target; a noise band's high edge; 0 = unused
        float  fCycles   = 1.0f;   //click length in cycles
        float  fAttackMs = 1.0f;   //tone and noise: linear rise
        float  fHoldMs   = 0.0f;   //tone and noise: full level between the rise and the decay
        float  fDecayMs  = 20.0f;  //tone and noise: exponential time constant after the hold
        float  fAmp      = 1.0f;   //0..1
        float  fPan      = 0.0f;   //-1 = left grip, +1 = right grip
        float  fDelayMs  = 0.0f;
        // Waveform output only; the rumble mixer ignores these.
        int    iShape       = 0;    //click and tone: 0 sine, 1 triangle, 2 square, 3 stepped noise (a random level each half cycle)
        float  fLfoHz       = 0.0f; //level modulator rate; also the jitter's rate (25 Hz when 0)
        float  fLfoDepth    = 0.0f; //0..1: how far the modulator dips the level
        float  fJitter      = 0.0f; //0..1: a random level per modulator period, from 1-j to 1
        float  fSpread      = 1.0f; //-1..1: how much of the voice's pan the layer follows; -1 mirrors it
        float  fMinStrength = 0.0f; //the layer plays only when the cue's strength is at least this
        int    nGrains      = 1;    //click: how many copies scatter over fSpanMs, each a random pitch between fHz and fToHz
        float  fSpanMs      = 0.0f; //click: the time the grains scatter over
        int    iGlide       = 0;    //tone sweep: 0 glides toward the second frequency during the decay; 1 glides linearly over the rise and hold, then stays there
    };

    struct SRecipe
    {
        float fGain    = 1.0f;
        bool  bAmbient = false; //everyday texture: halved for a while after a combat recipe
        bool  bCombat  = false; //starts that window
        float fAlternate = 0.0f; //waveform output: each start goes to the other actuator, panned this far
        float fRef       = 1.0f; //waveform output: the strength at which a sample plays at its recorded level
        float fVaryPitch = 0.0f; //waveform output: each start shifts pitch by a random factor in 1-p..1+p (a sample also plays that much faster or slower)
        float fVaryLevel = 0.0f; //waveform output: each start scales level by a random factor in 1-l..1
        std::vector<SLayer> Layers;
    };

    // Text form, as written in the ini and typed at the console:
    //   "combat; click 260 a1 p0.5; tone 95>62 d26 a0.75; noise 180-420 d14 a0.35 @8"
    // Segments are separated by ';'. A segment is "ambient", "combat",
    // "gain <n>" or a layer: a type, a frequency (click "260", tone "95" or
    // "95>62", noise "180-420"), then any of a<amp> d<decay ms> k<attack ms>
    // h<hold ms> c<cycles> p<pan> @<delay ms>, and for waveform output
    // w<shape 0-3> l<modulator Hz> m<depth> j<jitter> s<spread> v<min strength>
    // g<glide 0-1, a sweeping tone only>.
    // Three more segments serve waveform output: "alternate <0..1>",
    // "ref <strength>" and "vary <pitch 0..0.5> <level 0..below 1>". Returns false and fills sErr on the first token it
    // can't read; *pOut is left untouched then.
    bool ParseRecipe(const wchar_t* pszText, SRecipe* pOut, std::wstring* psErr);

    // The built-in recipes, in the same text form. Index 0..BuiltinCount()-1.
    size_t BuiltinCount();
    const wchar_t* BuiltinName(size_t i);
    const wchar_t* BuiltinText(size_t i);

    // The HD versions of the built-ins, for waveform output: one per built-in
    // name (see the comment above kHDBuiltins). HDBuiltinText returns nullptr for an unknown name.
    size_t HDBuiltinCount();
    const wchar_t* HDBuiltinName(size_t i);
    const wchar_t* HDBuiltinText(const wchar_t* pszName);

    // ---- Samples -------------------------------------------------------------

    // A recorded haptic wave: interleaved frames, one or two channels (left
    // and right actuator), at 1000 to 384000 Hz.
    struct SSample
    {
        int iRate     = 48000;
        int iChannels = 1;
        std::vector<float> Data;
        size_t Frames() const { return iChannels > 0 ? Data.size() / static_cast<size_t>(iChannels) : 0; }
    };

    // Reads a RIFF/WAVE file held in memory: PCM 8, 16, 24 or 32 bit or
    // 32-bit float, plain or extensible, one or two channels, at least one
    // frame. Returns false and fills sErr otherwise; *pOut is left untouched.
    bool ParseWav(const void* pData, size_t nBytes, SSample* pOut, std::wstring* psErr);

    // One recorded take of a cue. A take with a minimum strength is a size:
    // a hit can be recorded in several sizes, and the cue's
    // strength (the damage) picks among them.
    struct STake
    {
        std::shared_ptr<const SSample> pSample;
        float fMinStrength = 0.0f;
    };
    using CSampleBank = std::map<std::wstring, std::vector<STake>>;

    // "<recipe>[@<min strength>][.<take>].wav", any case: "shot_pistol.wav",
    // "shot_pistol.2.wav", "hit_bullet@0.85.wav". The recipe comes back
    // lowercased. False for anything else.
    bool ParseSampleFileName(const std::wstring& sFile, std::wstring* psRecipe, float* pfMinStrength);

    // The take to play: among those with the largest minimum strength that
    // fStrength reaches (the smallest size when it reaches none), the one
    // uRandom picks, skipping iLast when another is there. SIZE_MAX when
    // there are no takes.
    size_t PickTake(const std::vector<STake>& Takes, float fStrength, std::uint32_t uRandom, size_t iLast);

    // ---- Rumble mixer ------------------------------------------------------

    struct SRumble
    {
        float fLow  = 0.0f; //0..1
        float fHigh = 0.0f; //0..1
    };

    constexpr float kLowBelowHz   = 70.0f;  //at or below: all low strength
    constexpr float kHighAboveHz  = 180.0f; //at or above: all high strength
    constexpr float kMinClickMs   = 14.0f;  //a rumble motor can't show less
    constexpr float kDuckMs       = 3000.0f;
    constexpr float kDuckFactor   = 0.5f;
    constexpr size_t kMaxVoices   = 12;
    constexpr int    kMaxGrains   = 32; //the most copies one grained click scatters

    // Level of one layer tMs after its recipe started, before strength, gain
    // and pan. Sets *pbDone once the layer will stay silent.
    float LayerLevel(const SLayer& Layer, float tMs, bool* pbDone);

    // Share of a layer that goes to the low strength, 0..1.
    float LayerLowShare(const SLayer& Layer);

    class CMixer
    {
    public:
        void Start(const SRecipe& Recipe, float fStrength, float fPan, double dNowMs);
        SRumble Evaluate(double dNowMs); //retires finished voices
        bool IsIdle() const { return m_Voices.empty(); }
        size_t VoiceCount() const { return m_Voices.size(); }
        void Clear();

    private:
        struct SVoice
        {
            SRecipe Recipe;
            float   fStrength;
            float   fPan;
            double  dStartMs;
        };
        std::vector<SVoice> m_Voices;
        double m_dDuckUntilMs = 0.0;
    };

    // The recipe with every layer held back fDelayMs more, 0 to 1000 ms. A cue
    // that follows a sound on the TV (a footstep) starts this late so it lands
    // with the sound, which the TV's audio path delays; either mixer plays it.
    SRecipe Delayed(const SRecipe& Recipe, float fDelayMs);
    // A click with grains (n) becomes that many clicks, scattered at random over
    // its span (t), each a random pitch in its range and a random level from
    // 1-j to 1: loose ground is many small impacts, not one. Other layers pass
    // through. The waveform mixer does this at each start, so no two steps match.
    SRecipe Granulated(const SRecipe& Recipe, std::uint32_t& uSeed);

    // ---- Waveform mixer (HD haptics) -----------------------------------------

    // Level of one layer tMs after its recipe started, as a waveform plays it.
    // The same envelope as LayerLevel, except that a click lasts its true
    // length (cycles / frequency) instead of the rumble motor's minimum.
    float WaveLevel(const SLayer& Layer, float tMs, bool* pbDone);

    // Renders recipes as actuator waveforms, one sample at a time, for the
    // DualSense's haptic audio channels. Layers sound as written: a click is a
    // burst of cycles, a tone a wave whose pitch glides from its first
    // frequency toward its second with the decay, a noise layer band-passed
    // white noise; a click or tone takes the layer's shape, and any layer its
    // modulator and jitter. Pan weights the two actuators: centre drives both
    // fully, -1 only the left, +1 only the right. Shares the rumble mixer's
    // voice cap, ambient ducking after combat recipes, and soft clip (kept
    // symmetric). A sample voice plays a recorded wave instead of layers,
    // taking its recipe's flags, alternation and ref.
    class CWaveMixer
    {
    public:
        explicit CWaveMixer(int iRate = 48000);
        int Rate() const { return m_iRate; }
        // Both start at the next rendered sample. fStrength is the cue's own
        // strength, which layer gates compare against; fGain is the output's
        // level setting on top of it.
        void Start(const SRecipe& Recipe, float fStrength, float fPan, float fGain = 1.0f);
        // fDelayMs holds a recorded wave back, up to a second; a recipe is held
        // back by starting Delayed(Recipe, ms) instead.
        void StartSample(const std::shared_ptr<const SSample>& pSample, const SRecipe& Recipe,
                         float fStrength, float fPan, float fGain = 1.0f, float fDelayMs = 0.0f);
        void Render(float* pLeft, float* pRight, size_t nFrames); //overwrites both buffers
        bool IsIdle() const { return m_Voices.empty(); }
        size_t VoiceCount() const { return m_Voices.size(); }
        void Clear();

    private:
        struct SBiquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
            float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            float Run(float x);
        };
        struct SLayerState
        {
            double       dPhase = 0.0;
            std::array<SBiquad, 4> Band; //noise: two high-passes at the band's low edge, two low-passes at its high edge
            float        fNoiseGain = 1.0f;
            std::uint32_t uSeed = 1;
            float        fStep = 0.0f;   //stepped noise: the level of the current half cycle
            int          iHalf = -1;     //stepped noise: which half cycle that level belongs to
            std::uint32_t uJitterSeed = 1;
            std::int64_t iJitterCycle = -1;
            float        fJitterFrom = 1.0f;
            float        fJitterTo = 1.0f;
        };
        struct SVoice
        {
            SRecipe Recipe;
            float   fStrength = 1.0f;
            float   fGain = 1.0f;
            float   fPan = 0.0f;
            std::uint64_t iStart = 0;
            std::vector<SLayerState> States;
            std::shared_ptr<const SSample> pSample; //a sample voice plays this instead of the layers
            double  dPos = 0.0;  //sample frames played
            double  dStep = 1.0; //sample frames per output frame
            size_t  nWait = 0;   //output frames of silence before a sample voice starts
            float   fPitch = 1.0f; //this start's pitch factor from the recipe's vary
        };
        bool Admit(const SRecipe& Recipe, float fStrength, float fPan, float fGain, SVoice* pVoice);
        int m_iRate;
        std::uint64_t m_iSample = 0;
        std::uint64_t m_iDuckUntil = 0;
        std::uint32_t m_uSeedNext = 0x9E3779B9u;
        bool m_bAlternateRight = false;
        std::vector<SVoice> m_Voices;
    };

    // Game sounds for the pad's own speaker (channels 1 and 2 of its audio
    // device): each plays at its own pitch, resampled to the output rate, a
    // mono sound on both channels. A looped sound holds a slot until stopped
    // or replaced; the sum is clamped to full scale. A delay holds a sound
    // silent for that long first, counted in output frames, so the pad can
    // wait for the TV's slower audio path.
    class CSpeakerMixer
    {
    public:
        explicit CSpeakerMixer(int iRate = 48000) : m_iRate(iRate) {}
        void Play(const std::shared_ptr<const SSample>& pSample, float fVolume, float fPitch = 1.0f, float fDelayMs = 0.0f);
        void Loop(int iSlot, const std::shared_ptr<const SSample>& pSample, float fVolume, float fDelayMs = 0.0f);
        void Stop(int iSlot);
        void Render(float* pLeft, float* pRight, size_t nFrames); //overwrites both buffers
        bool IsIdle() const { return m_Voices.empty(); }
        void Clear() { m_Voices.clear(); }

    private:
        struct SVoice
        {
            std::shared_ptr<const SSample> pSample;
            float  fVolume = 1.0f;
            int    iSlot = 0;     //0: plays once
            double dPos = 0.0;
            double dStep = 1.0;
            size_t nWait = 0;     //output frames of silence before it starts
        };
        void Add(int iSlot, const std::shared_ptr<const SSample>& pSample, float fVolume, float fPitch, float fDelayMs);
        int m_iRate;
        std::vector<SVoice> m_Voices;
    };

    // ---- Adaptive triggers -------------------------------------------------

    constexpr size_t kTriggerBlock  = 11;
    constexpr size_t kEffectsPacket = 47; //SDL's DS5EffectsState_t

    struct STrigger
    {
        std::array<std::uint8_t, kTriggerBlock> Block;
        int iFireRaw; //trigger pull, 0..255, at which the game should see a press; -1 = no override
    };

    STrigger TriggerOff();
    STrigger TriggerFeedback(int iPosition, int iStrength);
    STrigger TriggerWeapon(int iStart, int iEnd, int iStrength);
    STrigger TriggerVibration(int iPosition, int iAmplitude, int iFrequencyHz);

    // A resistance level (0 free, 1..8) for each of the ten zones. Modelled on
    // the RDR2 DualSense mod's guns: a wall that rises and then drops to free
    // is the break, and the fire point sits where that drop starts. A curve
    // that never drops back to free has no fire point.
    STrigger TriggerCurve(const std::array<int, 10>& Levels);

    // Trigger pull (0..255) where a zone begins, assuming the ten zones are
    // spread evenly across the travel. Real pads aren't exactly linear; the
    // RDR2 mod calibrates per pad, and "fire <n>" overrides the result.
    int ZoneStartRaw(int iZone);

    // Text form: "off", "feedback <pos 0-9> <strength 0-8>",
    // "weapon <start 2-7> <end 3-8> <strength 0-8>",
    // "vibration <pos 0-9> <amplitude 0-8> <hz 1-255>",
    // "curve <ten levels 0-8>", each optionally followed by "fire <0-255>".
    // Zones run 0 (rest) to 9 (full pull). fStrengthScale (0..1) scales the
    // strength, amplitude or levels; 0 gives "off". Weapon and curve effects
    // without "fire" get a fire point at their break.
    bool ParseTrigger(const wchar_t* pszText, float fStrengthScale, STrigger* pOut, std::wstring* psErr);

    // A trigger kick: after a shot, the trigger vibrates at iHz while its
    // strength follows Steps, one entry every iStepMs, then the
    // trigger's resting effect returns.
    struct SKick
    {
        int iHz = 0;
        int iStepMs = 0;
        std::vector<int> Steps; //1..8 each
    };

    // Text form: "<hz 1-255> <step ms 1-200> <strength 1-8> [<strength> ...]",
    // at most 16 steps. *pOut is untouched on failure.
    bool ParseKick(const wchar_t* pszText, SKick* pOut, std::wstring* psErr);

    // Vibration strength (1..8) of a kick dElapsedMs after it started, scaled by
    // fScale (0..1); -1 once the kick is over or when fScale is 0.
    int KickLevelAt(const SKick& Kick, double dElapsedMs, float fScale);

    // DXController's default TriggerThreshold: the pull at which the game sees
    // a press when the trigger effect sets no fire point of its own.
    constexpr int kDefaultFireRaw = 30;

    // The pull (0..255) at which a trigger with this effect fires.
    int FiringPoint(const STrigger& Trigger);

    // How a weapon answers a held trigger, for trying trigger effects outside
    // the game: a shot when the pull crosses iFireRaw, another every iEveryMs
    // while it stays there (DeusExWeapon.Finish refires a held trigger; 0
    // fires once per pull), and after each shot the kick, or for an automatic
    // (iAutoHz > 0) a buzz at its rate of fire for as long as it is held.
    struct SFiring
    {
        int iFireRaw = kDefaultFireRaw;
        int iEveryMs = 0;
        int iAutoHz = 0;
        bool bKick = false;
        SKick Kick;
    };

    struct SFiringStep;

    class CFiring
    {
    public:
        enum class EFeel { Rest, Kick, Buzz };

        explicit CFiring(const SFiring& Spec) : m_Spec(Spec) {}

        // Takes the pull now and returns what the trigger should feel like.
        SFiringStep Step(int iPull, double dNowMs);
        int Shots() const { return m_iShots; }

    private:
        SFiring m_Spec;
        bool m_bDown = false;
        double m_dNextShot = 0.0;
        double m_dKickStart = -1.0;
        int m_iShots = 0;
    };

    struct SFiringStep
    {
        CFiring::EFeel eFeel = CFiring::EFeel::Rest;
        int iLevel = 0;      //the kick's vibration strength, 1..8, when eFeel is Kick
        bool bShot = false;  //a shot fired on this step
    };

    // The DualSense effects packet that sets one or both trigger effects and
    // nothing else. Pass nullptr to leave a trigger as it is.
    std::array<std::uint8_t, kEffectsPacket> BuildTriggerPacket(const STrigger* pRight, const STrigger* pLeft);

    // The DualSense effects packet that turns its built-in speaker on: speaker
    // volume (0..255; Linux's hid-playstation uses 0x64), the output path set to
    // the speaker (which plays the right channel), and the speaker preamp at
    // +6 dB, as hid-playstation sets them when no headset is plugged in. Every
    // other field is left as it is. The pad keeps these until it is unplugged.
    std::array<std::uint8_t, kEffectsPacket> BuildSpeakerPacket(int iVolume);

    // Rumble strengths as SDL takes them.
    std::uint16_t ToRumble16(float f01);
}
