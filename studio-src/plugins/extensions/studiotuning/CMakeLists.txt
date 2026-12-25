set(kritastudiotuning_SOURCES
    StudioTuning.cpp
    KisStudioTuningPage.cpp
    )

kis_add_library(kritastudiotuning MODULE ${kritastudiotuning_SOURCES})
target_link_libraries(kritastudiotuning kritaui)
install(TARGETS kritastudiotuning DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
