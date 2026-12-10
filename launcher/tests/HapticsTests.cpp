#include "doctest.h"
#include "Haptics.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using namespace Haptics;

    SRecipe Parse(const wchar_t* const psz)
    {
        SRecipe Recipe;
        std::wstring sErr;
        const bool bOk = ParseRecipe(psz, &Recipe, &sErr);
        REQUIRE_MESSAGE(bOk, "recipe should parse");
        return Recipe;
    }

    bool Rejects(const wchar_t* const psz)
    {
        SRecipe Recipe;
        Recipe.fGain = 77.0f;
        std::wstring sErr;
        const bool bOk = ParseRecipe(psz, &Recipe, &sErr);
        //A rejected recipe leaves the output untouched and says why.
        return !bOk && Recipe.fGain == 77.0f && !sErr.empty();
    }

    doctest::Approx Near(const double d) { return doctest::Approx(d).epsilon(0.001); }
}

TEST_CASE("every built-in recipe parses and has a name")
{
    REQUIRE(BuiltinCount() > 0);
    for (size_t i = 0; i < BuiltinCount(); ++i)
    {
        SRecipe Recipe;
        std::wstring sErr;
        CAPTURE(i);
        CHECK(std::wstring(BuiltinName(i)).size() > 0);
        CHECK(ParseRecipe(BuiltinText(i), &Recipe, &sErr));
        CHECK(sErr.empty());
        CHECK(!Recipe.Layers.empty());
    }
    CHECK(std::wstring(BuiltinName(BuiltinCount())).empty());
}

TEST_CASE("built-in recipe names are unique")
{
    for (size_t i = 0; i < BuiltinCount(); ++i)
    {
        for (size_t j = i + 1; j < BuiltinCount(); ++j)
        {
            CHECK(std::wstring(BuiltinName(i)) != std::wstring(BuiltinName(j)));
        }
    }
}

TEST_CASE("ParseRecipe reads each layer type, its parameters and the flags")
{
    const SRecipe R = Parse(L"Combat; click 260 a0.9 p0.5 c2; tone 95>62 d26 k3 @8; NOISE 180-420 d14 a0.35; gain 0.5");
    CHECK(R.bCombat);
    CHECK(!R.bAmbient);
    CHECK(R.fGain == Near(0.5));
    REQUIRE(R.Layers.size() == 3);

    CHECK(R.Layers[0].eType == ELayer::Click);
    CHECK(R.Layers[0].fHz == Near(260));
    CHECK(R.Layers[0].fAmp == Near(0.9));
    CHECK(R.Layers[0].fPan == Near(0.5));
    CHECK(R.Layers[0].fCycles == Near(2));

    CHECK(R.Layers[1].eType == ELayer::Tone);
    CHECK(R.Layers[1].fHz == Near(95));
    CHECK(R.Layers[1].fToHz == Near(62));
    CHECK(R.Layers[1].fDecayMs == Near(26));
    CHECK(R.Layers[1].fAttackMs == Near(3));
    CHECK(R.Layers[1].fDelayMs == Near(8));

    CHECK(R.Layers[2].eType == ELayer::Noise);
    CHECK(R.Layers[2].fHz == Near(180));
    CHECK(R.Layers[2].fToHz == Near(420));

    CHECK(Parse(L"ambient; tone 60").bAmbient);
    CHECK(Parse(L"tone 60 p-0.5").Layers[0].fPan == Near(-0.5));
}

TEST_CASE("ParseRecipe clamps out-of-range parameters instead of rejecting them")
{
    const SRecipe R = Parse(L"tone 60 a5 p-3 d0 k-4");
    CHECK(R.Layers[0].fAmp == Near(1.0));
    CHECK(R.Layers[0].fPan == Near(-1.0));
    CHECK(R.Layers[0].fDecayMs == Near(1.0));
    CHECK(R.Layers[0].fAttackMs == Near(0.0));
}

TEST_CASE("ParseRecipe rejects what it can't read and leaves the output alone")
{
    CHECK(Rejects(L""));
    CHECK(Rejects(L"ambient"));              //flags alone make no sound
    CHECK(Rejects(L"buzz 100"));             //unknown layer
    CHECK(Rejects(L"tone"));                 //no frequency
    CHECK(Rejects(L"tone abc"));
    CHECK(Rejects(L"tone 0"));               //below range
    CHECK(Rejects(L"tone 5000"));            //above range
    CHECK(Rejects(L"click 200>100"));        //a click doesn't sweep
    CHECK(Rejects(L"noise 300"));            //needs a band
    CHECK(Rejects(L"noise 420-180"));        //band upside down
    CHECK(Rejects(L"tone 60 x3"));           //unknown parameter
    CHECK(Rejects(L"tone 60 a"));            //parameter with no value
    CHECK(Rejects(L"tone 60 azz"));
    CHECK(Rejects(L"gain"));
    CHECK(Rejects(L"gain 1 2"));
    CHECK(Rejects(L"tone 60; tone"));        //a later bad segment fails the whole recipe
    SRecipe Recipe;
    CHECK(!ParseRecipe(nullptr, &Recipe, nullptr));
    CHECK(!ParseRecipe(L"tone 60", nullptr, nullptr));
}

TEST_CASE("LayerLevel: a click holds its level for at least the minimum length, then ends")
{
    SLayer Click;
    Click.eType = ELayer::Click;
    Click.fHz = 300.0f;   //one cycle is 3.3 ms, under the minimum
    Click.fAmp = 0.8f;
    bool bDone = true;
    CHECK(LayerLevel(Click, 0.0f, &bDone) == Near(0.8));
    CHECK(!bDone);
    CHECK(LayerLevel(Click, kMinClickMs, &bDone) == Near(0.8));
    CHECK(!bDone);
    CHECK(LayerLevel(Click, kMinClickMs + 0.5f, &bDone) == Near(0.0));
    CHECK(bDone);

    Click.fHz = 20.0f;    //one cycle is 50 ms, over the minimum
    CHECK(LayerLevel(Click, 49.0f, &bDone) == Near(0.8));
    CHECK(!bDone);
    CHECK(LayerLevel(Click, 51.0f, &bDone) == Near(0.0));
    CHECK(bDone);
}

TEST_CASE("LayerLevel: a tone rises linearly, decays exponentially and ends below 2 percent")
{
    SLayer Tone;
    Tone.eType = ELayer::Tone;
    Tone.fAttackMs = 10.0f;
    Tone.fDecayMs = 20.0f;
    Tone.fAmp = 1.0f;
    bool bDone = true;
    CHECK(LayerLevel(Tone, 5.0f, &bDone) == Near(0.5));
    CHECK(!bDone);
    CHECK(LayerLevel(Tone, 10.0f, &bDone) == Near(1.0));
    CHECK(LayerLevel(Tone, 30.0f, &bDone) == Near(std::exp(-1.0)));
    CHECK(!bDone);
    //exp(-t/20) < 0.02 once t > 78.2 ms past the rise
    CHECK(LayerLevel(Tone, 10.0f + 78.0f, &bDone) > 0.0f);
    CHECK(!bDone);
    CHECK(LayerLevel(Tone, 10.0f + 79.0f, &bDone) == Near(0.0));
    CHECK(bDone);
}

TEST_CASE("LayerLevel: a delayed layer is silent but not finished before its delay")
{
    SLayer Tone;
    Tone.eType = ELayer::Tone;
    Tone.fDelayMs = 100.0f;
    Tone.fAttackMs = 0.0f;
    bool bDone = true;
    CHECK(LayerLevel(Tone, 50.0f, &bDone) == Near(0.0));
    CHECK(!bDone);
    CHECK(LayerLevel(Tone, 100.0f, &bDone) == Near(1.0));
    CHECK(LayerLevel(Tone, 100.0f, nullptr) == Near(1.0)); //the done flag is optional
}

TEST_CASE("LayerLowShare crosses from the low strength to the high one between the two corner frequencies")
{
    SLayer Layer;
    Layer.eType = ELayer::Tone;
    Layer.fHz = 40.0f;
    CHECK(LayerLowShare(Layer) == Near(1.0));
    Layer.fHz = kLowBelowHz;
    CHECK(LayerLowShare(Layer) == Near(1.0));
    Layer.fHz = 0.5f * (kLowBelowHz + kHighAboveHz);
    CHECK(LayerLowShare(Layer) == Near(0.5));
    Layer.fHz = kHighAboveHz;
    CHECK(LayerLowShare(Layer) == Near(0.0));
    Layer.fHz = 400.0f;
    CHECK(LayerLowShare(Layer) == Near(0.0));

    //A sweep is placed by the middle of its range, a noise band by its geometric centre.
    Layer.fHz = 100.0f;
    Layer.fToHz = 150.0f;
    CHECK(LayerLowShare(Layer) == Near((kHighAboveHz - 125.0) / (kHighAboveHz - kLowBelowHz)));
    Layer.eType = ELayer::Noise;
    Layer.fHz = 50.0f;
    Layer.fToHz = 200.0f; //centre 100
    CHECK(LayerLowShare(Layer) == Near((kHighAboveHz - 100.0) / (kHighAboveHz - kLowBelowHz)));
}

TEST_CASE("CMixer routes low layers to the low strength and high layers to the high one")
{
    CMixer Mixer;
    Mixer.Start(Parse(L"tone 50 k0 d1000 a0.5"), 1.0f, 0.0f, 0.0);
    SRumble R = Mixer.Evaluate(0.0);
    CHECK(R.fLow == Near(0.5));
    CHECK(R.fHigh == Near(0.0));

    Mixer.Clear();
    CHECK(Mixer.IsIdle());
    Mixer.Start(Parse(L"click 300 a0.4"), 1.0f, 0.0f, 0.0);
    R = Mixer.Evaluate(1.0);
    CHECK(R.fLow == Near(0.0));
    CHECK(R.fHigh == Near(0.4));
}

