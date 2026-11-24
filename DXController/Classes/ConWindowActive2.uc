//=============================================================================
// ConWindowActive
//
// Used for third-person, interactive conversations with the PC involved.
//=============================================================================
// Controller merge: rebased from ConWindowActive onto Revision
// Framework's RFConWindowActive, so the window keeps RF's credits window
// and keypress handling. The launcher swaps DeusEx.ConWindowActive for
// this class, and ControllerRootWindow.MutateNewChild swaps RF's
// RFConWindowActive for it, so this class is the conversation window
// whichever native hook runs.
class ConWindowActive2 extends RFConWindowActive;

// ----------------------------------------------------------------------
// VirtualKeyPressed()
//
// Controller merge: RFConWindowActive.VirtualKeyPressed replaces the stock
// handler without calling Super and returns True for every key it doesn't
// recognise, which swallows the gamepad slots that DXController's
// ConWindowActive patch bubbles to the root. Return False for those slots
// (the same set ControllerConsole.IsGamepadKey accepts) so
// ControllerRootWindow.VirtualKeyPressed can route them to
// ConversationNavController. Every other key, and the restricted-input,
// forced-play and interactive-camera modes, behave as in RFConWindowActive.
// ----------------------------------------------------------------------

event bool VirtualKeyPressed(EInputKey key, bool bRepeat)
{
	local int k;

	k = key;
	if (!bRestrictInput && !bForcePlay && !conPlay.interactiveCamera)
	{
		if ((k >= 0xC8 && k <= 0xD7)      // IK_Joy1..IK_Joy16
			|| (k >= 0xF0 && k <= 0xF3)   // D-pad slots
			|| (k >= 0xE0 && k <= 0xE3)   // JoyX/Y/Z/R (sticks + triggers)
			|| k == 0xE8 || k == 0xE9)    // JoyU/JoyV (right stick)
			return False;
	}
	return Super.VirtualKeyPressed(key, bRepeat);
}

function CalculateWindowSizes()
{
	local float lowerHeight;
	local float upperHeight;
	local float lowerCurrentPos;
	local float upperCurrentPos;
	local float recWidth, recHeight;
	local float cinHeight;
	local float ratio;
	local RootWindow root;
	local float minLowerHeight; //MKE

	root = GetRootWindow();

	// Determine the height of the convo windows, based on available space
	if (bForcePlay)
	{
		// calculate the correct 16:9 ratio
		//ratio = 0.5625 * (root.width / root.height);
		//cinHeight = root.height * ratio;
		//
		//upperCurrentPos = 0;
		//upperHeight     = int(0.5 * (root.height - cinHeight));
		//lowerCurrentPos = upperHeight + cinHeight;
		//lowerHeight     = upperHeight;
		//
		//// make sure we don't invert the letterbox if the screen size is strange
		//if (upperHeight < 0)
		//	root.ResetRenderViewport();
		//else
		//	root.SetRenderViewport(0, upperHeight, width, cinHeight);

		//MKE
		minLowerHeight = int(height * lowerFinalHeightPercent); //Taken from 'normal' convo

		cinHeight = min(root.height - minLowerHeight, root.width * 0.5625);
		upperCurrentPos = 0;
		upperHeight     = int(0.5 * (root.height - cinHeight));

		lowerCurrentPos = upperHeight + cinHeight;
		lowerHeight     = upperHeight;

		root.SetRenderViewport(0, upperHeight, width, cinHeight);
	}
	else
	{
		upperHeight = int(height * upperFinalHeightPercent);
		lowerHeight = int(height * lowerFinalHeightPercent);

		// Compute positions for the convo windows
		lowerCurrentPos = int(height - (lowerHeight*currentWindowPos));
		upperCurrentPos = int(-upperHeight * (1.0-currentWindowPos));

		// Squeeze the rendered area
		if (root != None)
			root.SetRenderViewport(0, upperCurrentPos+upperHeight,
		                       width, lowerCurrentPos-(upperCurrentPos+upperHeight));
	}

	// Configure conversation windows
	if (upperConWindow != None)
		upperConWindow.ConfigureChild(0, upperCurrentPos, width, upperHeight);
	if (lowerConWindow != None)
		lowerConWindow.ConfigureChild(0, lowerCurrentPos, width, lowerHeight);

	// Configure Received Window
	if (winReceived != None)
	{
		winReceived.QueryPreferredSize(recWidth, recHeight);
		winReceived.ConfigureChild(10, lowerCurrentPos - recHeight - 5, recWidth, recHeight);
	}

	ConfigureCameraWindow(lowerCurrentPos);
}
