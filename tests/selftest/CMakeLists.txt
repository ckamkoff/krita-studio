# Development only: never part of the APK. See tests/selftest/README.md
kis_add_library(kritastudioselftest MODULE KisStudioSelfTest.cpp)
target_link_libraries(kritastudioselftest kritaui kritaresources Qt${QT_MAJOR_VERSION}::Quick Qt${QT_MAJOR_VERSION}::QuickWidgets)
install(TARGETS kritastudioselftest DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