TEST_CASE("CMixer scales by strength and gain, and ignores a zero-strength start")
{
    CMixer Mixer;
    Mixer.Start(Parse(L"gain 0.5; tone 50 k0 d1000 a0.8"), 0.5f, 0.0f, 0.0);
    CHECK(Mixer.Evaluate(0.0).fLow == Near(0.2));

    Mixer.Clear();
    Mixer.Start(Parse(L"tone 50"), 0.0f, 0.0f, 0.0);
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CMixer pan moves energy toward the named side")
{
    const SRecipe Low = Parse(L"tone 50 k0 d1000 a0.5");
    CMixer Mixer;
    Mixer.Start(Low, 1.0f, 1.0f, 0.0); //hard right: 70% of the low energy moves to the high strength
    SRumble R = Mixer.Evaluate(0.0);
    CHECK(R.fLow == Near(0.15));
    CHECK(R.fHigh == Near(0.35));

    Mixer.Clear();
    Mixer.Start(Parse(L"click 300 a0.5"), 1.0f, -1.0f, 0.0); //hard left
    R = Mixer.Evaluate(1.0);
    CHECK(R.fLow == Near(0.35));
    CHECK(R.fHigh == Near(0.15));

    //A layer's own pan adds to the voice pan and the sum is clamped.
    Mixer.Clear();
    Mixer.Start(Parse(L"tone 50 k0 d1000 a0.5 p1"), 1.0f, 1.0f, 0.0);
    R = Mixer.Evaluate(0.0);
    CHECK(R.fLow == Near(0.15));
}

TEST_CASE("CMixer soft-clips a loud sum below full scale instead of wrapping or exceeding it")
{
    CMixer Mixer;
    const SRecipe Loud = Parse(L"tone 50 k0 d1000 a1");
    for (int i = 0; i < 6; ++i)
    {
        Mixer.Start(Loud, 1.0f, 0.0f, 0.0);
    }
    const SRumble R = Mixer.Evaluate(0.0);
    CHECK(R.fLow > 0.95f);
    CHECK(R.fLow <= 1.0f);
}

TEST_CASE("CMixer retires a voice once every layer has finished")
{
    CMixer Mixer;
    Mixer.Start(Parse(L"click 300; tone 60 k0 d10 @20"), 1.0f, 0.0f, 0.0);
    Mixer.Evaluate(16.0);  //the click is over, the delayed tone hasn't started
    CHECK(Mixer.VoiceCount() == 1);
    Mixer.Evaluate(30.0);
    CHECK(Mixer.VoiceCount() == 1);
    //tone: 20 ms delay + 10 ms * ln(50) = 59.1 ms
    Mixer.Evaluate(61.0);
    CHECK(Mixer.IsIdle());
    const SRumble R = Mixer.Evaluate(62.0);
    CHECK(R.fLow == Near(0.0));
    CHECK(R.fHigh == Near(0.0));
}

TEST_CASE("CMixer drops the oldest voice at the cap")
{
    CMixer Mixer;
    const SRecipe Long = Parse(L"tone 50 k0 d5000 a0.01");
    for (size_t i = 0; i < kMaxVoices + 5; ++i)
    {
        Mixer.Start(Long, 1.0f, 0.0f, static_cast<double>(i));
    }
    CHECK(Mixer.VoiceCount() == kMaxVoices);
}

TEST_CASE("CMixer halves ambient recipes for the duck window after a combat recipe, and only those")
{
    const SRecipe Step   = Parse(L"ambient; tone 50 k0 d5000 a0.4");
    const SRecipe Shot   = Parse(L"combat; click 300 a0.01");
    const SRecipe Plain  = Parse(L"tone 50 k0 d5000 a0.4");

    CMixer Mixer;
    Mixer.Start(Step, 1.0f, 0.0f, 0.0);
    CHECK(Mixer.Evaluate(0.0).fLow == Near(0.4));          //no combat yet
    Mixer.Start(Shot, 1.0f, 0.0f, 100.0);
    CHECK(Mixer.Evaluate(200.0).fLow == Near(0.2 * std::exp(-200.0 / 5000.0)));
    CHECK(Mixer.Evaluate(100.0 + kDuckMs + 1.0).fLow == Near(0.4 * std::exp(-(101.0 + kDuckMs) / 5000.0)));

    CMixer Other;
    Other.Start(Plain, 1.0f, 0.0f, 0.0);
    Other.Start(Shot, 1.0f, 0.0f, 0.0);
    CHECK(Other.Evaluate(200.0).fLow == Near(0.4 * std::exp(-200.0 / 5000.0))); //not ambient, not ducked

    Mixer.Clear();
    Mixer.Start(Step, 1.0f, 0.0f, 0.0);
    CHECK(Mixer.Evaluate(0.0).fLow == Near(0.4));          //Clear ends the window too
}

TEST_CASE("trigger blocks match the documented DualSense encodings")
{
    const STrigger Off = TriggerOff();
    CHECK(Off.Block[0] == 0x05);
    for (size_t i = 1; i < kTriggerBlock; ++i)
    {
        CHECK(Off.Block[i] == 0);
    }
    CHECK(Off.iFireRaw == -1);

    //feedback from zone 0 at strength 8: all ten zones active, level 7 in each 3-bit field
    const STrigger Fb = TriggerFeedback(0, 8);
    CHECK(Fb.Block[0] == 0x21);
    CHECK(Fb.Block[1] == 0xFF);
    CHECK(Fb.Block[2] == 0x03);
    CHECK(Fb.Block[3] == 0xFF);
    CHECK(Fb.Block[4] == 0xFF);
    CHECK(Fb.Block[5] == 0xFF);
    CHECK(Fb.Block[6] == 0x3F);
    CHECK(Fb.Block[7] == 0);
    CHECK(Fb.iFireRaw == -1);

    //feedback from zone 3 at strength 2: zones 3..9, level 1 in each
    const STrigger Fb2 = TriggerFeedback(3, 2);
    CHECK(Fb2.Block[1] == 0xF8);
    CHECK(Fb2.Block[2] == 0x03);
    //level 1 at bits 9,12,15,18,21,24,27 -> 0x09249200
    CHECK(Fb2.Block[3] == 0x00);
    CHECK(Fb2.Block[4] == 0x92);
    CHECK(Fb2.Block[5] == 0x24);
    CHECK(Fb2.Block[6] == 0x09);

    //weapon 2..4 at strength 8
    const STrigger Wp = TriggerWeapon(2, 4, 8);
    CHECK(Wp.Block[0] == 0x25);
    CHECK(Wp.Block[1] == 0x14);
    CHECK(Wp.Block[2] == 0x00);
    CHECK(Wp.Block[3] == 0x07);
    CHECK(Wp.Block[4] == 0);
    CHECK(Wp.iFireRaw == 4 * 26 + 6);

    //vibration from zone 9 at amplitude 8 and 40 Hz
    const STrigger Vb = TriggerVibration(9, 8, 40);
    CHECK(Vb.Block[0] == 0x26);
    CHECK(Vb.Block[1] == 0x00);
    CHECK(Vb.Block[2] == 0x02);
    CHECK(Vb.Block[3] == 0x00);
    CHECK(Vb.Block[6] == 0x38);
    CHECK(Vb.Block[9] == 40);
    CHECK(Vb.Block[10] == 0);
}

TEST_CASE("trigger builders clamp their inputs and fall back to off at zero strength")
{
    CHECK(TriggerFeedback(4, 0).Block[0] == 0x05);
    CHECK(TriggerWeapon(2, 4, 0).Block[0] == 0x05);
    CHECK(TriggerVibration(2, 0, 40).Block[0] == 0x05);
    CHECK(TriggerVibration(2, 5, 0).Block[0] == 0x05);

    CHECK(TriggerFeedback(-5, 99).Block == TriggerFeedback(0, 8).Block);
    CHECK(TriggerFeedback(50, 3).Block == TriggerFeedback(9, 3).Block);
    //weapon start is held to 2..7 and the end to one past the start..8
    CHECK(TriggerWeapon(0, 1, 4).Block == TriggerWeapon(2, 3, 4).Block);
    CHECK(TriggerWeapon(7, 99, 4).Block == TriggerWeapon(7, 8, 4).Block);
    CHECK(TriggerWeapon(9, 9, 4).Block == TriggerWeapon(7, 8, 4).Block);
    CHECK(TriggerVibration(2, 5, 999).Block[9] == 255);
}

TEST_CASE("ParseTrigger reads each effect, scales its strength and takes a fire point")
{
    STrigger T;
    std::wstring sErr;
    REQUIRE(ParseTrigger(L"off", 1.0f, &T, &sErr));
    CHECK(T.Block == TriggerOff().Block);

    REQUIRE(ParseTrigger(L"Feedback 3 6", 1.0f, &T, &sErr));
    CHECK(T.Block == TriggerFeedback(3, 6).Block);
    CHECK(T.iFireRaw == -1);

    REQUIRE(ParseTrigger(L"weapon 2 4 8", 1.0f, &T, &sErr));
    CHECK(T.Block == TriggerWeapon(2, 4, 8).Block);
    CHECK(T.iFireRaw == 110);

    REQUIRE(ParseTrigger(L"weapon 2 4 8 fire 90", 1.0f, &T, &sErr));
    CHECK(T.iFireRaw == 90);

    REQUIRE(ParseTrigger(L"vibration 1 6 30 fire 40", 1.0f, &T, &sErr));
    CHECK(T.Block == TriggerVibration(1, 6, 30).Block);
    CHECK(T.iFireRaw == 40);

    //strength scale: 8 * 0.5 = 4; a small scale never rounds a live effect down to nothing
    REQUIRE(ParseTrigger(L"feedback 3 8", 0.5f, &T, &sErr));
    CHECK(T.Block == TriggerFeedback(3, 4).Block);
    REQUIRE(ParseTrigger(L"feedback 3 2", 0.1f, &T, &sErr));
    CHECK(T.Block == TriggerFeedback(3, 1).Block);
    REQUIRE(ParseTrigger(L"weapon 2 4 8", 0.0f, &T, &sErr));
    CHECK(T.Block == TriggerOff().Block);
    //a scale above 1 doesn't push past the request
    REQUIRE(ParseTrigger(L"feedback 3 4", 3.0f, &T, &sErr));
    CHECK(T.Block == TriggerFeedback(3, 4).Block);
}

TEST_CASE("ParseTrigger rejects malformed text and leaves the output alone")
{
    STrigger T = TriggerFeedback(1, 1);
    const STrigger Before = T;
    std::wstring sErr;
    const wchar_t* const aBad[] =
    {
        L"", L"   ", L"squeeze 1 2", L"off 1", L"feedback 3", L"feedback 3 4 5", L"weapon 2 4",
        L"vibration 1 2", L"feedback a b", L"feedback 1.5 2", L"weapon 2 4 8 fire", L"weapon 2 4 8 fire 300",
        L"weapon 2 4 8 fire -1", L"fire 20", L"feedback 1 2 3 4",
    };
    for (const wchar_t* const psz : aBad)
    {
        sErr.clear();
        CAPTURE(std::wstring(psz).size());
        CHECK(!ParseTrigger(psz, 1.0f, &T, &sErr));
        CHECK(!sErr.empty());
        CHECK(T.Block == Before.Block);
    }
    CHECK(!ParseTrigger(nullptr, 1.0f, &T, nullptr));
    CHECK(!ParseTrigger(L"off", 1.0f, nullptr, nullptr));
}

TEST_CASE("BuildTriggerPacket sets only the requested trigger's enable bit and block")
{
    const STrigger Right = TriggerWeapon(2, 4, 8);
    const STrigger Left  = TriggerFeedback(3, 2);

    auto P = BuildTriggerPacket(&Right, nullptr);
    CHECK(P.size() == 47);
    CHECK(P[0] == 0x04);
    CHECK(P[10] == 0x25);
    CHECK(P[11] == 0x14);
    CHECK(P[13] == 0x07);
    CHECK(P[21] == 0x00); //left untouched
    //no rumble, light or audio field is set
    for (size_t i = 1; i < 10; ++i)  { CHECK(P[i] == 0); }
    for (size_t i = 32; i < 47; ++i) { CHECK(P[i] == 0); }

    P = BuildTriggerPacket(nullptr, &Left);
    CHECK(P[0] == 0x08);
    CHECK(P[10] == 0x00);
    CHECK(P[21] == 0x21);
    CHECK(P[22] == 0xF8);

    P = BuildTriggerPacket(&Right, &Left);
    CHECK(P[0] == 0x0C);
    CHECK(P[20] == 0x00); //the right block ends at offset 20
    CHECK(P[31] == 0x00); //the left block ends at offset 31

    P = BuildTriggerPacket(nullptr, nullptr);
    for (const std::uint8_t b : P) { CHECK(b == 0); }
}

TEST_CASE("ToRumble16 maps 0..1 onto SDL's range and clamps outside it")
{
    CHECK(ToRumble16(0.0f) == 0);
    CHECK(ToRumble16(1.0f) == 65535);
    CHECK(ToRumble16(0.5f) == 32768);
    CHECK(ToRumble16(-1.0f) == 0);
    CHECK(ToRumble16(9.0f) == 65535);
}

TEST_CASE("TriggerCurve packs one level per zone and puts the fire point at the break")
{
    //the RDR2 mod's self-loading pistol: a wall that rises and drops to free at zone 6
    const STrigger T = TriggerCurve({ 0, 1, 1, 2, 4, 6, 0, 0, 0, 0 });
    CHECK(T.Block[0] == 0x21);
    CHECK(T.Block[1] == 0x3E);    //zones 1-5 active
    CHECK(T.Block[2] == 0x00);
    //levels minus one, 3 bits per zone: 1<<9 | 3<<12 | 5<<15 = 0x2B200
    CHECK(T.Block[3] == 0x00);
    CHECK(T.Block[4] == 0xB2);
    CHECK(T.Block[5] == 0x02);
    CHECK(T.Block[6] == 0x00);
    CHECK(T.Block[7] == 0x00);
    CHECK(T.iFireRaw == ZoneStartRaw(6));
    CHECK(ZoneStartRaw(6) == 153);
}

TEST_CASE("TriggerCurve gives no fire point when the wall never drops, and is off when flat")
{
    const STrigger Ramp = TriggerCurve({ 1, 1, 1, 2, 2, 2, 2, 2, 2, 2 });  //a resting ramp, as on L2 when aiming
    CHECK(Ramp.Block[0] == 0x21);
    CHECK(Ramp.Block[1] == 0xFF);
    CHECK(Ramp.Block[2] == 0x03);
    CHECK(Ramp.iFireRaw == -1);
    CHECK(TriggerCurve({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }).Block == TriggerOff().Block);
}

TEST_CASE("ZoneStartRaw spreads ten zones across the trigger's 0..255 travel")
{
    CHECK(ZoneStartRaw(0) == 0);
    CHECK(ZoneStartRaw(5) == 128);
    CHECK(ZoneStartRaw(9) == 230);
    CHECK(ZoneStartRaw(-3) == 0);
    CHECK(ZoneStartRaw(12) == 230);
}

TEST_CASE("ParseTrigger reads a ten-zone curve, scales it and honours a fire override")
{
    STrigger T;
    std::wstring sErr;
    REQUIRE(ParseTrigger(L"curve 0 1 1 2 4 6 0 0 0 0", 1.0f, &T, &sErr));
    CHECK(T.Block == TriggerCurve({ 0, 1, 1, 2, 4, 6, 0, 0, 0, 0 }).Block);
    CHECK(T.iFireRaw == 153);

    //half strength: 1 stays 1 (a live zone never rounds to nothing), 2->1, 4->2, 6->3
    REQUIRE(ParseTrigger(L"curve 0 1 1 2 4 6 0 0 0 0", 0.5f, &T, &sErr));
    CHECK(T.Block == TriggerCurve({ 0, 1, 1, 1, 2, 3, 0, 0, 0, 0 }).Block);
    CHECK(T.iFireRaw == 153);    //strength doesn't move the break

    REQUIRE(ParseTrigger(L"curve 0 1 1 2 4 6 0 0 0 0 fire 140", 1.0f, &T, &sErr));
    CHECK(T.iFireRaw == 140);

    REQUIRE(ParseTrigger(L"curve 0 1 1 2 4 6 0 0 0 0", 0.0f, &T, &sErr));
    CHECK(T.Block == TriggerOff().Block);
    CHECK(T.iFireRaw == -1);
}

TEST_CASE("ParseTrigger rejects a curve without exactly ten levels from 0 to 8")
{
    STrigger T = TriggerOff();
    std::wstring sErr;
    for (const wchar_t* const psz : { L"curve", L"curve 0 1 2", L"curve 0 1 1 2 4 6 0 0 0 0 0",
                                      L"curve 0 1 1 2 4 9 0 0 0 0", L"curve 0 1 1 2 -1 6 0 0 0 0",
                                      L"curve 0 1 1 2 x 6 0 0 0 0" })
    {
        sErr.clear();
        CHECK(!ParseTrigger(psz, 1.0f, &T, &sErr));
        CHECK(!sErr.empty());
        CHECK(T.Block == TriggerOff().Block);
    }
}

TEST_CASE("ParseKick reads a frequency, a step length and the strength steps")
{
    SKick K;
    std::wstring sErr;
    REQUIRE(ParseKick(L"60 12 7 4 1", &K, &sErr));
    CHECK(K.iHz == 60);
    CHECK(K.iStepMs == 12);
    REQUIRE(K.Steps.size() == 3);
    CHECK(K.Steps[0] == 7);
    CHECK(K.Steps[2] == 1);

    for (const wchar_t* const psz : { L"", L"60", L"60 12", L"0 12 5", L"60 0 5", L"300 12 5", L"60 12 9",
                                      L"60 12 0", L"60 12 a", L"60 12 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1" })
    {
        SKick Bad;
        sErr.clear();
        CHECK(!ParseKick(psz, &Bad, &sErr));
        CHECK(!sErr.empty());
    }
}

TEST_CASE("KickLevelAt steps down at the step length, scales, and ends after the last step")
{
    SKick K;
    REQUIRE(ParseKick(L"60 12 7 4 1", &K, nullptr));
    CHECK(KickLevelAt(K, 0.0, 1.0f) == 7);
    CHECK(KickLevelAt(K, 11.9, 1.0f) == 7);
    CHECK(KickLevelAt(K, 12.0, 1.0f) == 4);
    CHECK(KickLevelAt(K, 35.9, 1.0f) == 1);
    CHECK(KickLevelAt(K, 36.0, 1.0f) == -1);
    CHECK(KickLevelAt(K, -5.0, 1.0f) == 7);    //clock jitter before the start reads as the start
    CHECK(KickLevelAt(K, 0.0, 0.5f) == 4);     //7 * 0.5 rounds to 4
    CHECK(KickLevelAt(K, 24.0, 0.5f) == 1);    //a live step never rounds to nothing
    CHECK(KickLevelAt(K, 0.0, 0.0f) == -1);    //trigger strength 0 means no kick
}

TEST_CASE("CFiring fires on the pull, kicks, refires while held and re-arms on release")
{
    SFiring Spec;
    Spec.iFireRaw = 100;
    Spec.iEveryMs = 600;
    REQUIRE(ParseKick(L"60 12 7 4 1", &Spec.Kick, nullptr));
    Spec.bKick = true;
    CFiring F(Spec);

    CHECK(F.Step(99, 0.0).eFeel == CFiring::EFeel::Rest);
    SFiringStep S = F.Step(100, 10.0);
    CHECK(S.bShot);
    CHECK(S.eFeel == CFiring::EFeel::Kick);
    CHECK(S.iLevel == 7);
    CHECK(F.Step(200, 22.0).iLevel == 4);
    CHECK(F.Step(200, 46.0).eFeel == CFiring::EFeel::Rest);   //the kick is over: the resting effect returns
    CHECK(!F.Step(200, 609.0).bShot);
    CHECK(F.Step(200, 610.0).bShot);                          //held: the gun refires each iEveryMs
    CHECK(!F.Step(50, 700.0).bShot);
    CHECK(F.Step(150, 705.0).bShot);                          //released and pulled again: fires at once
    CHECK(F.Shots() == 3);
}

TEST_CASE("CFiring fires once per pull when it has no refire interval, and rests without a kick")
{
    SFiring Spec;
    Spec.iFireRaw = 100;
    CFiring F(Spec);
    SFiringStep S = F.Step(120, 0.0);
    CHECK(S.bShot);
    CHECK(S.eFeel == CFiring::EFeel::Rest);
    CHECK(!F.Step(255, 5000.0).bShot);
    CHECK(!F.Step(10, 5001.0).bShot);
    CHECK(F.Step(120, 5002.0).bShot);
}

TEST_CASE("CFiring buzzes an automatic while it is held past the fire point")
{
    SFiring Spec;
    Spec.iFireRaw = 100;
    Spec.iEveryMs = 100;
    Spec.iAutoHz = 10;
    CFiring F(Spec);
    CHECK(F.Step(80, 0.0).eFeel == CFiring::EFeel::Rest);
    CHECK(F.Step(130, 1.0).eFeel == CFiring::EFeel::Buzz);
    CHECK(F.Step(130, 400.0).eFeel == CFiring::EFeel::Buzz);
    CHECK(F.Shots() == 2);   //a step fires at most one shot, however late it comes
    CHECK(F.Step(20, 401.0).eFeel == CFiring::EFeel::Rest);  //let go: back to the resting effect at once
}

TEST_CASE("FiringPoint uses the effect's fire point, else the launcher's default threshold")
{
    STrigger T = TriggerCurve({ 0, 1, 1, 2, 4, 6, 0, 0, 0, 0 });
    CHECK(FiringPoint(T) == T.iFireRaw);
    CHECK(FiringPoint(TriggerFeedback(3, 4)) == kDefaultFireRaw);
    CHECK(kDefaultFireRaw == 30);
}

// ---- Hold and the waveform mixer ---------------------------------------------

namespace
{
    struct SRendered
    {
        std::vector<float> L, R;
    };

    SRendered RenderFor(CWaveMixer& Mixer, const double dMs)
    {
        SRendered Out;
        const size_t n = static_cast<size_t>(dMs / 1000.0 * Mixer.Rate());
        Out.L.assign(n, 7.0f); //Render must overwrite, not add
        Out.R.assign(n, 7.0f);
        Mixer.Render(Out.L.data(), Out.R.data(), n);
        return Out;
    }

    float Peak(const std::vector<float>& x, size_t iFrom = 0, size_t iTo = SIZE_MAX)
    {
        float f = 0.0f;
        for (size_t i = iFrom; i < std::min(iTo, x.size()); ++i) f = std::max(f, std::fabs(x[i]));
        return f;
    }

    double Rms(const std::vector<float>& x, size_t iFrom, size_t iTo)
    {
        double s = 0.0;
        for (size_t i = iFrom; i < iTo; ++i) s += static_cast<double>(x[i]) * x[i];
        return std::sqrt(s / static_cast<double>(iTo - iFrom));
    }

    //Frequency from sign changes between two sample indices.
    double CrossingHz(const std::vector<float>& x, size_t iFrom, size_t iTo, const int iRate)
    {
        int n = 0;
        for (size_t i = iFrom + 1; i < iTo; ++i)
        {
            if ((x[i - 1] < 0.0f) != (x[i] < 0.0f)) ++n;
        }
        return n / 2.0 / (static_cast<double>(iTo - iFrom) / iRate);
    }
}

TEST_CASE("ParseRecipe reads a hold time, and LayerLevel holds full level for it before the decay")
{
    const SRecipe R = Parse(L"tone 60 k10 h50 d20");
    REQUIRE(R.Layers.size() == 1);
    CHECK(R.Layers[0].fHoldMs == Near(50));
    CHECK(Parse(L"tone 60").Layers[0].fHoldMs == Near(0)); //default: no hold
    CHECK(Parse(L"tone 60 h99999").Layers[0].fHoldMs == Near(5000)); //clamped

    const SLayer& T = R.Layers[0];
    bool bDone = true;
    CHECK(LayerLevel(T, 5.0f, &bDone) == Near(0.5));
    CHECK(LayerLevel(T, 10.0f, &bDone) == Near(1.0));
    CHECK(LayerLevel(T, 59.0f, &bDone) == Near(1.0));
    CHECK(LayerLevel(T, 60.0f + 20.0f, &bDone) == Near(std::exp(-1.0)));
    CHECK(!bDone);
    CHECK(WaveLevel(T, 59.0f, &bDone) == Near(1.0));
}

TEST_CASE("WaveLevel: a click lasts its true length, not the rumble motor's minimum")
{
    SLayer Click;
    Click.eType = ELayer::Click;
    Click.fHz = 250.0f;
    Click.fCycles = 2.0f; //8 ms
    Click.fAmp = 0.6f;
    bool bDone = true;
    CHECK(WaveLevel(Click, 7.9f, &bDone) == Near(0.6));
    CHECK(!bDone);
    CHECK(WaveLevel(Click, 8.5f, &bDone) == Near(0.0));
    CHECK(bDone);
    CHECK(LayerLevel(Click, 8.5f, &bDone) == Near(0.6)); //rumble still holds it to kMinClickMs
}

TEST_CASE("CWaveMixer renders silence when idle, and overwrites the buffers")
{
    CWaveMixer Mixer(48000);
    const SRendered S = RenderFor(Mixer, 10.0);
    CHECK(Peak(S.L) == Near(0.0));
    CHECK(Peak(S.R) == Near(0.0));
}

TEST_CASE("CWaveMixer plays a tone at its frequency and level, then retires the voice")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 100 k0 h200 d10 a0.5"), 1.0f, 0.0f);
    CHECK(Mixer.VoiceCount() == 1);
    const SRendered S = RenderFor(Mixer, 400.0);
    const size_t iEnd = static_cast<size_t>(0.2 * 48000);
    CHECK(CrossingHz(S.L, 0, iEnd, 48000) == doctest::Approx(100.0).epsilon(0.03));
    CHECK(Peak(S.L, 0, iEnd) == doctest::Approx(0.5).epsilon(0.02));
    CHECK(Peak(S.R, 0, iEnd) == doctest::Approx(0.5).epsilon(0.02)); //centre drives both fully
    CHECK(Peak(S.L, static_cast<size_t>(0.3 * 48000)) == Near(0.0));
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CWaveMixer scales by strength and recipe gain, and ignores a zero-strength start")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"gain 0.5; tone 100 k0 h100 d10 a0.8"), 0.5f, 0.0f);
    const SRendered S = RenderFor(Mixer, 100.0);
    CHECK(Peak(S.L) == doctest::Approx(0.2).epsilon(0.03));
    Mixer.Clear();
    Mixer.Start(Parse(L"tone 100 k0 h100 a1"), 0.0f, 0.0f);
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CWaveMixer pan sends a hard-left voice only to the left actuator, and the reverse")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 100 k0 h50 d5 a0.5"), 1.0f, -1.0f);
    SRendered S = RenderFor(Mixer, 60.0);
    CHECK(Peak(S.L) == doctest::Approx(0.5).epsilon(0.02));
    CHECK(Peak(S.R) == Near(0.0));
    Mixer.Clear(); //the first voice's decay is still sounding
    Mixer.Start(Parse(L"tone 100 k0 h50 d5 a0.5 p1"), 1.0f, 0.0f); //layer pan works too
    S = RenderFor(Mixer, 60.0);
    CHECK(Peak(S.L) == Near(0.0));
    CHECK(Peak(S.R) == doctest::Approx(0.5).epsilon(0.02));
}

