# Puts a text file into the program as FactorySoundsText(). As bytes, because MSVC limits string literals.
function(monad_embed_sounds input output)
    file(READ "${input}" hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "char(0x\\1)," bytes "${hex}")
    file(WRITE "${output}.new" "// Made from ${input} by cmake/embed_text.cmake.\n"
         "#include \"app/Sounds.h\"\n"
         "namespace monad {\n"
         "const char* FactorySoundsText() {\n"
         "    static const char text[] = {${bytes}0};\n"
         "    return text;\n"
         "}\n"
         "}  // namespace monad\n")
    configure_file("${output}.new" "${output}" COPYONLY)  # unchanged text does not rebuild
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
endfunction()
