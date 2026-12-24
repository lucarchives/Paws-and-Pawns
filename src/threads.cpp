// À part : <switch.h> définit un type Thread, comme Stockfish.
#include "threads.hpp"

#ifdef PAWS_SWITCH
#include <switch.h>
#endif

void useCore([[maybe_unused]] int core) {
#ifdef PAWS_SWITCH
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1U << core);
#endif
}