TEST_CASE("CWaveMixer glides a sweeping tone from its first frequency toward its second")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 200>50 k0 h0 d40 a1"), 1.0f, 0.0f);
    const SRendered S = RenderFor(Mixer, 160.0);
    //Mean pitch over the first 20 ms is about 168 Hz; over 80-140 ms about 60 Hz.
    const double dEarly = CrossingHz(S.L, 0, 48 * 20, 48000);
    const double dLate  = CrossingHz(S.L, 48 * 80, 48 * 140, 48000);
    CHECK(dEarly > 130.0);
    CHECK(dLate < 80.0);
    CHECK(dEarly > 2.0 * dLate);
}

TEST_CASE("CWaveMixer plays a click as whole sine cycles of its length")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"click 250 c2 a0.7"), 1.0f, 0.0f);
    const SRendered S = RenderFor(Mixer, 20.0);
    const size_t iLen = static_cast<size_t>(0.008 * 48000);
    CHECK(Peak(S.L, 0, iLen) == doctest::Approx(0.7).epsilon(0.02));
    CHECK(Peak(S.L, iLen + 2) == Near(0.0));
    //Two whole cycles starting at zero cross zero three times inside the burst.
    int iCrossings = 0;
    for (size_t i = 1; i < iLen; ++i)
    {
        if ((S.L[i - 1] < 0.0f) != (S.L[i] < 0.0f)) ++iCrossings;
    }
    CHECK(iCrossings == 3);
}

