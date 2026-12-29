#pragma once

// The player's own CS2 draws a shot before the server says anything of it: the tracer, the holes
// and the blood. All of that starts where its own function for a shot is told to start. This
// finds that function in client.dll, learns from a few calm shots which of its values is the
// place, and has the player's own shots begin at the barrel, while the server says that it does
// the same. Only the picture is changed by it: what is hit is the server's to say.
//
// Nothing is changed until exactly one value fits. A CS2 where that is not so is left alone.

#include "MirvVrBarrel.h"

#include <string>

namespace MirvVrShots {

enum State {
    kIdle = 0,       // not needed yet
    kSearching,      // for the function
    kMissing,        // it is not there
    kLooking,        // at shots, to learn from them
    kClear,          // and they are moved now
    kUnclear,        // the values do not say which is which
};

// What is true this frame, from the engine's thread.
struct Now {
    bool wanted = false;             // the server knows of shots from the gun
    bool along = false;              // and starts them there now, and the aim is parallel to the barrel
    bool calm = false;               // nothing has moved for a moment: a shot now can be learned from
    AfxVrBarrel::Place3 eyes;        // CS2's own
    float pitch = 0.0f, yaw = 0.0f;  // and its aim
    float barrel[3] = {};            // from those eyes to the end of the gun that fires next
};
void Tell(const Now & now);

State Get();
unsigned Moved();                    // how many so far

// Finds the function that uses at least two of its own texts, in a program file that is loaded.
// Returns nullptr if there is none, or more than one. `say` gets what came of it, for the log.
void * Find(void * module, std::string & say);

// Puts a piece of code in front of `target` that shows its values first. For the tests: returns
// what to call instead of it, without changing `target`.
void * InFront(void * target);

} // namespace MirvVrShots
