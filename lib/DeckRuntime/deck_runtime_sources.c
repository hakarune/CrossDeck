// Compiles the portable runtime sources into the firmware only when the
// runtime feature flag is on; without it this translation unit is empty.
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "../../runtime/vm/deck_vm.c"
#endif
