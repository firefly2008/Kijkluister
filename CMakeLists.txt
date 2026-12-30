# Kijkluister: Windows-port van Plasma Bigscreen (tot versie 3.7 "Bigscreen Host")
# Optie A (zie migratieplan): losse kiosk-app, geen KWin/Plasma-sessie.
#
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)
project(bigscreen-host LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 CONFIG REQUIRED COMPONENTS Core Gui Quick Qml Network Multimedia Concurrent WebSockets)
find_package(ZLIB REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)
find_package(SDL3 CONFIG REQUIRED)

qt_add_executable(bigscreen-host WIN32
    src/main.cpp
    src/appmodel.cpp
    src/appmodel.h
    src/appiconprovider.cpp
    src/appiconprovider.h
    src/gamepadnavigator.cpp
    src/gamepadnavigator.h
    src/medialibrary.cpp
    src/medialibrary.h
    src/apikeys.cpp
    src/apikeys.h
    src/radiomodel.cpp
    src/radiomodel.h
    src/resumemodel.cpp
    src/resumemodel.h
    src/components.cpp
    src/components.h
    src/introskip.cpp
    src/introskip.h
    src/mpcplayer.cpp
    src/mpcplayer.h
    src/recorder.cpp
    src/recorder.h
    src/streamrelay.cpp
    src/streamrelay.h
    src/timeshift.cpp
    src/timeshift.h
    src/displaymode.cpp
    src/displaymode.h
    src/artframe.cpp
    src/artframe.h
    src/iptvmodel.cpp
    src/iptvepg.cpp
    src/iptvguide.cpp
    src/iptvcatchup.cpp
    src/iptvrecommend.cpp
    src/iptvshared.h
    src/iptvmodel.h
    src/parental.cpp
    src/parental.h
    src/weather.cpp
    src/weather.h
    src/relocate.cpp
    src/relocate.h
    src/updater.cpp
    src/updater.h
    src/cec.cpp
    src/cec.h
    src/homebridge.cpp
    src/pagetweaks.cpp
    src/homebridge.h
    src/photosearch.cpp
    src/systemtools.cpp
    src/securestore.cpp
    src/securestore.h
    src/remoteserver.cpp
    src/nowtvmodel.cpp
    src/nowtvmodel.h
    src/recordingsmodel.cpp
    src/recommendmodel.cpp
    src/watchlistmodel.cpp
    src/watchlistmodel.h
    src/recommendmodel.h
    src/streamprobe.cpp
    src/streamprobe.h
    src/teletext.cpp
    src/teletext.h
    src/nosteletext.cpp
    src/nosteletext.h
    src/devicestream.cpp
    src/devicestream.h
    src/recordingsmodel.h
    src/podcastmodel.cpp
    src/podcastmodel.h
    src/remoteserver.h
    src/thirdparty/qrcodegen.cpp
    src/thirdparty/qrcodegen.hpp
    src/systemtools.h
    src/profiles.cpp
    src/profiles.h
    src/usagemodel.cpp
    src/playback.cpp
    src/playback.h
    src/loudness.cpp
    src/loudness.h
    src/adskip.cpp
    src/adskip.h
    src/subtitlefinder.cpp
    src/subtitlefinder.h
    src/filmguide.cpp
    src/filmguide.h
    src/streamsearch.cpp
    src/streamsearch.h
    src/streamoptions.cpp
    src/streamoptions.h
    src/streamproxy.cpp
    src/streamproxy.h
    src/livebuffer.cpp
    src/musictags.cpp
    src/musictags.h
    src/musiclibrary.cpp
    src/musiclibrary.h
    src/castreceiver.cpp
    src/castreceiver.h
    src/videosearch.cpp
    src/videosearch.h
    src/livebuffer.h
    src/iptvreserve.cpp
    src/iptvalternatives.cpp
    src/iptvmanage.cpp
    src/iptvedit.cpp
    src/iptvcountries.cpp
    src/guidecountries.cpp
    src/guidecountries.h
    src/channeltest.cpp
    src/channeltest.h
    src/downloads.cpp
    src/downloads.h
    src/vod.cpp
    src/autobackup.cpp
    src/backupcrypt.cpp
    src/backupcrypt.h
    src/watchsync.cpp
    src/vod.h
    src/youtubefree.cpp
    src/youtubefree.h
    src/artcolor.cpp
    src/artcolor.h
    src/showcase.cpp
    src/showcase.h
    src/ratings.cpp
    src/ratings.h
    src/tempo.cpp
    src/tempo.h
    src/usagemodel.h
    src/photosearch.h
)

