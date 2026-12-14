add_library(HsBaSlicerCADModel STATIC
	OcctModel.hpp
	OcctModel.cpp
	OcctCsg.hpp
	OcctCsg.cpp
	OcctTypeAliases.hpp
	UserCustomCADModel.hpp
	UserCustomCADModel.cpp)

find_package(OpenCASCADE CONFIG REQUIRED)

if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE)
  find_package(Boost REQUIRED COMPONENTS dll)
endif()

target_link_libraries(HsBaSlicerCADModel PUBLIC
	HsBaSlicerBase
	${OpenCASCADE_LIBRARIES} 
	HsBaSlicerMesh
)

if(HSBA_DESKTOP)
  target_link_libraries(HsBaSlicerCADModel PUBLIC Boost::dll)
endif()

# The OCCT DRAW Test Harness (TKDraw/TKTopTest), which builds B-Rep shapes from text
# CSG scripts, only exists when the opencascade port was built with its 'tcl' feature;
# see overlay-ports/opencascade. The definition is public so every consumer of the CAD
# kernel sees the same shape of the API.
#
# Two questions, therefore two option names. HSBA_ENABLE_TEXT_CSG is declared and resolved in the
# root CMakeLists (AUTO by default) and decides whether the bridge is compiled at all: a REST server
# build resolves it to OFF by default because Tcl scripts retain the server user's OS permissions,
# even though evaluation runs in a separate worker process. HSBA_REQUIRE_TEXT_CSG only decides what
# a missing DRAW module costs a build that did ask for the bridge - configuration failure by default,
# degradation when it is named OFF.
option(HSBA_REQUIRE_TEXT_CSG
       "Fail configuration when text CSG was asked for but the OCCT DRAW Test Harness is unavailable" ON)

# Published to the top-level scope as the authoritative compile state, so the test suite and
# the samples can tell a build that has text CSG from one that deliberately turned it off,
# instead of guessing from the presence of the CAD target or of the DRAW libraries.
if(NOT HSBA_ENABLE_TEXT_CSG)
  # The build opted out, so the bridge stays out even where the package could provide it. The flag
  # tells the test suite the absence is intended, so it may assert the degradation instead of
  # passing silently on a build where it would have been an accident.
  target_compile_definitions(HsBaSlicerCADModel PUBLIC HSBA_TEXT_CSG_DISABLED)
  set(HSBA_TEXT_CSG_ENABLED OFF PARENT_SCOPE)
  message(STATUS "Text CSG (OCCT DRAW Test Harness): left out by HSBA_ENABLE_TEXT_CSG=OFF")
elseif(OpenCASCADE_WITH_TCL AND TARGET TKDraw AND TARGET TKTopTest)
  target_compile_definitions(HsBaSlicerCADModel PUBLIC USE_OCCT_DRAW)
  target_sources(HsBaSlicerCADModel PRIVATE OcctCsgProcess.cpp)
  add_executable(HsBaCsgWorker OcctCsgWorkerMain.cpp)
  set_target_properties(HsBaCsgWorker PROPERTIES DEBUG_POSTFIX "")
  target_link_libraries(HsBaCsgWorker PRIVATE HsBaSlicerCADModel)
  # The exit-time Tcl_Exit fault that ~Draw_Interpretor() triggers is specific to a static
  # link, where the opencascade[tcl] overlay merges libtcl into every consumer - the same
  # thing that makes Tcl_FindExecutable linkable there. Reuse the root's authoritative
  # static/dynamic switch (BUILD_SHARED_LIBS: Linux/macOS/Android/static -> OFF, Windows/
  # dynamic -> ON) instead of guessing a single triplet, so macOS static is covered and the
  # default Windows dynamic build stays excluded. PUBLIC, not INTERFACE: OcctCsg.cpp is
  # compiled by this very target.
  if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(HsBaSlicerCADModel PUBLIC HSBA_OCCT_STATIC_TCL)
  endif()
  set(HSBA_TEXT_CSG_ENABLED ON PARENT_SCOPE)
  message(STATUS "Text CSG (OCCT DRAW Test Harness): enabled")
  # Enabled together with the REST server is a deliberate risk decision, so it has to be visible:
  # every custom-pipeline job can be handed a CSG script by an HTTP client, and worker Tcl retains
  # the server user's OS permissions. AUTO resolves to OFF for exactly that combination; reaching
  # here means someone named -DHSBA_ENABLE_TEXT_CSG=ON anyway.
  if(HSBA_BUILD_REST_API)
    message(WARNING
      "Text CSG is enabled while HsBaSlicerRestServer is built: scripts run in a separate worker process, "
      "but still have the server user's OS permissions (including Tcl exec/open). This is not an OS sandbox; "
      "only enable it for trusted clients.")
  endif()
elseif(HSBA_REQUIRE_TEXT_CSG)
  # An OpenCASCADE package without the Draw module compiles and tests fine while every CSG
  # script fails at run time, so the degraded state has to be a deliberate choice rather
  # than something a stale vcpkg_installed tree or a restored binary cache slips in.
  if(TARGET TKDraw)
    set(HSBA_CSG_TKDRAW "present")
  else()
    set(HSBA_CSG_TKDRAW "missing")
  endif()
  message(STATUS "Text CSG (OCCT DRAW Test Harness): unavailable")
  message(FATAL_ERROR
      "Text CSG needs OpenCASCADE built with the 'tcl' feature of overlay-ports/opencascade, "
      "but the package in use has no DRAW Test Harness (OpenCASCADE_WITH_TCL='${OpenCASCADE_WITH_TCL}', "
      "TKDraw=${HSBA_CSG_TKDRAW}). Check that overlay-ports/opencascade/ is committed, that "
      "vcpkg-configuration.json still declares the overlay directory, and that OpenCASCADE was really "
      "rebuilt: a vcpkg_installed tree or a binary cache entry from before the overlay landed also "
      "triggers this. The dependency comes from the 'text-csg' vcpkg manifest feature (part of "
      "default-features), so check that it was not dropped along with copyleft. Configure with "
      "-DHSBA_REQUIRE_TEXT_CSG=OFF to accept the degraded build, or with -DHSBA_ENABLE_TEXT_CSG=OFF "
      "to leave text CSG out on purpose; a build with HSBA_BUILD_REST_API=ON starts from that "
      "second state through AUTO.")
else()
  # Asked for, not available, and the build said that is acceptable. Same masking flag as the
  # opted-out case above, for the same reason: the test suite has to be able to tell an intended
  # degradation from an accident, and USE_OCCT_DRAW stays undefined here too.
  target_compile_definitions(HsBaSlicerCADModel PUBLIC HSBA_TEXT_CSG_DISABLED)
  set(HSBA_TEXT_CSG_ENABLED OFF PARENT_SCOPE)
  message(STATUS "Text CSG (OCCT DRAW Test Harness): unavailable, accepted by HSBA_REQUIRE_TEXT_CSG=OFF")
endif()