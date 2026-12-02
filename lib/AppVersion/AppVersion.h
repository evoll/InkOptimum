#pragma once

// PlatformIO normally supplies these through build_flags/extra_scripts. Keep
// fallbacks here so editor indexers and simulator-like tools still parse files.
#ifndef INKOPTIMUM_VERSION
#define INKOPTIMUM_VERSION "dev"
#endif

#ifndef INKOPTIMUM_BUILD_ENV
#define INKOPTIMUM_BUILD_ENV "unknown"
#endif

#ifndef INKOPTIMUM_FIRMWARE_VARIANT
#define INKOPTIMUM_FIRMWARE_VARIANT "unknown"
#endif
