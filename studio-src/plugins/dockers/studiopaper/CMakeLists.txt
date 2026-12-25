kis_add_library(kritastudiopaperdocker MODULE
    KisStudioPaperDocker.cpp
    KisStudioPaperDockerPlugin.cpp
    KisStudioPaperLibrary.cpp
)
target_link_libraries(kritastudiopaperdocker kritaui)
install(TARGETS kritastudiopaperdocker DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
