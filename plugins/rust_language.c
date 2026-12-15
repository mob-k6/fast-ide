/* Example Fast IDE shared-library plugin: adds the Rust language.
 * Portable SDK example — build with fastide_add_plugin() from
 * cmake/FastIdePlugin.cmake (see the top-level CMakeLists.txt), which
 * produces libfastide-plugin-rust.so / .dll / .dylib per platform.
 * Install: copy the library to ~/.config/fast-ide/plugins/ and restart
 * Fast IDE (or Tools -> Languages & Plugins -> Reload). The host dlopens
 * it and calls fastide_plugin_info() (API v2) or the legacy
 * fastide_languages_json() (API v1).
 */
#include "fastide_plugin.h"

#include <stdio.h>

static const char *const kLanguages =
    "[{"
    "\"id\":\"rust\",\"name\":\"Rust\","
    "\"extensions\":[\"rs\"],"
    "\"commentPrefix\":\"//\","
    "\"blockCommentStart\":\"/*\",\"blockCommentEnd\":\"*/\","
    "\"keywords\":[\"as\",\"async\",\"await\",\"break\",\"const\",\"continue\","
    "\"crate\",\"dyn\",\"else\",\"enum\",\"extern\",\"false\",\"fn\",\"for\","
    "\"if\",\"impl\",\"in\",\"let\",\"loop\",\"match\",\"mod\",\"move\",\"mut\","
    "\"pub\",\"ref\",\"return\",\"self\",\"Self\",\"static\",\"struct\",\"super\","
    "\"trait\",\"true\",\"type\",\"unsafe\",\"use\",\"where\",\"while\"],"
    "\"builtins\":[\"String\",\"Vec\",\"Option\",\"Result\",\"Some\",\"None\","
    "\"Ok\",\"Err\",\"Box\",\"println\",\"print\",\"format\",\"vec\",\"assert\"],"
    "\"buildCommand\":\"rustc -g {file} -o {dir}/{base}\","
    "\"runCommand\":\"{dir}/{base}\""
    "}]";

const char *fastide_languages_json(void)
{
    return kLanguages;
}

const char *fastide_plugin_info(void)
{
    static char info[4096];
    /* id + apiVersion + the same language table, wrapped for API v2. */
    snprintf(info, sizeof(info),
             "{\"apiVersion\":%d,\"id\":\"rust-language\",\"permissions\":[],"
             "\"languages\":%s}",
             FASTIDE_PLUGIN_API_VERSION, kLanguages);
    return info;
}
