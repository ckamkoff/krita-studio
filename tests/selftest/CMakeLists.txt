# Development only: never part of the APK. See tests/selftest/README.md
kis_add_library(kritastudioselftest MODULE KisStudioSelfTest.cpp)
target_link_libraries(kritastudioselftest kritaui kritaresources)
install(TARGETS kritastudioselftest DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
