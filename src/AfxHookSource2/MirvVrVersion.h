#pragma once

// The one place this project stamps itself, and the one place a release has to set.
//
// It exists because an alpha's entire support channel is what a stranger can copy out of
// console.log. "It does not work" is unanswerable; "cs2-vr-spectator 0.1.0, built for CS2
// 2000908, this game is 2001174" answers itself. Both numbers therefore have to be in the
// log of every session, whether or not anything went wrong, and they have to be one edit
// apart so a release cannot ship a version string describing the previous build.
//
// Every value here can be overridden from the compiler command line, which is how the
// release workflow sets them without a commit that edits a file:
//
//     /D AFXVR_VERSION=\"0.1.0\"
//
// Unset, the version says so: a build made from a working tree is not a release and must
// not claim a release's number. If a bug report quotes "0.0.0-dev" then whoever filed it
// built it themselves, which is a different conversation.

#ifndef AFXVR_VERSION
#define AFXVR_VERSION "0.0.0-dev"
#endif

// The CS2 ClientVersion this version was made for: 1.42.0.2, 16 December 2026, which is
// what was current when HLAE 2.194.0 (22 December) was released. The camera offsets are
// HLAE's, and 1.1.0 of the mod has been played with on that build. In any other the hook's own
// plausibility checks are what decide at run time. window/starter.py has the same number.
#ifndef AFXVR_TESTED_CLIENT_VERSION
#define AFXVR_TESTED_CLIENT_VERSION "2000955"
#endif

// Where somebody reading a warning in console.log can go. Messages used to name files
// under docs/, which is right for this repository and useless in a zip that does not
// carry them.
#ifndef AFXVR_PROJECT_URL
#define AFXVR_PROJECT_URL "https://github.com/modforgeyt/cs2-vr"
#endif
