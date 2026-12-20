// Compiles the portable HTTP request parser only when the runtime flag is on.
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "../../runtime/firmware/deck_http.cpp"
#endif