TEST_CASE("CWaveMixer band-passes a noise layer into its band at a usable level")
{
    for (const auto& Band : { std::pair<int, int>{ 80, 220 }, std::pair<int, int>{ 180, 420 }, std::pair<int, int>{ 40, 140 } })
    {
        CAPTURE(Band.first);
        CWaveMixer Mixer(48000);
        SRecipe R;
        SLayer N;
        N.eType = ELayer::Noise;
        N.fHz = static_cast<float>(Band.first);
        N.fToHz = static_cast<float>(Band.second);
        N.fAttackMs = 0.0f;
        N.fHoldMs = 500.0f;
        N.fAmp = 1.0f;
        R.Layers.push_back(N);
        Mixer.Start(R, 1.0f, 0.0f);
        const SRendered S = RenderFor(Mixer, 500.0);
        const double dRms = Rms(S.L, 2400, 24000);
        CHECK(dRms > 0.15);
        CHECK(dRms < 0.7);
        CHECK(Peak(S.L) <= 1.0f);
        const double dHz = CrossingHz(S.L, 2400, 24000, 48000);
        CHECK(dHz > 0.6 * Band.first);
        CHECK(dHz < 1.4 * Band.second);
    }
}

TEST_CASE("CWaveMixer keeps a delayed layer silent until its delay")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 100 k0 h40 d5 a1 @50"), 1.0f, 0.0f);
    const SRendered S = RenderFor(Mixer, 120.0);
    CHECK(Peak(S.L, 0, 48 * 49) == Near(0.0));
    CHECK(Peak(S.L, 48 * 51, 48 * 90) > 0.9f);
}

TEST_CASE("CWaveMixer soft-clips a loud sum symmetrically and never past full scale")
{
    CWaveMixer Mixer(48000);
    for (int i = 0; i < 4; ++i)
    {
        Mixer.Start(Parse(L"tone 100 k0 h50 d5 a1"), 2.0f, 0.0f);
    }
    const SRendered S = RenderFor(Mixer, 50.0);
    float fMin = 0.0f, fMax = 0.0f;
    for (const float f : S.L) { fMin = std::min(fMin, f); fMax = std::max(fMax, f); }
    CHECK(fMax <= 1.0f);
    CHECK(fMin >= -1.0f);
    CHECK(fMax > 0.9f);
    CHECK(fMin < -0.9f); //negative half kept, not rectified
}

TEST_CASE("CWaveMixer drops the oldest voice at the cap")
{
    CWaveMixer Mixer(48000);
    for (size_t i = 0; i < kMaxVoices + 3; ++i)
    {
        Mixer.Start(Parse(L"tone 100 k0 h500 a0.1"), 1.0f, 0.0f);
    }
    CHECK(Mixer.VoiceCount() == kMaxVoices);
}

TEST_CASE("CWaveMixer halves ambient recipes for the duck window after a combat recipe, and only those")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"combat; tone 100 k0 h1 d1 a0.01"), 1.0f, 0.0f);
    RenderFor(Mixer, 50.0);
    Mixer.Start(Parse(L"ambient; tone 100 k0 h100 d5 a0.6"), 1.0f, 0.0f);
    SRendered S = RenderFor(Mixer, 100.0);
    CHECK(Peak(S.L) == doctest::Approx(0.3).epsilon(0.03));
    Mixer.Clear();
    Mixer.Start(Parse(L"tone 100 k0 h100 d5 a0.6"), 1.0f, 0.0f); //not ambient: full level
    S = RenderFor(Mixer, 100.0);
    CHECK(Peak(S.L) == doctest::Approx(0.6).epsilon(0.03));
}

TEST_CASE("every built-in recipe renders as a waveform within full scale and finishes")
{
    for (size_t i = 0; i < BuiltinCount(); ++i)
    {
        CAPTURE(i);
        CWaveMixer Mixer(48000);
        Mixer.Start(Parse(BuiltinText(i)), 1.0f, 0.0f);
        const SRendered S = RenderFor(Mixer, 3000.0);
        CHECK(Peak(S.L) <= 1.0f);
        CHECK(Peak(S.R) <= 1.0f);
        CHECK(std::max(Peak(S.L), Peak(S.R)) > 0.02f);
        CHECK(Mixer.IsIdle());
    }
}

// ---- HD synthesis, samples and the HD recipe table ---------------------------

namespace
{
    //A little-endian RIFF/WAVE file in memory.
    struct SWavBuilder
    {
        std::vector<std::uint8_t> Bytes;
        void U16(unsigned v) { Bytes.push_back(static_cast<std::uint8_t>(v & 0xFF)); Bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF)); }
        void U32(std::uint32_t v) { for (int i = 0; i < 4; ++i) Bytes.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF)); }
        void Tag(const char* p) { for (int i = 0; i < 4; ++i) Bytes.push_back(static_cast<std::uint8_t>(p[i])); }
    };

    //Frames are interleaved, each value -1..1 written in the requested format.
    std::vector<std::uint8_t> MakeWav(const int iRate, const int iChannels, const int iBits, const bool bFloat,
                                      const std::vector<float>& Frames, const bool bExtraChunk = false, const bool bExtensible = false)
    {
        SWavBuilder Data;
        for (const float f : Frames)
        {
            if (bFloat)
            {
                std::uint32_t u = 0;
                static_assert(sizeof(float) == 4, "float size");
                std::memcpy(&u, &f, 4);
                Data.U32(u);
            }
            else if (iBits == 8)
            {
                Data.Bytes.push_back(static_cast<std::uint8_t>(std::lround(f * 127.0f) + 128));
            }
            else if (iBits == 16)
            {
                Data.U16(static_cast<unsigned>(static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(f * 32767.0f)))));
            }
            else
            {
                const std::int32_t v = static_cast<std::int32_t>(std::lround(f * 8388607.0f));
                for (int i = 0; i < 3; ++i) Data.Bytes.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
            }
        }
        SWavBuilder W;
        W.Tag("RIFF");
        W.U32(0); //patched below
        W.Tag("WAVE");
        if (bExtraChunk)
        {
            W.Tag("LIST");
            W.U32(3); //odd size: a pad byte follows
            W.Bytes.push_back('a'); W.Bytes.push_back('b'); W.Bytes.push_back('c');
            W.Bytes.push_back(0);
        }
        W.Tag("fmt ");
        W.U32(bExtensible ? 40u : 16u);
        W.U16(bExtensible ? 0xFFFEu : (bFloat ? 3u : 1u));
        W.U16(static_cast<unsigned>(iChannels));
        W.U32(static_cast<std::uint32_t>(iRate));
        W.U32(static_cast<std::uint32_t>(iRate * iChannels * iBits / 8));
        W.U16(static_cast<unsigned>(iChannels * iBits / 8));
        W.U16(static_cast<unsigned>(iBits));
        if (bExtensible)
        {
            W.U16(22);
            W.U16(static_cast<unsigned>(iBits));
            W.U32(3);
            //KSDATAFORMAT_SUBTYPE_PCM or _IEEE_FLOAT: the first two bytes are the format tag
            W.U16(bFloat ? 3u : 1u);
            const std::uint8_t kRest[14] = { 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
            for (const std::uint8_t b : kRest) W.Bytes.push_back(b);
        }
        W.Tag("data");
        W.U32(static_cast<std::uint32_t>(Data.Bytes.size()));
        W.Bytes.insert(W.Bytes.end(), Data.Bytes.begin(), Data.Bytes.end());
        const std::uint32_t uRiff = static_cast<std::uint32_t>(W.Bytes.size() - 8);
        for (int i = 0; i < 4; ++i) W.Bytes[static_cast<size_t>(4 + i)] = static_cast<std::uint8_t>((uRiff >> (8 * i)) & 0xFF);
        return W.Bytes;
    }

    std::shared_ptr<const SSample> MakeSample(const int iRate, const int iChannels, const std::vector<float>& Frames)
    {
        auto p = std::make_shared<SSample>();
        p->iRate = iRate;
        p->iChannels = iChannels;
        p->Data = Frames;
        return p;
    }

    //Index of the first sample whose magnitude reaches fLevel, or SIZE_MAX.
    size_t FirstAbove(const std::vector<float>& x, const float fLevel)
    {
        for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) >= fLevel) return i;
        return SIZE_MAX;
    }

    bool HasBuiltin(const std::wstring& sName)
    {
        for (size_t i = 0; i < BuiltinCount(); ++i) if (sName == BuiltinName(i)) return true;
        return false;
    }
}

