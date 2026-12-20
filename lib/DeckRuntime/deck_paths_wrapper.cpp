// Compiles the portable path policy into the firmware only when the runtime
// feature flag is on; without it this translation unit is empty.
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "../../runtime/firmware/deck_paths.cpp"
#endif
