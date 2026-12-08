add_library(HsBaSlicerUtils STATIC
	pch_headers.hpp
	app_config.hpp
	app_config.cpp
	struct_concepts.hpp
	struct_json.hpp
	struct_xml.hpp
	LuaNewObject.hpp
	LuaSandbox.hpp
	LuaAnyObject.hpp
	LuaAnyObject.cpp
	LuaDllLoader.hpp
	LuaDllLoader.cpp
	Graph.hpp
	AreaGraph.hpp
)

find_package(boost_date_time CONFIG REQUIRED)

target_link_libraries(HsBaSlicerUtils PUBLIC
	Boost::date_time
	HsBaSlicerBase
	HsBaSlicerFileOperator
	rapidjson
	tinyxml2::tinyxml2
	yaml-cpp::yaml-cpp
	${LUA_LIBRARIES}
)

find_package(Lua REQUIRED)

target_include_directories(HsBaSlicerUtils PRIVATE ${LUA_INCLUDE_DIR})

target_precompile_headers(HsBaSlicerUtils PRIVATE pch_headers.hpp)