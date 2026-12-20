# The firmware's own glue (main/*.cpp) plus the portable toy sources, compiled
# unchanged from the repository: the front link session and screen (toy/front),
# the core's face renderers and font (toy/core) and the JSON reader (toy/brain).
set(TOY ${CMAKE_CURRENT_LIST_DIR}/../../..)

idf_component_register(
    SRCS
        "app_main.cpp"
        "board.cpp"
        "settings.cpp"
        "wifi.cpp"
        "serial_console.cpp"
        "discovery.cpp"
        "ws_link.cpp"
        "${TOY}/front/src/playout.cpp"
        "${TOY}/front/src/improv.cpp"
        "${TOY}/front/src/gestures.cpp"
        "${TOY}/front/src/front_session.cpp"
        "${TOY}/front/src/front_screen.cpp"
        "${TOY}/front/src/discovery.cpp"
        "${TOY}/core/src/eyes_renderer.cpp"
        "${TOY}/core/src/plush_face.cpp"
        "${TOY}/core/src/goggle_eye.cpp"
        "${TOY}/core/src/scene_renderer.cpp"
        "${TOY}/core/src/text.cpp"
        "${TOY}/brain/src/json.cpp"
    INCLUDE_DIRS
        "."
        "${TOY}/hal/include"
        "${TOY}/core/include"
        "${TOY}/brain/include"
        "${TOY}/front/include"
    REQUIRES
        nvs_flash esp_wifi esp_netif esp_event esp_driver_gpio esp_driver_usb_serial_jtag esp_driver_tsens
        esp_timer esp_lcd esp_driver_i2c esp_driver_i2s esp_driver_spi esp_driver_ledc lwip vfs
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
