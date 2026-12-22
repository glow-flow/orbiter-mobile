# Copyright (c) Gondos
# Licensed under the MIT License
if(NOT ANDROID AND NOT ORBITER_ANDROID)
    find_package(OpenGL REQUIRED)
    find_package(Fontconfig)
    find_package(Freetype REQUIRED)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${ORBITER_BINARY_PLUGIN_DIR})
file(GLOB OGL_SHADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.vs ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.fs ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.inc)

install(FILES ${OGL_SHADERS}
    DESTINATION ${ORBITER_INSTALL_ROOT_DIR}/Modules/OGLClient
)

set(OGLCLIENT_SOURCES
    Shader.cpp CelSphere.cpp Renderer.cpp VertexBuffer.cpp Scene.cpp imgui_impl_opengl3.cpp Light.cpp
    OGLCamera.cpp OGLMesh.cpp MeshManager.cpp VObject.cpp VVessel.cpp Texture.cpp VPlanet.cpp VStar.cpp ztreemgr.cpp
    TileMgr.cpp SurfMgr.cpp RingMgr.cpp HazeMgr.cpp CloudMgr.cpp tilemgr2.cpp surfmgr2.cpp tilelabel.cpp
    VBase.cpp cloudmgr2.cpp OGLClient.cpp Particle.cpp CSphereMgr.cpp spherepatch.cpp OGLPad.cpp nanovg/src/nanovg.c
    SOIL2/srcs/etc1_utils.c SOIL2/srcs/image_DXT.c SOIL2/srcs/image_helper.c SOIL2/srcs/SOIL2.c
    ${EXTERN_DIR}/libnsbmp/src/libnsbmp.c
)
if(NOT ANDROID AND NOT ORBITER_ANDROID)
    list(APPEND OGLCLIENT_SOURCES glad.c)
endif()

add_library(OGLClient SHARED ${OGLCLIENT_SOURCES})

if(ANDROID OR ORBITER_ANDROID)
    target_compile_definitions(OGLClient
        PRIVATE
            IMGUI_IMPL_OPENGL_ES3=1
            ORBITER_GLES3=1
            ORBITER_USE_SDL2=1
            NVG_NO_STB=1
            FONS_USE_FREETYPE=1
    )
    target_compile_options(OGLClient
        PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:-include;${CMAKE_SOURCE_DIR}/android/compat/android_gles3_glad.h>
    )
    target_include_directories(OGLClient
        PUBLIC ${ORBITER_BINARY_SDK_DIR}/include
        PUBLIC SOIL2/incs
        PUBLIC ${EXTERN_DIR}/libnsbmp/include
    )
    target_link_libraries(OGLClient
        ${ORBITER_SDK_LIB}
        Orbiter_server
        SDL2::SDL2-static
        freetype
        GLESv3
        EGL
        log
        android
    )
else()
    target_compile_definitions(OGLClient
        PRIVATE
            NVG_NO_STB=1 FONS_USE_FREETYPE=1
    )
    target_include_directories(OGLClient
        PUBLIC ${ORBITER_BINARY_SDK_DIR}/include
        PUBLIC SOIL2/incs
        PUBLIC ${EXTERN_DIR}/libnsbmp/include
        PUBLIC ${FREETYPE_INCLUDE_DIRS}
    )
    target_link_libraries(OGLClient
        ${ORBITER_SDK_LIB}
        Fontconfig::Fontconfig
        GL
    )
endif()

add_dependencies(OGLClient
	${OrbiterTgt}
	Orbitersdk
)

set_target_properties(OGLClient
	PROPERTIES
	FOLDER Modules
)

# Installation
install(TARGETS OGLClient
#	RUNTIME
	DESTINATION ${ORBITER_INSTALL_PLUGIN_DIR}
)