set(KIJKLUISTER_VERSION "0.0.0" CACHE STRING "Versie van Kijkluister (voor bijwerken)")
target_compile_definitions(bigscreen-host PRIVATE KIJKLUISTER_VERSION="${KIJKLUISTER_VERSION}")

# Pictogram (bron: assets/mirasono.svg)
qt_add_resources(bigscreen-host "icons" PREFIX "/" FILES assets/mirasono-256.png assets/web-192.png assets/web-512.png assets/web-maskable-512.png assets/logos/nlziet.png assets/logos/simone-fm.png assets/logos/films-series.png assets/logos/live-tv.png assets/shaders/background.frag.qsb assets/shaders/sky.frag.qsb)
# Pagina "Tv kijken op dit apparaat" (4.25); hls.js (Apache-2.0) speelt HLS in browsers die dat zelf niet kunnen
qt_add_resources(bigscreen-host "webtv" PREFIX "/" FILES assets/web/tv.html assets/web/hls.light.min.js)
# Release-info (Aanpassen → Release-info); bij elke nieuwe versie bovenaan aanvullen
qt_add_resources(bigscreen-host "releasenotes" PREFIX "/" FILES releasenotes.json)
qt_add_resources(bigscreen-host "i18n" PREFIX "/" FILES i18n/kijkluister_en.qm)

