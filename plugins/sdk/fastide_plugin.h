/* Fast IDE plugin SDK — the stable C ABI between plugins and the host.
 *
 * Write portable C (or C++ with an extern "C" surface) against this header
 * and the same source builds on Linux (.so), Windows (.dll) and macOS
 * (.dylib), for any CPU architecture, using cmake/FastIdePlugin.cmake.
 * Plugins must not link Qt or Rust types across this boundary.
 *
 * API versions:
 *   1 - fastide_languages_json()          (legacy, still supported)
 *   2 - fastide_plugin_info()             (preferred)
 *
 * Ownership: returned strings are copied by the host immediately after the
 * call, so a plugin may return static storage or free its buffer on return.
 * Strings must be UTF-8 JSON, at most 1 MiB.
 */
#pragma once

#include <stdint.h>

#define FASTIDE_PLUGIN_API_VERSION 2

#if defined(_WIN32)
#  if defined(FASTIDE_PLUGIN_BUILDING)
#    define FASTIDE_PLUGIN_EXPORT __declspec(dllexport)
#  else
#    define FASTIDE_PLUGIN_EXPORT __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define FASTIDE_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#  define FASTIDE_PLUGIN_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* API v2 (preferred): returns a JSON object, e.g.
 * {
 *   "apiVersion": 2,
 *   "id": "my-plugin",
 *   "permissions": ["editor.insert"],
 *   "languages": [ { ...language objects... } ],
 *   "paletteItems": [ ...designer palette items... ],
 *   "paletteLanguages": ["markdown", "mdx"]
 * }
 * "paletteItems" may instead be nested under a "palette" object with
 * "languages" and "items". See docs/plugins.md for both shapes.
 */
FASTIDE_PLUGIN_EXPORT const char *fastide_plugin_info(void);

/* API v1 (legacy): returns a JSON array of language objects, a single
 * language object, or {"languages": [...]}. */
FASTIDE_PLUGIN_EXPORT const char *fastide_languages_json(void);

#ifdef __cplusplus
}
#endif
