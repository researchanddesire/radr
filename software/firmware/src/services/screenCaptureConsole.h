#ifndef RADR_SCREEN_CAPTURE_CONSOLE_H
#define RADR_SCREEN_CAPTURE_CONSOLE_H

#ifdef VERSIONDEV
// The read-only USB `screen` command of development builds: sends the
// picture the panel shows (FrameDisplay::shownPicture()).
void startScreenCaptureConsole();
#endif
#endif
