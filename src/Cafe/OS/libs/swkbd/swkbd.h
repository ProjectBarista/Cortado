#include "Cafe/OS/RPL/COSModule.h"

#if defined(CEMU_HAS_BARISTA)
void swkbd_pollGamePadKeyboard();
#endif
void swkbd_render(bool mainWindow);
bool swkbd_hasKeyboardInputHook();
void swkbd_keyInput(uint32 keyCode);

namespace swkbd
{
	COSModule* GetModule();
}