if(WIN32)
    configure_file(src/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    target_sources(bigscreen-host PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
        src/win32inputsystem.cpp
        src/win32inputsystem.h
        src/hidremote.cpp
        src/hidremote.h
    )
    target_compile_definitions(bigscreen-host PRIVATE BIGSCREEN_HAVE_WIN32_INPUT)
else()
    # Op Linux/macOS valt input-injectie voorlopig terug op een no-op stub,
    # zodat dit skeleton op elk platform blijft compileren tijdens de PoC-fase.
    target_sources(bigscreen-host PRIVATE
        src/noopinputsystem.cpp
        src/noopinputsystem.h
    )
    # Back-up met wachtwoord: op Windows doet bcrypt dit
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(bigscreen-host PRIVATE OpenSSL::Crypto)
endif()

# Zonder alias komt het bestand in de resources onder .../host/qml/Main.qml terecht
set(BIGSCREEN_QML_FILES qml/Main.qml qml/BannerTile.qml qml/ThumbTile.qml qml/ThumbButton.qml qml/AppTile.qml qml/Glass.qml qml/ThemeHero.qml qml/ShowcaseBackdrop.qml qml/Sidebar.qml
        qml/SoftShadow.qml
    qml/IntroButton.qml qml/KeysOverlay.qml qml/QuickTile.qml qml/MenuOverlay.qml qml/PlacesPicker.qml qml/SectionGrid.qml qml/AddTileOverlay.qml qml/LibraryScreen.qml qml/LibrarySetup.qml qml/FocusButton.qml qml/PosterTile.qml qml/RoundedImage.qml qml/PillButton.qml qml/PlayerBar.qml qml/SkyBackground.qml qml/MediaBackdrop.qml qml/MediaBrowser.qml qml/MediaDetail.qml qml/YoutubeFreeScreen.qml qml/IptvScreen.qml qml/IptvSources.qml qml/EpgPanel.qml qml/FrameScreen.qml qml/RecordPanel.qml qml/HintBar.qml qml/WelcomeOverlay.qml qml/RadioPlayer.qml qml/PinPad.qml qml/OnScreenKeyboard.qml qml/SearchPicker.qml qml/HomeButton.qml qml/MousePointer.qml qml/ConnectionInfo.qml qml/MusicScreen.qml qml/LivingBackground.qml qml/ReleaseInfo.qml qml/ResumeScreen.qml qml/HelpOverlay.qml qml/GuideGrid.qml qml/RemoteOverlay.qml qml/SelfTests.qml qml/SettingsMenus.qml qml/VolumeOsd.qml qml/HomeTabs.qml qml/PodcastScreen.qml qml/PhoneMedia.qml qml/WakeRadio.qml qml/ZapBar.qml qml/WeatherOverlay.qml qml/TeletextScreen.qml qml/StreamScreen.qml qml/VodScreen.qml qml/VodPlayer.qml qml/VodDownloads.qml qml/MoreLike.qml qml/FilmsOnTv.qml qml/PowerOff.qml qml/KeyboardSearch.qml qml/CategoryPanel.qml qml/ChannelTestPanel.qml qml/GuidePicker.qml qml/GuideCountries.qml qml/LogoPicker.qml qml/ChannelEditor.qml qml/UndoBar.qml)
foreach(qml_file IN LISTS BIGSCREEN_QML_FILES)
    get_filename_component(qml_name ${qml_file} NAME)
    set_source_files_properties(${qml_file} PROPERTIES QT_RESOURCE_ALIAS ${qml_name})
endforeach()

qt_add_qml_module(bigscreen-host
    URI org.kde.plasma.bigscreen.host
    VERSION 1.0
    QML_FILES
        ${BIGSCREEN_QML_FILES}
)

target_link_libraries(bigscreen-host PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Qml
    Qt6::Network
    Qt6::Multimedia
    Qt6::Concurrent
    Qt6::WebSockets
    ZLIB::ZLIB
    SDL3::SDL3
)

if(WIN32)
    target_link_libraries(bigscreen-host PRIVATE user32 shell32 ole32 comctl32 ws2_32 iphlpapi crypt32 bcrypt hid powrprof)
endif()

# Installatie: alles plat in een map, zodat windeployqt + Inno Setup er een installer van maken
set_target_properties(bigscreen-host PROPERTIES OUTPUT_NAME Mirasono)
install(TARGETS bigscreen-host RUNTIME DESTINATION .)
if(WIN32)
    # Startprogramma voor de oude plek (zie src/starter.cpp); de installer haalt het uit build\starter
    add_executable(starter WIN32 src/starter.cpp "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    set_target_properties(starter PROPERTIES OUTPUT_NAME Kijkluister AUTOMOC OFF
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/starter" MSVC_RUNTIME_LIBRARY MultiThreaded)
    target_compile_definitions(starter PRIVATE UNICODE _UNICODE)
    target_link_libraries(starter PRIVATE advapi32 user32)
    install(FILES $<TARGET_RUNTIME_DLLS:bigscreen-host> DESTINATION .)
    # zlib (vcpkg) is een "UNKNOWN" importbibliotheek en komt niet vanzelf mee: DLL zelf kopiëren
    get_filename_component(ZLIB_BIN_DIR "${ZLIB_INCLUDE_DIRS}/../bin" ABSOLUTE)
    # (de naam wisselt per vcpkg-versie: z.dll, zlib1.dll of libz.dll)
    file(GLOB ZLIB_DLLS "${ZLIB_BIN_DIR}/z.dll" "${ZLIB_BIN_DIR}/zlib*.dll" "${ZLIB_BIN_DIR}/libz*.dll")
    if(NOT ZLIB_DLLS)
        message(FATAL_ERROR "Geen zlib-DLL gevonden in ${ZLIB_BIN_DIR}")
    endif()
    message(STATUS "zlib DLL's: ${ZLIB_DLLS}")
    install(FILES ${ZLIB_DLLS} DESTINATION .)
endif()

# --- Linux-only dependencies uit het origineel (plasma-bigscreen 6.8.2) ---
# Bewust NIET meegenomen in dit Windows-skeleton, zie het migratieplan (Architectuur-audit):
#   KF6 (BluezQt, DBusAddons, GlobalAccel, WindowSystem, KIO, ...), Plasma/PlasmaActivities,
#   LibKWorkspace, Qt6::WaylandClient, PlasmaWaylandProtocols, Wayland (pkg-config), systemd,
#   libcec (optioneel terug toe te voegen), QCoro6, Qt6::DBus, Qt6::WebEngineCore/Quick,
#   Qt6::Multimedia. Die laatste drie zijn wel kandidaten om in een volgende fase toe te voegen
#   (webapp-viewer, uvcviewer, audio-device-chooser) -- zie het migratieplan voor de volgorde.

# Symbolen (blijven op de bouwmachine): daarmee toont de rooktest bij een crash waar het misging
if(MSVC)
    target_compile_options(bigscreen-host PRIVATE /Zi)
    target_link_options(bigscreen-host PRIVATE /DEBUG /OPT:REF /OPT:ICF)
endif()