TEST_CASE("ParseRecipe reads the HD layer parameters and keeps defaults that change nothing")
{
    const SRecipe R = Parse(L"tone 40 w2 l6 m0.5 j0.3 s-0.5 v0.9");
    const SLayer& L = R.Layers[0];
    CHECK(L.iShape == 2);
    CHECK(L.fLfoHz == Near(6));
    CHECK(L.fLfoDepth == Near(0.5));
    CHECK(L.fJitter == Near(0.3));
    CHECK(L.fSpread == Near(-0.5));
    CHECK(L.fMinStrength == Near(0.9));

    const SLayer D = Parse(L"tone 40").Layers[0];
    CHECK(D.iShape == 0);
    CHECK(D.fLfoHz == Near(0));
    CHECK(D.fLfoDepth == Near(0));
    CHECK(D.fJitter == Near(0));
    CHECK(D.fSpread == Near(1));
    CHECK(D.fMinStrength == Near(0));

    CHECK(Parse(L"tone 40 m5 j-1 s9 v9").Layers[0].fLfoDepth == Near(1)); //clamped
    CHECK(Parse(L"tone 40 m5 j-1 s9 v9").Layers[0].fJitter == Near(0));
    CHECK(Parse(L"tone 40 m5 j-1 s9 v9").Layers[0].fSpread == Near(1));
    CHECK(Parse(L"tone 40 m5 j-1 s9 v9").Layers[0].fMinStrength == Near(2));
    CHECK(Rejects(L"tone 40 w4"));
    CHECK(Rejects(L"tone 40 w1.5"));
    CHECK(Rejects(L"noise 100-200 w1")); //shape is for clicks and tones
}

TEST_CASE("ParseRecipe reads alternate and ref, and rejects bad values")
{
    const SRecipe R = Parse(L"ambient; alternate 0.85; ref 0.45; tone 30");
    CHECK(R.fAlternate == Near(0.85));
    CHECK(R.fRef == Near(0.45));
    const SRecipe D = Parse(L"tone 30");
    CHECK(D.fAlternate == Near(0));
    CHECK(D.fRef == Near(1));
    CHECK(Parse(L"alternate 7; tone 30").fAlternate == Near(1));
    CHECK(Rejects(L"alternate; tone 30"));
    CHECK(Rejects(L"ref 0; tone 30"));
    CHECK(Rejects(L"ref x; tone 30"));
}

TEST_CASE("ParseRecipe reads vary and glide, and rejects bad values")
{
    const SRecipe R = Parse(L"vary 0.08 0.2; tone 50>150 g1");
    CHECK(R.fVaryPitch == Near(0.08));
    CHECK(R.fVaryLevel == Near(0.2));
    REQUIRE(R.Layers.size() == 1);
    CHECK(R.Layers[0].iGlide == 1);
    const SRecipe D = Parse(L"tone 30");
    CHECK(D.fVaryPitch == Near(0));
    CHECK(D.fVaryLevel == Near(0));
    CHECK(D.Layers[0].iGlide == 0);
    CHECK(Parse(L"vary 0 0.3; tone 30").fVaryLevel == Near(0.3));
    CHECK(Parse(L"tone 50>150 g0").Layers[0].iGlide == 0);
    CHECK(Rejects(L"vary; tone 30"));
    CHECK(Rejects(L"vary 0.1; tone 30"));        //needs both
    CHECK(Rejects(L"vary 0.6 0.1; tone 30"));    //pitch beyond half
    CHECK(Rejects(L"vary 0.1 1; tone 30"));      //level could reach silence
    CHECK(Rejects(L"vary -0.1 0.1; tone 30"));
    CHECK(Rejects(L"tone 50>150 g2"));
    CHECK(Rejects(L"tone 50>150 g0.5"));
    CHECK(Rejects(L"noise 100-200 g1"));         //a band doesn't glide
    CHECK(Rejects(L"click 100 g1"));
    CHECK(Rejects(L"tone 50 g1"));               //nothing to glide toward
}

TEST_CASE("CWaveMixer glide 1 sweeps a tone linearly over its rise and hold, then stays at the target")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 50>150 g1 k0 h400 d60 a0.5"), 1.0f, 0.0f);
    SRendered S = RenderFor(Mixer, 500.0);
    CHECK(CrossingHz(S.L, 0, 48 * 80, 48000) == doctest::Approx(60.0).epsilon(0.12));          //50 to 70
    CHECK(CrossingHz(S.L, 48 * 160, 48 * 240, 48000) == doctest::Approx(100.0).epsilon(0.06));
    CHECK(CrossingHz(S.L, 48 * 320, 48 * 400, 48000) == doctest::Approx(140.0).epsilon(0.06));
    CHECK(CrossingHz(S.L, 48 * 410, 48 * 490, 48000) == doctest::Approx(150.0).epsilon(0.05)); //the decay keeps the target
    CHECK(Peak(S.L, 48 * 300, 48 * 400) == doctest::Approx(0.5).epsilon(0.03));                 //the glide leaves the level alone

    //The rise counts as part of the glide.
    Mixer.Clear();
    Mixer.Start(Parse(L"tone 50>150 g1 k200 h200 d60 a0.5"), 1.0f, 0.0f);
    S = RenderFor(Mixer, 500.0);
    CHECK(CrossingHz(S.L, 48 * 160, 48 * 240, 48000) == doctest::Approx(100.0).epsilon(0.06));

    //Without g1 the same tone holds its first frequency until the decay.
    Mixer.Clear();
    Mixer.Start(Parse(L"tone 50>150 k0 h400 d60 a0.5"), 1.0f, 0.0f);
    S = RenderFor(Mixer, 500.0);
    CHECK(CrossingHz(S.L, 0, 48 * 400, 48000) == doctest::Approx(50.0).epsilon(0.03));
}

TEST_CASE("CWaveMixer vary shifts each start's pitch and level within its range, and leaves an unvaried recipe alone")
{
    auto Measure = [](const wchar_t* const psz)
    {
        CWaveMixer Mixer(48000);
        const SRecipe R = Parse(psz);
        std::vector<std::pair<double, float>> Out;
        for (int i = 0; i < 24; ++i)
        {
            Mixer.Start(R, 1.0f, 0.0f);
            const SRendered S = RenderFor(Mixer, 250.0); //h200 d5: done well before 250 ms
            Out.push_back({ CrossingHz(S.L, 0, 48 * 200, 48000), Peak(S.L, 0, 48 * 200) });
        }
        return Out;
    };
    const auto V = Measure(L"vary 0.1 0.3; tone 100 k0 h200 d5 a0.5");
    double dLo = 1e9, dHi = 0.0;
    float fLo = 9.0f, fHi = 0.0f;
    for (const auto& p : V)
    {
        CHECK(p.first >= 100.0 * 0.9 * 0.97);
        CHECK(p.first <= 100.0 * 1.1 * 1.03);
        CHECK(p.second >= 0.5f * 0.7f - 0.01f);
        CHECK(p.second <= 0.5f + 0.01f);
        dLo = std::min(dLo, p.first);
        dHi = std::max(dHi, p.first);
        fLo = std::min(fLo, p.second);
        fHi = std::max(fHi, p.second);
    }
    CHECK(dHi - dLo > 8.0);   //it varies across most of the 20 Hz range
    CHECK(fHi - fLo > 0.05f);
    CHECK(V == Measure(L"vary 0.1 0.3; tone 100 k0 h200 d5 a0.5")); //the same sequence for a fresh mixer

    const auto U = Measure(L"tone 100 k0 h200 d5 a0.5");
    for (const auto& p : U)
    {
        CHECK(p.first == U[0].first);
        CHECK(p.second == U[0].second);
    }
}

TEST_CASE("CWaveMixer vary plays a sample faster or slower and quieter, within its range")
{
    std::vector<float> Frames(4800, 0.5f); //100 ms
    const auto p = MakeSample(48000, 1, Frames);
    CWaveMixer Mixer(48000);
    const SRecipe R = Parse(L"vary 0.2 0.3; tone 1");
    std::set<size_t> Lengths;
    for (int i = 0; i < 16; ++i)
    {
        Mixer.StartSample(p, R, 1.0f, 0.0f);
        const SRendered S = RenderFor(Mixer, 200.0);
        size_t n = 0;
        for (size_t j = 0; j < S.L.size(); ++j)
        {
            if (std::fabs(S.L[j]) > 1e-6f) n = j + 1;
        }
        CHECK(n >= static_cast<size_t>(4800 / 1.2) - 2);
        CHECK(n <= static_cast<size_t>(4800 / 0.8) + 2);
        const float a = Peak(S.L);
        CHECK(a >= 0.5f * 0.7f - 0.01f);
        CHECK(a <= 0.5f + 0.01f);
        Lengths.insert(n);
    }
    CHECK(Lengths.size() > 4);
}

