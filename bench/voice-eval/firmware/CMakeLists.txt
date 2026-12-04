cmake_minimum_required(VERSION 3.16)
# Oído runs single-core (its two-core mode is not correct on silicon yet, see its README "Dual core").
add_compile_definitions(TASR_SINGLE_CORE)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(voice_eval)
