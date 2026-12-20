// Compiles the portable shelf formatter only when the runtime flag is on.
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "../../runtime/firmware/deck_shelf.cpp"
#endif