TEST_CASE("CWaveMixer shapes: a square sits at full level, a triangle at a third of the power, both at the set pitch")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 50 w2 k0 h400 d5 a0.5"), 1.0f, 0.0f);
    SRendered S = RenderFor(Mixer, 400.0);
    const size_t iEnd = static_cast<size_t>(0.38 * 48000);
    CHECK(Rms(S.L, 0, iEnd) == doctest::Approx(0.5).epsilon(0.03));
    CHECK(CrossingHz(S.L, 0, iEnd, 48000) == doctest::Approx(50.0).epsilon(0.04));

    Mixer.Clear();
    Mixer.Start(Parse(L"tone 50 w1 k0 h400 d5 a0.6"), 1.0f, 0.0f);
    S = RenderFor(Mixer, 400.0);
    CHECK(Rms(S.L, 0, iEnd) == doctest::Approx(0.6 / std::sqrt(3.0)).epsilon(0.04));
    CHECK(Peak(S.L, 0, iEnd) == doctest::Approx(0.6).epsilon(0.03));
    CHECK(CrossingHz(S.L, 0, iEnd, 48000) == doctest::Approx(50.0).epsilon(0.04));
}

TEST_CASE("CWaveMixer stepped noise holds one random level per half cycle")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 30 w3 k0 h500 d5 a0.6"), 1.0f, 0.0f);
    const SRendered S = RenderFor(Mixer, 500.0);
    const size_t iEnd = static_cast<size_t>(0.48 * 48000);
    //Count level changes: 30 Hz gives 60 steps a second, so about 28 in 0.48 s.
    int iChanges = 0;
    std::vector<float> Levels;
    for (size_t i = 1; i < iEnd; ++i)
    {
        if (S.L[i] != S.L[i - 1])
        {
            ++iChanges;
            Levels.push_back(S.L[i]);
        }
    }
    CHECK(iChanges >= 24);
    CHECK(iChanges <= 32);
    CHECK(Peak(S.L, 0, iEnd) <= 0.6f + 1e-4f);
    //Random, not a square: the levels differ from one another.
    std::sort(Levels.begin(), Levels.end());
    CHECK(std::unique(Levels.begin(), Levels.end()) - Levels.begin() > 10);
}

TEST_CASE("CWaveMixer LFO dips the level by its depth at its rate")
{
    CWaveMixer Mixer(48000);
    Mixer.Start(Parse(L"tone 200 k0 h1000 d5 a0.8 l5 m1"), 1.0f, 0.0f);
    const SRendered S = RenderFor(Mixer, 1000.0);
    //Full at the start of each LFO cycle, silent half way through it (5 Hz: every 200 ms, trough at 100 ms).
    const size_t w = 48000 / 200; //one tone cycle
    CHECK(Peak(S.L, 0, 2 * w) == doctest::Approx(0.8).epsilon(0.05));
    CHECK(Peak(S.L, 4800 - w, 4800 + w) < 0.05f);
    CHECK(Peak(S.L, 9600 - w, 9600 + w) == doctest::Approx(0.8).epsilon(0.05));
    CHECK(Peak(S.L, 14400 - w, 14400 + w) < 0.05f);

    Mixer.Clear();
    Mixer.Start(Parse(L"tone 200 k0 h1000 d5 a0.8 l5 m0.5"), 1.0f, 0.0f);
    const SRendered H = RenderFor(Mixer, 1000.0);
    CHECK(Peak(H.L, 4800 - w, 4800 + w) == doctest::Approx(0.4).epsilon(0.06));
}

TEST_CASE("CWaveMixer jitter sets a random level per period, within its range, the same each run")
{
    auto Levels = []()
    {
        CWaveMixer Mixer(48000);
        Mixer.Start(Parse(L"tone 200 k0 h1000 d5 a0.8 l20 j0.6"), 1.0f, 0.0f);
        const SRendered S = RenderFor(Mixer, 1000.0);
        std::vector<float> Out;
        for (size_t p = 0; p < 18; ++p) //20 periods of 50 ms; read the first 18
        {
            const size_t i = p * 2400;
            Out.push_back(Peak(S.L, i + 1200, i + 2400)); //settled half of each period
        }
        return Out;
    };
    const std::vector<float> A = Levels();
    const std::vector<float> B = Levels();
    float fMin = 1.0f, fMax = 0.0f;
    for (const float f : A)
    {
        fMin = std::min(fMin, f);
        fMax = std::max(fMax, f);
        CHECK(f >= 0.8f * (1.0f - 0.6f) - 0.02f);
        CHECK(f <= 0.8f + 0.02f);
    }
    CHECK(fMax - fMin > 0.15f); //it varies
    CHECK(A == B);              //and repeats: a cue feels the same every time
}

TEST_CASE("CWaveMixer spread: a layer can follow the voice's pan, ignore it or mirror it")
{
    CWaveMixer Mixer(48000);
    //A hit from the left: the first layer on the left, the second mirrored to the right.
    Mixer.Start(Parse(L"tone 100 k0 h100 d5 a0.5 s1; tone 100 k0 h100 d5 a0.5 s-1 @200; tone 100 k0 h100 d5 a0.5 s0 @400"), 1.0f, -1.0f);
    const SRendered S = RenderFor(Mixer, 600.0);
    CHECK(Peak(S.L, 0, 4800) == doctest::Approx(0.5).epsilon(0.03));
    CHECK(Peak(S.R, 0, 4800) == Near(0.0));
    CHECK(Peak(S.L, 9600, 14400) == Near(0.0));
    CHECK(Peak(S.R, 9600, 14400) == doctest::Approx(0.5).epsilon(0.03));
    CHECK(Peak(S.L, 19200, 24000) == doctest::Approx(0.5).epsilon(0.03)); //s0: centred whatever the pan
    CHECK(Peak(S.R, 19200, 24000) == doctest::Approx(0.5).epsilon(0.03));
}

TEST_CASE("CWaveMixer strength gate: a layer plays only at or above its minimum strength, and gain does not open it")
{
    const SRecipe R = Parse(L"tone 100 k0 h100 d5 a0.4; tone 100 k0 h100 d5 a0.4 v1 @200");
    CWaveMixer Mixer(48000);
    Mixer.Start(R, 0.9f, 0.0f, 2.0f);
    SRendered S = RenderFor(Mixer, 400.0);
    CHECK(Peak(S.L, 0, 4800) > 0.5f);          //gain 2 applies...
    CHECK(Peak(S.L, 9600, 14400) == Near(0.0)); //...but the strength 0.9 gate stays shut
    Mixer.Clear();
    Mixer.Start(R, 1.0f, 0.0f);
    S = RenderFor(Mixer, 400.0);
    CHECK(Peak(S.L, 9600, 14400) == doctest::Approx(0.4).epsilon(0.03));
}

TEST_CASE("CWaveMixer alternate puts successive starts on opposite actuators, with a bleed")
{
    const SRecipe R = Parse(L"alternate 0.8; tone 100 k0 h50 d5 a0.5");
    CWaveMixer Mixer(48000);
    std::vector<int> Sides;
    for (int i = 0; i < 4; ++i)
    {
        Mixer.Start(R, 1.0f, 0.0f);
        const SRendered S = RenderFor(Mixer, 100.0);
        const float l = Peak(S.L), r = Peak(S.R);
        CHECK(std::max(l, r) == doctest::Approx(0.5).epsilon(0.03));
        CHECK(std::min(l, r) == doctest::Approx(0.5 * 0.2).epsilon(0.05)); //the bleed
        Sides.push_back(l > r ? -1 : 1);
    }
    CHECK(Sides[0] == -Sides[1]);
    CHECK(Sides[1] == -Sides[2]);
    CHECK(Sides[2] == -Sides[3]);
}

TEST_CASE("ParseWav reads PCM 8, 16 and 24 bit and float, mono and stereo, past other chunks")
{
    const std::vector<float> Mono = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f };
    struct SCase { int iBits; bool bFloat; bool bExtra; bool bExt; double dTol; };
    const SCase Cases[] = {
        { 8,  false, false, false, 0.01 }, { 16, false, true,  false, 1e-4 }, { 24, false, false, true, 1e-6 },
        { 32, true,  true,  true,  1e-7 }, { 32, true,  false, false, 1e-7 } };
    for (const SCase& C : Cases)
    {
        CAPTURE(C.iBits);
        CAPTURE(C.bFloat);
        const std::vector<std::uint8_t> File = MakeWav(22050, 1, C.iBits, C.bFloat, Mono, C.bExtra, C.bExt);
        SSample S;
        std::wstring sErr;
        REQUIRE(ParseWav(File.data(), File.size(), &S, &sErr));
        CHECK(S.iRate == 22050);
        CHECK(S.iChannels == 1);
        REQUIRE(S.Data.size() == Mono.size());
        for (size_t i = 0; i < Mono.size(); ++i) CHECK(S.Data[i] == doctest::Approx(Mono[i]).epsilon(C.dTol + 0.01 * (C.iBits == 8)));
    }
    const std::vector<float> Stereo = { 0.25f, -0.25f, 0.5f, -0.5f };
    const std::vector<std::uint8_t> File = MakeWav(48000, 2, 16, false, Stereo);
    SSample S;
    REQUIRE(ParseWav(File.data(), File.size(), &S, nullptr));
    CHECK(S.iChannels == 2);
    CHECK(S.Frames() == 2);
}

TEST_CASE("ParseWav rejects what it can't play and leaves the output untouched")
{
    std::vector<std::uint8_t> Good = MakeWav(48000, 1, 16, false, { 0.1f, 0.2f });
    SSample S;
    S.iRate = 777;
    std::wstring sErr;
    CHECK(!ParseWav(Good.data(), 10, &S, &sErr)); //truncated
    CHECK(!sErr.empty());
    std::vector<std::uint8_t> Bad = Good;
    Bad[8] = 'X'; //not WAVE
    CHECK(!ParseWav(Bad.data(), Bad.size(), &S, nullptr));
    const std::vector<std::uint8_t> Six = MakeWav(48000, 6, 16, false, std::vector<float>(12, 0.1f));
    CHECK(!ParseWav(Six.data(), Six.size(), &S, nullptr)); //more than two channels
    const std::vector<std::uint8_t> Empty = MakeWav(48000, 1, 16, false, {});
    CHECK(!ParseWav(Empty.data(), Empty.size(), &S, nullptr));
    CHECK(S.iRate == 777);
    CHECK(!ParseWav(nullptr, 0, &S, nullptr));
}

TEST_CASE("CWaveMixer plays a sample as recorded at its own rate, scaled by strength over ref, then retires it")
{
    std::vector<float> Frames;
    for (int i = 0; i < 4800; ++i) Frames.push_back(0.5f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 50.0 * i / 48000.0)));
    CWaveMixer Mixer(48000);
    Mixer.StartSample(MakeSample(48000, 1, Frames), Parse(L"ref 0.5; tone 1"), 0.5f, 0.0f);
    CHECK(Mixer.VoiceCount() == 1);
    const SRendered S = RenderFor(Mixer, 200.0);
    for (size_t i = 0; i < 4800; i += 97) CHECK(S.L[i] == doctest::Approx(Frames[i]).epsilon(1e-4));
    CHECK(S.R[1000] == doctest::Approx(Frames[1000]).epsilon(1e-4)); //mono drives both
    CHECK(Peak(S.L, 4801) == Near(0.0));
    CHECK(Mixer.IsIdle());
}

TEST_CASE("Delayed holds every layer back by the delay, up to a second, and leaves the recipe alone at zero")
{
    const SRecipe R = Parse(L"ambient; click 200 a1; tone 100 d10 a1 @20");
    const SRecipe D = Delayed(R, 100.0f);
    REQUIRE(D.Layers.size() == 2);
    CHECK(D.Layers[0].fDelayMs == doctest::Approx(100.0f));
    CHECK(D.Layers[1].fDelayMs == doctest::Approx(120.0f));
    CHECK(D.bAmbient);
    CHECK(Delayed(R, 5000.0f).Layers[0].fDelayMs == doctest::Approx(1000.0f));
    CHECK(Delayed(R, -5.0f).Layers[1].fDelayMs == doctest::Approx(20.0f));
}

