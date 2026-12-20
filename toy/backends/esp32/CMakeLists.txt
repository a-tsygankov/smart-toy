# ESP32 front-end firmware (ADR 0005, front link v1) for the Waveshare
# ESP32-S3-Touch-AMOLED-1.75: the laptop simulator's face, ears and voice.
#   idf.py set-target esp32s3 && idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(toy_front)
