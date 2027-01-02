cmake_minimum_required(VERSION 3.24)
project(ActionPanel VERSION 1.208.0 LANGUAGES CXX)
configure_file(src/appversion.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/appversion.h" @ONLY)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive-)
endif()
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Network WebSockets Test Svg Concurrent)

add_library(actionpanel_core STATIC
    src/model.cpp src/model.h
    src/quickaction.cpp src/quickaction.h
    src/inputsequence.cpp src/inputsequence.h
    src/quickactionrunner.cpp src/quickactionrunner.h
    src/quickcapture.cpp src/quickcapture.h
    src/inputrecord.cpp src/inputrecord.h
    src/quickactioneditor.cpp src/quickactioneditor.h
    src/circlemodel.cpp src/circlemodel.h
    src/circlewindow.cpp src/circlewindow.h
    src/gesturewindow.cpp src/gesturewindow.h
    src/gesturesettingseditor.cpp src/gesturesettingseditor.h
    src/gestureeditor.cpp src/gestureeditor.h
    src/circleeditor.cpp src/circleeditor.h
    src/gesturemodel.cpp src/gesturemodel.h
    src/panelappearance.cpp src/panelappearance.h
    src/paneltools.cpp src/paneltools.h
    src/actionicon.cpp src/actionicon.h
    src/actioncaption.cpp src/actioncaption.h
    src/websiteicon.cpp src/websiteicon.h
    src/actionadornment.cpp src/actionadornment.h
    src/actionmenu.cpp src/actionmenu.h
    src/vectoricon.cpp src/vectoricon.h src/vectoriconpicker.cpp
    src/actioncontext.h
    src/actiondata.cpp src/actiondata.h
    src/actionslotdrag.cpp src/actionslotdrag.h
    src/actionclipboard.cpp src/actionclipboard.h
    src/pageoperations.cpp src/pageoperations.h
    src/iconeditor.cpp src/iconeditor.h
    src/basicactiondialog.cpp src/basicactiondialog.h
    src/iconpicker.cpp src/iconpicker.h
    src/iconcrop.cpp src/iconcrop.h
    src/executioncontext.cpp src/executioncontext.h
    src/datetimevalue.cpp src/datetimevalue.h
    src/variablestate.cpp src/variablestate.h
    src/datamodules.cpp src/datamodules.h
    src/explorerselection.cpp src/explorerselection.h
    src/utilitymodules.cpp src/utilitymodules.h
    src/systemmodules.cpp src/systemmodules.h
    src/networkmodules.cpp src/networkmodules.h
    src/websocketpool.cpp src/websocketpool.h
    src/websocketservice.cpp src/websocketservice.h
    src/websocketidentity.cpp src/websocketidentity.h
    src/visionmodules.cpp src/visionmodules.h
    src/hostmodules.cpp src/hostmodules.h
    src/uiamodules.cpp src/uiamodules.h
    src/uipicker.cpp src/uipicker.h
    src/credentialvault.cpp src/credentialvault.h
    src/supersearch.cpp src/supersearch.h src/searchresults.cpp
    src/searchicon.cpp src/searchicon.h
    src/searchfiledelegate.cpp src/searchfiledelegate.h
    src/searchshellmenu.cpp src/searchshellmenu.h
    src/searchlookup.cpp src/searchlookup.h
    src/searchextensions.cpp src/searchextensions.h
    src/everythingsearch.cpp src/everythingsearch.h
    src/browsersearch.cpp src/browsersearch.h
    src/websuggestions.cpp src/websuggestions.h
    src/searchextensioneditor.cpp src/searchextensioneditor.h
    src/snippetfile.cpp src/snippetfile.h
    src/snippeteditor.cpp src/snippeteditor.h
    src/selectionassist.cpp src/selectionassist.h
    src/ecosystem.cpp src/ecosystem.h
    src/phoneconnection.cpp src/phoneconnection.h
    src/keyboardstatus.cpp src/keyboardstatus.h
    src/pushclient.cpp src/pushclient.h
    src/clipboardhistory.cpp src/clipboardhistory.h
    src/pinyinsearch.cpp src/pinyinsearch.h
    src/floatingwindow.cpp src/floatingwindow.h
    src/automationtriggers.cpp src/automationtriggers.h
    src/maintenance.cpp src/maintenance.h
    src/guidecontent.cpp src/guidecontent.h
    src/workflowrefactor.cpp src/workflowrefactor.h
    src/subprogramusage.cpp src/subprogramusage.h
    src/sharedprograms.cpp src/sharedprograms.h
    src/sharedprogrampane.cpp src/sharedprogrampane.h
    src/conditionhelper.cpp src/conditionhelper.h src/modulecombo.h
    src/actionstore.cpp src/actionstore.h
    src/definitionhistory.cpp src/definitionhistory.h
    src/hotkey.cpp src/hotkey.h
    src/platform.cpp src/platform.h
    src/launchactivation.cpp src/launchactivation.h
    src/launchoptions.cpp src/launchoptions.h
    src/urlbrowser.cpp src/urlbrowser.h
    src/browseroptions.cpp src/browseroptions.h
    src/sendtextoptions.cpp src/sendtextoptions.h src/optioncheckbox.h
    src/localbrowser.cpp src/localbrowser.h
    src/actionrunner.cpp src/actionrunner.h src/actioninvocation.cpp src/threadedeach.cpp src/threadedgroup.cpp
    src/debuglog.cpp src/debuglog.h src/stepdescription.cpp src/stepdescription.h
    src/debuglocation.cpp src/debuglocation.h
    src/paneltrigger.cpp src/paneltrigger.h
    src/externalcommand.cpp src/externalcommand.h
)
target_include_directories(actionpanel_core PUBLIC src)
set_property(SOURCE src/debuglog.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/generated")
qt_add_resources(CORE_RESOURCES assets/badge_icons.qrc assets/debuglog.qrc)
target_sources(actionpanel_core PRIVATE ${CORE_RESOURCES})
target_link_libraries(actionpanel_core PUBLIC Qt6::Concurrent Qt6::Widgets Qt6::Svg Qt6::Network Qt6::WebSockets user32 shell32 advapi32 crypt32 ncrypt dwmapi gdi32 dxva2 imm32 ole32 oleaut32 wbemuuid windowsapp runtimeobject wtsapi32)

qt_add_executable(ActionPanel WIN32
    src/main.cpp
    src/controller.cpp src/controller.h
    src/editorwindow.cpp src/editorwindow.h
    src/workflowwindow.cpp src/workflowwindow.h
    src/moduletoolbox.cpp src/moduletoolbox.h
    src/settingswindow.cpp src/settingswindow.h src/textcommandtransfer.cpp
    src/palettewindow.cpp src/palettewindow.h src/textfloatwindow.cpp src/textfloatwindow.h
    src/profilemanager.cpp src/profilemanager.h
    src/theme.cpp src/theme.h
    src/app.rc
)
target_link_libraries(ActionPanel PRIVATE actionpanel_core Qt6::Network)
target_include_directories(ActionPanel PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Copy search data for direct build runs as well as the portable package.
set(lookup_files
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/lookup/manual.tsv"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/lookup/english.apd")
add_custom_target(ActionPanelSearchData
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:ActionPanel>/search-data"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${lookup_files} "$<TARGET_FILE_DIR:ActionPanel>/search-data"
    VERBATIM)
add_dependencies(ActionPanel ActionPanelSearchData)
install(FILES ${lookup_files} DESTINATION search-data)

include(CTest)
if(BUILD_TESTING)
    get_filename_component(QT_SDK_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)
    qt_add_executable(ActionPanelTests tests/core_tests.cpp)
    target_link_libraries(ActionPanelTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME core COMMAND ActionPanelTests)
    # Interactive smoke test, deliberately excluded from unattended CTest runs.
    add_executable(TextCommandWindowsTest EXCLUDE_FROM_ALL tests/textcommand_windows.cpp)
    target_link_libraries(TextCommandWindowsTest PRIVATE actionpanel_core)
    add_executable(SelectionCaptureWindowsTest EXCLUDE_FROM_ALL tests/selectioncapture_windows.cpp)
    target_link_libraries(SelectionCaptureWindowsTest PRIVATE actionpanel_core)
    qt_add_executable(ActionPanelCircleTests tests/circle_tests.cpp)
    target_link_libraries(ActionPanelCircleTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME circle COMMAND ActionPanelCircleTests)
    set_tests_properties(circle PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    qt_add_executable(ActionPanelGestureTests tests/gesture_tests.cpp)
    target_link_libraries(ActionPanelGestureTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME gesture COMMAND ActionPanelGestureTests)
    set_tests_properties(gesture PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    qt_add_executable(ActionPanelClipboardTests tests/actionclipboard_tests.cpp)
    target_link_libraries(ActionPanelClipboardTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME actionClipboard COMMAND ActionPanelClipboardTests)
    set_tests_properties(actionClipboard PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    qt_add_executable(ActionPanelDataModuleTests tests/datamodule_tests.cpp)
    target_link_libraries(ActionPanelDataModuleTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME dataModules COMMAND ActionPanelDataModuleTests)
    set_tests_properties(dataModules PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    qt_add_executable(ActionPanelWorkflowTests tests/workflow_tests.cpp)
    target_link_libraries(ActionPanelWorkflowTests PRIVATE actionpanel_core Qt6::Test)
    add_test(NAME workflow COMMAND ActionPanelWorkflowTests)
    set_tests_properties(workflow PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    set_tests_properties(core PROPERTIES TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
    qt_add_executable(ActionPanelUiTests tests/ui_tests.cpp
        src/controller.cpp src/controller.h
        src/settingswindow.cpp src/settingswindow.h src/textcommandtransfer.cpp
        src/workflowwindow.cpp src/workflowwindow.h
        src/moduletoolbox.cpp src/moduletoolbox.h
        src/profilemanager.cpp src/profilemanager.h
        src/editorwindow.cpp src/editorwindow.h
        src/palettewindow.cpp src/palettewindow.h src/textfloatwindow.cpp src/textfloatwindow.h
        src/theme.cpp src/theme.h)
    add_dependencies(ActionPanelUiTests ActionPanelSearchData)
    target_include_directories(ActionPanelUiTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(ActionPanelUiTests PRIVATE actionpanel_core Qt6::Test)
    if(MSVC)
        target_compile_options(ActionPanelUiTests PRIVATE /bigobj)
    endif()
    add_test(NAME ui COMMAND ActionPanelUiTests -o -,txt -o ActionPanelUiTests.txt,txt)
    # Full Windows UI runs include preparation timers and asynchronous index reloads.
    set(ACTIONPANEL_UI_TEST_TIMEOUT 360 CACHE STRING "Timeout in seconds for the full Qt UI suite")
    set_tests_properties(ui PROPERTIES TIMEOUT "${ACTIONPANEL_UI_TEST_TIMEOUT}"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT_SDK_PREFIX}/plugins"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_SDK_PREFIX}/bin")
endif()

if(WIN32)
    set(actionpanel_runtime_targets ActionPanel)
    if(BUILD_TESTING)
        list(APPEND actionpanel_runtime_targets
            ActionPanelTests ActionPanelCircleTests ActionPanelGestureTests
            ActionPanelClipboardTests ActionPanelDataModuleTests
            ActionPanelWorkflowTests ActionPanelUiTests)
    endif()
    foreach(runtime_target IN LISTS actionpanel_runtime_targets)
        add_custom_command(TARGET ${runtime_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:${runtime_target}>
                $<TARGET_FILE_DIR:${runtime_target}>
            COMMAND_EXPAND_LISTS VERBATIM)
        foreach(plugin_target IN ITEMS
                QWindowsIntegrationPlugin QOffscreenIntegrationPlugin QSchannelBackendPlugin
                QGifPlugin QICOPlugin QJpegPlugin QSvgPlugin QSvgIconPlugin)
            get_target_property(plugin_type Qt6::${plugin_target} QT_PLUGIN_TYPE)
            add_custom_command(TARGET ${runtime_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                    "$<TARGET_FILE_DIR:${runtime_target}>/${plugin_type}"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:Qt6::${plugin_target}>
                    "$<TARGET_FILE_DIR:${runtime_target}>/${plugin_type}"
                VERBATIM)
        endforeach()
    endforeach()
endif()

add_executable(ActionPanelBrowserHost src/browserhost.cpp)
target_include_directories(ActionPanelBrowserHost PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(ActionPanelBrowserHost PRIVATE Qt6::Core Qt6::Network)
install(TARGETS ActionPanel ActionPanelBrowserHost RUNTIME DESTINATION .)
install(DIRECTORY browser-extension DESTINATION .)
