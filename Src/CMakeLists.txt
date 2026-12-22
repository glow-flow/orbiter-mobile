# Copyright (c) Martin Schweiger
# Licensed under the MIT License
set(CMAKE_CXX_STANDARD 17)

add_subdirectory(Orbiter)
add_subdirectory(Orbitersdk)
add_subdirectory(Celbody)
if(NOT ANDROID AND NOT ORBITER_ANDROID)
	add_subdirectory(Vessel)
	add_subdirectory(Module)
	add_subdirectory(Plugin)
endif()
#add_subdirectory(Orbiter_ng)
