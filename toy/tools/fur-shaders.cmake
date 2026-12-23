# Takes the fur's shaders out of web/public/fur.js, so that the desktop
# simulator and the browser draw the same coat. Writes OUT.
file(READ "${FUR_JS}" source)
set(text "#pragma once\n// Generated from web/public/fur.js by toy/tools/fur-shaders.cmake. Do not edit.\nnamespace toy::sim::fur_shaders {\n")
foreach(name SHARED SOLID_VS SOLID_FS SHELL_VS SHELL_FS BACK_VS BACK_FS)
  if(NOT "${source}" MATCHES "const ${name} = `([^`]*)`")
    message(FATAL_ERROR "fur.js has no shader ${name}")
  endif()
  string(APPEND text "inline constexpr char ${name}[] = R\"glsl(${CMAKE_MATCH_1})glsl\";\n")
endforeach()
string(APPEND text "}\n")
file(WRITE "${OUT}" "${text}")
