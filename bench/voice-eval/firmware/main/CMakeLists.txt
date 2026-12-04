idf_component_register(
    SRCS "main.c" "display.c" "audio.c" "asr.c" "tts.c" "phon.cpp" "ui.c" "rec.c" "reply.c"
    INCLUDE_DIRS "."
    LDFRAGMENTS "linker.lf"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format-truncation)
set_source_files_properties("phon.cpp" PROPERTIES COMPILE_OPTIONS "-std=gnu++17")
