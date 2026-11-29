//=============================================================================
// PadSound - plays the sounds of the item in the player's hand on the pad's
// own speaker when the pad can, and lets the caller play them on the TV when
// it can't.
//
// The DXController launcher fork plays a sound on the pad's speaker (its
// audio device's channels 1 and 2) for "GamepadSound play <sound>" and
// answers "pad". It answers nothing when the speaker isn't there (Bluetooth,
// a stream without the pad's audio, PadSpeaker=False in the game ini) or the
// sound has no file in System\PadSounds. Every function here returns True
// only on that answer, so the caller's own PlaySound runs otherwise and the
// sound reaches the TV as it always has.
//
// AI hearing is AISendEvent, separate from playback, so a sound moved to the
// pad is still heard by NPCs exactly as before.
//=============================================================================
class PadSound extends Object
	config(User)
	abstract;

// Sound Settings > Controller Speaker set to Off: every sound stays on the TV.
var globalconfig bool bPadSpeakerOff;
// Sound Settings > Controller Speaker Volume, 0..255 like the game's volumes. The
// default, 127.5, is the slider's middle and plays each sound at an eighth of its own
// level (SpeakerGain): the speaker sits in the player's hands, and a sound at its own
// level is far too loud there.
var globalconfig float PadSpeakerVolume;
// Sound Settings > Controller Speaker Delay, in milliseconds. The pad's speaker skips the
// game's mixer and the TV, so without a delay its sounds land before the picture and
// the TV's sounds; the launcher holds each one back this long.
var globalconfig float PadSpeakerDelay;

// The player a sound belongs to: the actor itself, its owner or its instigator.
static function DeusExPlayer PlayerOf(Actor a)
{
	if (a == None)
		return None;
	if (DeusExPlayer(a) != None)
		return DeusExPlayer(a);
	if (DeusExPlayer(a.Owner) != None)
		return DeusExPlayer(a.Owner);
	return DeusExPlayer(a.Instigator);
}

// What the volume setting multiplies a sound by: 0.125 at the default (127.5), 0.25 at MAX.
static function float SpeakerGain()
{
	return default.PadSpeakerVolume / 1020.0;
}

static function bool Play(Actor a, Sound snd, optional float volume, optional float pitch)
{
	local DeusExPlayer p;

	p = PlayerOf(a);
	if ((p == None) || (snd == None) || default.bPadSpeakerOff || !class'PadHaptics'.static.Ready(p))
		return False;
	if (volume <= 0.0)
		volume = 1.0;
	volume *= SpeakerGain();
	if (pitch <= 0.0)
		pitch = 1.0;
	return p.ConsoleCommand("GamepadSound play" @ string(snd) @ FClamp(volume, 0.0, 2.0) @ FClamp(pitch, 0.25, 4.0)
		@ int(FClamp(default.PadSpeakerDelay, 0.0, 500.0))) == "pad";
}

// A loop holds a slot (1 and up) until StopLoop or another Loop on that slot.
static function bool Loop(Actor a, int slot, Sound snd, optional float volume)
{
	local DeusExPlayer p;

	p = PlayerOf(a);
	if ((p == None) || (snd == None) || default.bPadSpeakerOff || !class'PadHaptics'.static.Ready(p))
		return False;
	if (volume <= 0.0)
		volume = 1.0;
	volume *= SpeakerGain();
	return p.ConsoleCommand("GamepadSound loop" @ slot @ string(snd) @ FClamp(volume, 0.0, 2.0)
		@ int(FClamp(default.PadSpeakerDelay, 0.0, 500.0))) == "pad";
}

static function StopLoop(Actor a, int slot)
{
	local DeusExPlayer p;

	p = PlayerOf(a);
	if ((p == None) && (a != None))
		p = DeusExPlayer(a.GetPlayerPawn());
	if ((p != None) && class'PadHaptics'.static.Ready(p))
		p.ConsoleCommand("GamepadSound stop" @ slot);
}

// Plays one sound on the TV and on the pad at the same moment, so the delay can be set
// by ear: when the two land together they sound as one.
static function Calibrate(DeusExPlayer p, Sound snd)
{
	if ((p == None) || (snd == None))
		return;
	p.PlaySound(snd, SLOT_None);
	Play(p, snd);
}

defaultproperties
{
     PadSpeakerVolume=127.500000
     PadSpeakerDelay=60.000000
}
