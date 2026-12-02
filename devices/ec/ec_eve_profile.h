#ifndef CROS_BOX_EC_EVE_PROFILE_H
#define CROS_BOX_EC_EVE_PROFILE_H
#include <stdbool.h>
#include <stddef.h>
/* Exact supported read-only EC image identity; not signature verification,
 * EC firmware execution, or authorization for writable firmware lifecycle. */
bool ec_eve_image_supported(const void *,size_t);
#endif