TEST_CASE("ParseRecipe reads a click's grains, span and pitch range, and rejects them elsewhere")
{
    const SRecipe R = Parse(L"click 150-320 n12 t140 j0.6 a0.5");
    REQUIRE(R.Layers.size() == 1);
    CHECK(R.Layers[0].nGrains == 12);
    CHECK(R.Layers[0].fSpanMs == Near(140));
    CHECK(R.Layers[0].fHz == Near(150));
    CHECK(R.Layers[0].fToHz == Near(320));
    CHECK(Parse(L"click 200").Layers[0].nGrains == 1);
    CHECK(Parse(L"click 200 n4 t50").Layers[0].fToHz == Near(0)); //one pitch is fine
    CHECK(Parse(L"click 200 n500 t50").Layers[0].nGrains == 32); //clamped
    CHECK(Rejects(L"click 150-320"));          //a range needs grains to draw from it
    CHECK(Rejects(L"click 320-150 n4 t50"));
    CHECK(Rejects(L"click 200 n4"));           //grains need a span
    CHECK(Rejects(L"click 200 n2.5 t50"));
    CHECK(Rejects(L"tone 200 n4 t50"));
    CHECK(Rejects(L"noise 100-200 n4 t50"));
    CHECK(Rejects(L"tone 200 t50"));
}

TEST_CASE("Granulated scatters a grained click over its span, in its pitch range, and leaves other layers alone")
{
    const SRecipe R = Parse(L"ambient; tone 60 k20 d14 a0.2; click 150-320 n12 t140 j0.6 a0.5 @10 p0.5");
    std::uint32_t uSeed = 12345u;
    const SRecipe G = Granulated(R, uSeed);
    REQUIRE(G.Layers.size() == 13);
    CHECK(G.bAmbient);
    CHECK(G.Layers[0].eType == ELayer::Tone);
    CHECK(G.Layers[0].fHz == Near(60));
    float fHzLo = 1e9f, fHzHi = 0.0f, fAtLo = 1e9f, fAtHi = 0.0f, fAmpLo = 9.0f, fAmpHi = 0.0f;
    for (size_t i = 1; i < G.Layers.size(); ++i)
    {
        const SLayer& L = G.Layers[i];
        CHECK(L.eType == ELayer::Click);
        CHECK(L.nGrains == 1);
        CHECK(L.fToHz == Near(0));
        CHECK(L.fJitter == Near(0)); //the level is drawn here, not again while rendering
        CHECK(L.fPan == Near(0.5));
        CHECK(L.fHz >= 150.0f);
        CHECK(L.fHz <= 320.0f);
        CHECK(L.fDelayMs >= 10.0f);
        CHECK(L.fDelayMs < 150.0f);
        CHECK(L.fAmp >= 0.5f * 0.4f - 1e-4f);
        CHECK(L.fAmp <= 0.5f + 1e-4f);
        fHzLo = std::min(fHzLo, L.fHz);   fHzHi = std::max(fHzHi, L.fHz);
        fAtLo = std::min(fAtLo, L.fDelayMs); fAtHi = std::max(fAtHi, L.fDelayMs);
        fAmpLo = std::min(fAmpLo, L.fAmp); fAmpHi = std::max(fAmpHi, L.fAmp);
    }
    CHECK(fHzHi - fHzLo > 80.0f);   //spread over the range, not bunched
    CHECK(fAtHi - fAtLo > 70.0f);
    CHECK(fAmpHi - fAmpLo > 0.08f);
    CHECK(fAtLo < 10.0f + 140.0f / 12.0f + 0.01f); //a grain lands in the first slot, so the step starts on time

    std::uint32_t uSame = 12345u;
    const SRecipe G2 = Granulated(R, uSame);
    CHECK(G2.Layers[5].fDelayMs == G.Layers[5].fDelayMs); //the same seed gives the same scatter
    const SRecipe G3 = Granulated(R, uSeed);              //the seed moved on
    CHECK(G3.Layers[5].fDelayMs != G.Layers[5].fDelayMs);

    //A recipe with no grains comes back as it went in and draws nothing.
    std::uint32_t uKept = 777u;
    const SRecipe P = Granulated(Parse(L"click 200 a1; tone 100 d10"), uKept);
    CHECK(P.Layers.size() == 2);
    CHECK(uKept == 777u);
}

TEST_CASE("CWaveMixer plays a grained click as separate taps across its span, different each start")
{
    const SRecipe R = Parse(L"click 200-300 n10 t150 a0.5");
    CWaveMixer Mixer(48000);
    Mixer.Start(R, 1.0f, 0.0f);
    const SRendered A = RenderFor(Mixer, 300.0);
    CHECK(Peak(A.L, 48 * 60, 48 * 150) > 0.2f);   //one click at 200 Hz would be over in 5 ms
    CHECK(Peak(A.L, 48 * 160, 48 * 300) == Near(0.0)); //the last grain starts inside the span and lasts under 5 ms
    CHECK(Peak(A.L, 0, 48 * 300) <= 1.0f);
    CHECK(Mixer.IsIdle());
    Mixer.Start(R, 1.0f, 0.0f);
    const SRendered B = RenderFor(Mixer, 300.0);
    size_t nDiffer = 0;
    for (size_t i = 0; i < 48 * 150; ++i) nDiffer += A.L[i] != B.L[i] ? 1 : 0;
    CHECK(nDiffer > 1000); //the next step scatters differently
}

TEST_CASE("CWaveMixer plays a delayed recipe silent until the delay, then as the undelayed one")
{
    const SRecipe R = Parse(L"tone 100 k1 d10 a1");
    CWaveMixer Plain(48000);
    Plain.Start(R, 1.0f, 0.0f);
    const SRendered P = RenderFor(Plain, 300.0);
    CWaveMixer Held(48000);
    Held.Start(Delayed(R, 100.0f), 1.0f, 0.0f);
    const SRendered H = RenderFor(Held, 300.0);
    for (size_t i = 0; i < 4800; i += 53) CHECK(H.L[i] == Near(0.0));
    for (size_t i = 0; i < 2400; i += 37) CHECK(H.L[4800 + i] == doctest::Approx(P.L[i]).epsilon(1e-3));
    CHECK(Held.IsIdle());
}

TEST_CASE("CWaveMixer holds a delayed sample back, then plays it whole and retires it")
{
    const std::vector<float> Frames(480, 0.5f);
    CWaveMixer Mixer(48000);
    Mixer.StartSample(MakeSample(48000, 1, Frames), Parse(L"ref 0.5; tone 1"), 0.5f, 0.0f, 1.0f, 100.0f);
    CHECK(Mixer.VoiceCount() == 1);
    const SRendered S = RenderFor(Mixer, 200.0);
    for (size_t i = 0; i < 4800; i += 53) CHECK(S.L[i] == Near(0.0));
    CHECK(S.L[4800] == doctest::Approx(0.5f).epsilon(1e-4));
    CHECK(S.L[4800 + 479] == doctest::Approx(0.5f).epsilon(1e-4));
    CHECK(S.L[4800 + 481] == Near(0.0));
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CWaveMixer resamples a sample to the output rate and keeps stereo sides apart")
{
    //24 kHz stereo, 400 ms: left a 50 Hz sine, right silent.
    std::vector<float> Frames;
    for (int i = 0; i < 9600; ++i)
    {
        Frames.push_back(0.4f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 50.0 * i / 24000.0)));
        Frames.push_back(0.0f);
    }
    CWaveMixer Mixer(48000);
    Mixer.StartSample(MakeSample(24000, 2, Frames), Parse(L"tone 1"), 1.0f, 0.0f, 1.5f);
    const SRendered S = RenderFor(Mixer, 600.0);
    CHECK(CrossingHz(S.L, 0, 19000, 48000) == doctest::Approx(50.0).epsilon(0.04));
    CHECK(Peak(S.L, 0, 19200) == doctest::Approx(0.6).epsilon(0.03)); //gain 1.5
    CHECK(Peak(S.R) == Near(0.0));
    CHECK(Peak(S.L, 19210) == Near(0.0)); //400 ms long at the output rate too
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CWaveMixer pans, ducks and alternates a sample like a recipe")
{
    std::vector<float> Frames(4800, 0.5f);
    const auto p = MakeSample(48000, 1, Frames);
    CWaveMixer Mixer(48000);
    Mixer.StartSample(p, Parse(L"tone 1"), 1.0f, 1.0f); //hard right
    SRendered S = RenderFor(Mixer, 100.0);
    CHECK(Peak(S.L) == Near(0.0));
    CHECK(Peak(S.R) == doctest::Approx(0.5).epsilon(0.02));

    Mixer.Clear();
    Mixer.Start(Parse(L"combat; tone 100 k0 h1 d1 a0.01"), 1.0f, 0.0f);
    RenderFor(Mixer, 20.0);
    Mixer.StartSample(p, Parse(L"ambient; tone 1"), 1.0f, 0.0f);
    S = RenderFor(Mixer, 100.0);
    CHECK(Peak(S.L) == doctest::Approx(0.25).epsilon(0.02));

    Mixer.Clear();
    const SRecipe Alt = Parse(L"alternate 1; tone 1");
    Mixer.StartSample(p, Alt, 1.0f, 0.0f);
    S = RenderFor(Mixer, 100.0);
    const bool bFirstLeft = Peak(S.L) > Peak(S.R);
    Mixer.StartSample(p, Alt, 1.0f, 0.0f);
    S = RenderFor(Mixer, 100.0);
    CHECK((Peak(S.L) > Peak(S.R)) != bFirstLeft);
}

TEST_CASE("every built-in recipe has an HD version, and every HD version renders within full scale and finishes")
{
    CHECK(HDBuiltinCount() == BuiltinCount());
    for (size_t i = 0; i < BuiltinCount(); ++i)
    {
        CAPTURE(i);
        const wchar_t* const pszHD = HDBuiltinText(BuiltinName(i));
        REQUIRE(pszHD != nullptr);
        CHECK(std::wstring(pszHD) != std::wstring(BuiltinText(i)));
    }
    for (size_t i = 0; i < HDBuiltinCount(); ++i)
    {
        CAPTURE(i);
        CHECK(HasBuiltin(HDBuiltinName(i)));
        const SRecipe R = Parse(HDBuiltinText(HDBuiltinName(i)));
        for (const float fStrength : { 0.3f, 1.0f, 1.5f })
        {
            CWaveMixer Mixer(48000);
            Mixer.Start(R, fStrength, 0.0f);
            const SRendered S = RenderFor(Mixer, 4000.0);
            CHECK(Peak(S.L) <= 1.0f);
            CHECK(Peak(S.R) <= 1.0f);
            CHECK(std::max(Peak(S.L), Peak(S.R)) > 0.02f);
            CHECK(Mixer.IsIdle());
        }
    }
    CHECK(HDBuiltinText(L"no_such_recipe") == nullptr);
}

