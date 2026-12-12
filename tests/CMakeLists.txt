add_executable(reel_tease_tests
    test_smoke.cpp
    test_project_model.cpp
    test_arrangement.cpp
    test_audio_file_inspector.cpp
    test_project_document.cpp
    test_side_list_model.cpp
    test_ui_render.cpp
    test_m3u_export.cpp
    test_audio_engine.cpp
    test_device_routing.cpp
    test_juce_audio_backend.cpp
    test_side_player.cpp
    test_transition_preview.cpp
    test_meters.cpp
    test_trim.cpp
    test_playback_workflow.cpp
    test_preparation_model.cpp
    test_preparation_engine.cpp
    test_preparation_dsp.cpp
    test_loudness_matched_audition.cpp
    test_prepare_controller.cpp
    test_prepare_validation.cpp
    test_presets.cpp
    test_calibration_protocol.cpp
    test_three_head_session.cpp
    test_two_head_session.cpp
    test_recommendations.cpp
    test_calibration_wizard.cpp
    test_calibration_wizard_ui.cpp
    test_quick_check.cpp
    test_tape_counter.cpp
    test_counter_view.cpp)
target_link_libraries(reel_tease_tests PRIVATE reel_tease_core reel_tease_files reel_tease_persistence reel_tease_ui reel_tease_export reel_tease_audio reel_tease_audio_juce reel_tease_analysis reel_tease_preparation reel_tease_presets reel_tease_calibration reel_tease_measurements Catch2::Catch2WithMain)
target_compile_definitions(reel_tease_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 REEL_TEASE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

include(Catch)
catch_discover_tests(reel_tease_tests)
target_include_directories(reel_tease_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../ui)
