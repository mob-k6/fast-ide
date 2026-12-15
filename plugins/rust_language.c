/* Example Fast IDE shared-library plugin: adds the Rust language.
 * Build: cc -shared -fPIC -o librust.so rust_language.c
 * Install: copy the .so to ~/.config/fast-ide/plugins/ and restart Fast IDE
 * (or Tools -> Languages & Plugins -> Reload). The single fast-ide binary
 * dlopens it and calls fastide_languages_json() for language definitions.
 */
const char *fastide_languages_json(void)
{
    return "[{"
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
}