TEST_CASE("HD recipes keep level discipline: shots and hits near full, steps and handling well under")
{
    auto Loudest = [](const wchar_t* pszName, const float fStrength)
    {
        CWaveMixer Mixer(48000);
        Mixer.Start(Parse(HDBuiltinText(pszName)), fStrength, 0.0f);
        const SRendered S = RenderFor(Mixer, 3000.0);
        return std::max(Peak(S.L), Peak(S.R));
    };
    for (const wchar_t* psz : { L"shot_pistol", L"shot_shotgun", L"shot_sniper", L"hit_bullet", L"hit_explosion", L"melee_hit" })
    {
        CAPTURE(std::wstring(psz).size());
        CHECK(Loudest(psz, 1.0f) > 0.75f);
    }
    for (const wchar_t* psz : { L"step_stone", L"step_metal", L"step_earth", L"reload_out", L"reload_in", L"ui_tick", L"pickup" })
    {
        CAPTURE(std::wstring(psz).size());
        CHECK(Loudest(psz, 0.5f) < 0.6f);
    }
}

TEST_CASE("HD hits grow with damage: a heavier hit lasts longer")
{
    auto Length = [](const float fStrength)
    {
        CWaveMixer Mixer(48000);
        Mixer.Start(Parse(HDBuiltinText(L"hit_bullet")), fStrength, 0.0f);
        const SRendered S = RenderFor(Mixer, 2000.0);
        size_t iLast = 0;
        //Scaled with strength, so a louder hit alone does not count as a longer one.
        for (size_t i = 0; i < S.L.size(); ++i) if (std::fabs(S.L[i]) > 0.05f * fStrength) iLast = i;
        return iLast;
    };
    const size_t iSmall = Length(0.5f), iMedium = Length(1.0f), iLarge = Length(1.5f);
    CHECK(iSmall < iMedium);
    CHECK(iMedium < iLarge);
    CHECK(FirstAbove({ 0.0f }, 1.0f) == SIZE_MAX); //helper sanity
}

TEST_CASE("ParseSampleFileName reads the recipe, an optional minimum strength and an optional take number")
{
    std::wstring sName;
    float fMin = -1.0f;
    REQUIRE(ParseSampleFileName(L"shot_pistol.wav", &sName, &fMin));
    CHECK(sName == L"shot_pistol");
    CHECK(fMin == Near(0));
    REQUIRE(ParseSampleFileName(L"Shot_Pistol.2.WAV", &sName, &fMin));
    CHECK(sName == L"shot_pistol");
    REQUIRE(ParseSampleFileName(L"hit_bullet@0.85.wav", &sName, &fMin));
    CHECK(sName == L"hit_bullet");
    CHECK(fMin == Near(0.85));
    REQUIRE(ParseSampleFileName(L"hit_bullet@1.2.3.wav", &sName, &fMin));
    CHECK(sName == L"hit_bullet");
    CHECK(fMin == Near(1.2));
    REQUIRE(ParseSampleFileName(L"hit_bullet@1.0.2.wav", &sName, &fMin));
    CHECK(fMin == Near(1.0));
    REQUIRE(ParseSampleFileName(L"land@0.7.wav", &sName, &fMin));
    CHECK(sName == L"land");
    CHECK(fMin == Near(0.7));
    CHECK(!ParseSampleFileName(L"notes.txt", &sName, &fMin));
    CHECK(!ParseSampleFileName(L".wav", &sName, &fMin));
    CHECK(!ParseSampleFileName(L"hit@x.wav", &sName, &fMin));
    CHECK(!ParseSampleFileName(L"@0.5.wav", &sName, &fMin));
}

TEST_CASE("PickTake plays the largest size the strength reaches, varies the take and avoids repeating one")
{
    auto Take = [](const float fMin)
    {
        STake T;
        T.pSample = MakeSample(48000, 1, { 0.1f });
        T.fMinStrength = fMin;
        return T;
    };
    const std::vector<STake> Takes = { Take(0.0f), Take(0.6f), Take(0.85f), Take(0.85f), Take(1.2f) };
    CHECK(PickTake(Takes, 0.5f, 0, SIZE_MAX) == 0);
    CHECK(PickTake(Takes, 0.6f, 0, SIZE_MAX) == 1);
    CHECK(PickTake(Takes, 1.5f, 7, SIZE_MAX) == 4);
    //Two takes at 0.85: the random value chooses, and the last one played is skipped.
    std::set<size_t> Seen;
    for (std::uint32_t u = 0; u < 8; ++u)
    {
        const size_t i = PickTake(Takes, 1.0f, u, SIZE_MAX);
        CHECK((i == 2 || i == 3));
        Seen.insert(i);
        CHECK(PickTake(Takes, 1.0f, u, i) != i);
    }
    CHECK(Seen.size() == 2);
    //Below every size: the smallest still plays.
    const std::vector<STake> Big = { Take(0.9f), Take(1.2f) };
    CHECK(PickTake(Big, 0.3f, 0, SIZE_MAX) == 0);
    CHECK(PickTake({}, 1.0f, 0, SIZE_MAX) == SIZE_MAX);
}

TEST_CASE("CSpeakerMixer plays a sound once on both speaker channels at its own pitch and volume")
{
    CSpeakerMixer Mixer(48000);
    std::vector<float> Frames(2400, 0.5f); //0.1 s at 24 kHz
    Mixer.Play(MakeSample(24000, 1, Frames), 0.5f);
    CHECK_FALSE(Mixer.IsIdle());
    std::vector<float> L(4800), R(4800);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[100] == doctest::Approx(0.25f));
    CHECK(R[100] == doctest::Approx(0.25f));
    CHECK(L[4700] == doctest::Approx(0.25f)); //24 kHz played at 48 kHz: 0.1 s fills 4800 frames
    Mixer.Render(L.data(), R.data(), 100);
    CHECK(L[50] == 0.0f);
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CSpeakerMixer loops a sound in its slot until stopped, and a new loop in the slot replaces it")
{
    CSpeakerMixer Mixer(48000);
    Mixer.Loop(1, MakeSample(48000, 2, { 0.2f, 0.4f, 0.2f, 0.4f }), 1.0f);
    std::vector<float> L(1000), R(1000);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[999] == doctest::Approx(0.2f));
    CHECK(R[999] == doctest::Approx(0.4f));
    Mixer.Loop(1, MakeSample(48000, 1, { 0.1f }), 1.0f);
    Mixer.Render(L.data(), R.data(), 10);
    CHECK(L[5] == doctest::Approx(0.1f)); //replaced, not mixed with the first
    Mixer.Stop(2);                        //another slot: nothing changes
    CHECK_FALSE(Mixer.IsIdle());
    Mixer.Stop(1);
    CHECK(Mixer.IsIdle());
    Mixer.Render(L.data(), R.data(), 10);
    CHECK(L[5] == 0.0f);
}

TEST_CASE("CSpeakerMixer mixes overlapping sounds, keeps the sum in range and clears everything")
{
    CSpeakerMixer Mixer(48000);
    Mixer.Play(MakeSample(48000, 1, std::vector<float>(100, 0.8f)), 1.0f);
    Mixer.Play(MakeSample(48000, 1, std::vector<float>(100, 0.8f)), 1.0f);
    std::vector<float> L(50), R(50);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[10] == doctest::Approx(1.0f));
    Mixer.Loop(3, MakeSample(48000, 1, { 0.3f }), 1.0f);
    Mixer.Clear();
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CSpeakerMixer holds a delayed sound silent for its delay, across render calls, then plays all of it")
{
    CSpeakerMixer Mixer(48000);
    Mixer.Play(MakeSample(48000, 1, std::vector<float>(100, 0.5f)), 1.0f, 1.0f, 10.0f); //10 ms: 480 frames
    std::vector<float> L(300), R(300);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[299] == 0.0f);
    CHECK_FALSE(Mixer.IsIdle()); //waiting, not finished
    Mixer.Render(L.data(), R.data(), L.size()); //frames 300..599 of the stream
    CHECK(L[179] == 0.0f);   //stream frame 479
    CHECK(L[180] == doctest::Approx(0.5f)); //stream frame 480: the sound starts
    CHECK(R[279] == doctest::Approx(0.5f)); //its 100th frame
    CHECK(L[280] == 0.0f);
    CHECK(Mixer.IsIdle());
}

TEST_CASE("CSpeakerMixer delays a loop's start the same way and ignores a negative delay")
{
    CSpeakerMixer Mixer(48000);
    Mixer.Loop(2, MakeSample(48000, 1, { 0.3f }), 1.0f, 1.0f); //48 frames
    std::vector<float> L(60), R(60);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[47] == 0.0f);
    CHECK(L[48] == doctest::Approx(0.3f));
    Mixer.Play(MakeSample(48000, 1, { 0.2f, 0.2f }), 1.0f, 1.0f, -5.0f);
    Mixer.Stop(2);
    Mixer.Render(L.data(), R.data(), 4);
    CHECK(L[0] == doctest::Approx(0.2f));
}

TEST_CASE("CSpeakerMixer plays a sound faster and higher at a pitch above 1")
{
    CSpeakerMixer Mixer(48000);
    Mixer.Play(MakeSample(48000, 1, std::vector<float>(4800, 0.5f)), 1.0f, 2.0f);
    std::vector<float> L(2500), R(2500);
    Mixer.Render(L.data(), R.data(), L.size());
    CHECK(L[2300] == doctest::Approx(0.5f));
    CHECK(L[2450] == 0.0f); //0.1 s at double speed ends after 2400 frames
    CHECK(Mixer.IsIdle());
}

TEST_CASE("BuildSpeakerPacket turns the speaker on as hid-playstation does and touches nothing else")
{
    const auto P = BuildSpeakerPacket(0x64);
    CHECK(P.size() == 47);
    CHECK(P[0] == 0xA0); //speaker volume and audio control valid; no rumble or trigger bits
    CHECK(P[1] == 0x80);
    CHECK(P[5] == 0x64);
    CHECK(P[7] == 0x30);
    CHECK(P[37] == 0x02);
    int iOthers = 0;
    for (size_t i = 0; i < P.size(); ++i)
    {
        if (i != 0 && i != 1 && i != 5 && i != 7 && i != 37) iOthers += P[i];
    }
    CHECK(iOthers == 0);
    CHECK(BuildSpeakerPacket(400)[5] == 255);
    CHECK(BuildSpeakerPacket(-3)[5] == 0);
}

TEST_CASE("an HD cue the game repeats on a cadence finishes before it would stack")
{
    //PadHaptics.uc plays a lock or hack tick every 90 ms at most and a breath
    //every 0.6 s at most; the assault rifle plays its shot on every bullet,
    //ShotTime 0.1 s, so one shot may still ring under the next but not two.
    //A cue longer than that piles voices on the pad until the cap evicts others.
    struct SCadence { const wchar_t* pszName; double dMs; };
    const SCadence aCadences[] = {
        { L"pick_tick", 90.0 },
        { L"hack_tick", 90.0 },
        { L"breath", 600.0 },
        { L"shot_rifle", 200.0 },
    };
    for (size_t i = 0; i < sizeof(aCadences) / sizeof(aCadences[0]); ++i)
    {
        const SCadence& C = aCadences[i];
        CAPTURE(i); //0 pick_tick, 1 hack_tick, 2 breath, 3 shot_rifle
        const wchar_t* const pszText = HDBuiltinText(C.pszName);
        REQUIRE(pszText != nullptr);
        CWaveMixer Mixer(48000);
        Mixer.Start(Parse(pszText), 1.0f, 0.0f);
        RenderFor(Mixer, C.dMs);
        CHECK(Mixer.IsIdle());
    }
}
