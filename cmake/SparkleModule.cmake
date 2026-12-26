function(sparkle_find_prebuilt_archive target out_var)
    set(_archive "")
    if(SPARKLE_PREBUILT_DIR)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            set(_postfixes "d" "")
        else()
            set(_postfixes "" "d")
        endif()
        foreach(_postfix IN LISTS _postfixes)
            foreach(_candidate
                "${SPARKLE_PREBUILT_DIR}/lib${target}${_postfix}.a"
                "${SPARKLE_PREBUILT_DIR}/lib${target}${_postfix}.dll.a"
                "${SPARKLE_PREBUILT_DIR}/${target}${_postfix}.lib"
            )
                if(EXISTS "${_candidate}")
                    set(_archive "${_candidate}")
                    break()
                endif()
            endforeach()
            if(_archive)
                break()
            endif()
        endforeach()
    endif()
    set(${out_var} "${_archive}" PARENT_SCOPE)
endfunction()

function(sparkle_link_libraries target)
    set(_dependencies "")
    foreach(_arg IN LISTS ARGN)
        if(_arg MATCHES "^sparkle_[A-Za-z0-9_]+$")
            list(APPEND _dependencies "${_arg}")
        endif()
    endforeach()
    set_property(TARGET ${target} APPEND PROPERTY SPARKLE_MODULE_DEPENDENCIES ${_dependencies})

    get_target_property(_is_prebuilt ${target} SPARKLE_PREBUILT)
    if(_is_prebuilt)
        set(_scope PUBLIC)
        foreach(_arg IN LISTS ARGN)
            if(_arg STREQUAL "PUBLIC" OR _arg STREQUAL "PRIVATE" OR _arg STREQUAL "INTERFACE")
                set(_scope "${_arg}")
            elseif(_scope STREQUAL "PRIVATE")
                set_property(TARGET ${target} APPEND PROPERTY INTERFACE_LINK_LIBRARIES "$<LINK_ONLY:${_arg}>")
            else()
                set_property(TARGET ${target} APPEND PROPERTY INTERFACE_LINK_LIBRARIES "${_arg}")
            endif()
        endforeach()
    else()
        target_link_libraries(${target} ${ARGN})
    endif()
endfunction()

function(sparkle_configure_layer target export_name)
    set_target_properties(${target} PROPERTIES
        EXPORT_NAME ${export_name}
        OUTPUT_NAME ${target}
        CXX_EXTENSIONS OFF
        DEBUG_POSTFIX d
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    get_target_property(SPARKLE_TARGET_TYPE ${target} TYPE)
    if(SPARKLE_TARGET_TYPE STREQUAL "INTERFACE_LIBRARY")
        target_compile_features(${target} INTERFACE cxx_std_23)
        target_include_directories(${target}
            INTERFACE
                $<BUILD_INTERFACE:${SPARKLE_INCLUDE_DIR}>
                $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        )
        return()
    endif()

    target_compile_features(${target} PUBLIC cxx_std_23)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${SPARKLE_INCLUDE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${SPARKLE_SOURCE_DIR}
    )
    if(WIN32)
        target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX)
    endif()
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:RelWithDebInfo>:-gcodeview>
            $<$<CONFIG:Release>:-gcodeview>
        )
    elseif(MSVC)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:RelWithDebInfo>:/Z7>
            $<$<CONFIG:Release>:/Z7>
        )
    endif()
endfunction()

function(_sparkle_export_layer export_name out_var)
    if(export_name MATCHES "^([^:]+)::")
        set(${out_var} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    else()
        set(${out_var} "${export_name}" PARENT_SCOPE)
    endif()
endfunction()

function(sparkle_add_static_module target export_name)
    _sparkle_export_layer("${export_name}" _sparkle_layer)
    sparkle_find_prebuilt_archive(${target} _sparkle_prebuilt_archive)
    if(_sparkle_prebuilt_archive)
        add_library(${target} STATIC IMPORTED GLOBAL)
        add_library(sparkle::${export_name} ALIAS ${target})
        set_target_properties(${target} PROPERTIES
            IMPORTED_LOCATION "${_sparkle_prebuilt_archive}"
            IMPORTED_LINK_INTERFACE_LANGUAGES "CXX"
            INTERFACE_INCLUDE_DIRECTORIES "${SPARKLE_INCLUDE_DIR}"
            INTERFACE_COMPILE_FEATURES "cxx_std_23"
            SPARKLE_PREBUILT TRUE
            SPARKLE_MODULE_KIND "static"
            SPARKLE_MODULE_GRAPHICS "${SPARKLE_DEFINING_GRAPHICS_MODULES}"
            SPARKLE_MODULE_LAYER "${_sparkle_layer}"
        )
    else()
        add_library(${target} STATIC ${ARGN})
        add_library(sparkle::${export_name} ALIAS ${target})
        sparkle_configure_layer(${target} ${export_name})
        set_target_properties(${target} PROPERTIES
            SPARKLE_PREBUILT FALSE
            SPARKLE_MODULE_KIND "static"
            SPARKLE_MODULE_GRAPHICS "${SPARKLE_DEFINING_GRAPHICS_MODULES}"
            SPARKLE_MODULE_LAYER "${_sparkle_layer}"
        )
    endif()
    set_property(GLOBAL APPEND PROPERTY SPARKLE_MODULE_TARGETS "${target}")
endfunction()

function(sparkle_add_interface_module target export_name)
    _sparkle_export_layer("${export_name}" _sparkle_layer)
    add_library(${target} INTERFACE)
    add_library(sparkle::${export_name} ALIAS ${target})
    sparkle_configure_layer(${target} ${export_name})
    set_target_properties(${target} PROPERTIES
        SPARKLE_PREBUILT FALSE
        SPARKLE_MODULE_KIND "interface"
        SPARKLE_MODULE_GRAPHICS "${SPARKLE_DEFINING_GRAPHICS_MODULES}"
        SPARKLE_MODULE_LAYER "${_sparkle_layer}"
    )
    set_property(GLOBAL APPEND PROPERTY SPARKLE_MODULE_TARGETS "${target}")
endfunction()

function(sparkle_add_module_owned_files target type)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "sparkle_add_module_owned_files requires an existing module target: ${target}")
    endif()
    if(NOT type MATCHES "^(source|header|private-header|resource)$")
        message(FATAL_ERROR "Unsupported module file type: ${type}")
    endif()
    foreach(owned_path IN LISTS ARGN)
        if(IS_ABSOLUTE "${owned_path}")
            set(absolute_path "${owned_path}")
        else()
            set(absolute_path "${CMAKE_SOURCE_DIR}/${owned_path}")
        endif()
        if(NOT EXISTS "${absolute_path}")
            message(FATAL_ERROR "Owned module file does not exist: ${owned_path}")
        endif()
        file(RELATIVE_PATH relative_path "${CMAKE_SOURCE_DIR}" "${absolute_path}")
        set_property(TARGET "${target}" APPEND PROPERTY SPARKLE_MODULE_OWNED_FILES "${relative_path}|${type}")
    endforeach()
endfunction()

function(sparkle_write_module_graph path)
    get_property(module_targets GLOBAL PROPERTY SPARKLE_MODULE_TARGETS)
    set(lines "")
    foreach(target IN LISTS module_targets)
        get_target_property(kind ${target} SPARKLE_MODULE_KIND)
        get_target_property(graphics ${target} SPARKLE_MODULE_GRAPHICS)
        get_target_property(layer ${target} SPARKLE_MODULE_LAYER)
        if(NOT layer OR layer MATCHES "-NOTFOUND$")
            set(layer "")
        endif()
        get_target_property(dependencies ${target} SPARKLE_MODULE_DEPENDENCIES)
        if(NOT dependencies OR dependencies MATCHES "-NOTFOUND$")
            set(dependencies "")
        endif()
        string(REPLACE ";" " " dependencies "${dependencies}")
        string(APPEND lines "MODULE\t${target}\t${kind}\t${graphics}\t${dependencies}\t${layer}\n")
        get_target_property(module_sources ${target} SOURCES)
        if(module_sources AND NOT module_sources MATCHES "-NOTFOUND$")
            foreach(module_source IN LISTS module_sources)
                if(IS_ABSOLUTE "${module_source}")
                    set(source_path "${module_source}")
                else()
                    set(source_path "${CMAKE_CURRENT_SOURCE_DIR}/${module_source}")
                endif()
                file(RELATIVE_PATH relative_source "${CMAKE_CURRENT_SOURCE_DIR}" "${source_path}")
                if(relative_source MATCHES "^src/.*\\.cpp$")
                    string(APPEND lines "SOURCE\t${relative_source}\t${target}\n")
                endif()
            endforeach()
        endif()
        get_target_property(module_owned_files ${target} SPARKLE_MODULE_OWNED_FILES)
        if(module_owned_files AND NOT module_owned_files MATCHES "-NOTFOUND$")
            foreach(owned_entry IN LISTS module_owned_files)
                string(REPLACE "|" ";" owned_fields "${owned_entry}")
                list(GET owned_fields 0 owned_file)
                list(GET owned_fields 1 owned_type)
                if(owned_type STREQUAL "header")
                    string(APPEND lines "HEADER\t${owned_file}\t${target}\tpublic\n")
                elseif(owned_type STREQUAL "private-header")
                    string(APPEND lines "HEADER\t${owned_file}\t${target}\tprivate\n")
                elseif(owned_type STREQUAL "resource")
                    string(APPEND lines "RESOURCE\t${owned_file}\t${target}\n")
                else()
                    string(APPEND lines "SOURCE\t${owned_file}\t${target}\n")
                endif()
            endforeach()
        endif()
        get_target_property(module_headers ${target} SPARKLE_MODULE_HEADERS)
        if(module_headers AND NOT module_headers MATCHES "-NOTFOUND$")
            foreach(module_header IN LISTS module_headers)
                string(APPEND lines "HEADER\t${module_header}\t${target}\tpublic\n")
            endforeach()
        endif()
        get_target_property(module_resources ${target} SPARKLE_MODULE_RESOURCES)
        if(module_resources AND NOT module_resources MATCHES "-NOTFOUND$")
            foreach(module_resource IN LISTS module_resources)
                string(APPEND lines "RESOURCE\t${module_resource}\t${target}\n")
            endforeach()
        endif()
    endforeach()
    foreach(collection SPARKLE_CORE_TEST_TARGETS SPARKLE_GRAPHICS_TEST_TARGETS)
        get_property(test_targets GLOBAL PROPERTY ${collection})
        foreach(target IN LISTS test_targets)
            get_target_property(label ${target} SPARKLE_TEST_MODULE_LABEL)
            get_target_property(owner_module ${target} SPARKLE_TEST_MODULE_TARGET)
            if(NOT owner_module OR owner_module MATCHES "-NOTFOUND$")
                set(owner_module "")
            endif()
            get_target_property(test_layer ${target} SPARKLE_TEST_MODULE_LAYER)
            if(NOT test_layer OR test_layer MATCHES "-NOTFOUND$")
                set(test_layer "")
            endif()
            get_target_property(dependencies ${target} SPARKLE_TEST_DEPENDENCIES)
            if(NOT dependencies OR dependencies MATCHES "-NOTFOUND$")
                set(dependencies "")
            endif()
            string(REPLACE ";" " " dependencies "${dependencies}")
            string(APPEND lines "TEST\t${target}\t${label}\t${owner_module}\t${dependencies}\t${test_layer}\n")
            get_target_property(test_source_dir ${target} SOURCE_DIR)
            get_target_property(test_sources ${target} SOURCES)
            if(test_source_dir AND test_sources AND NOT test_sources MATCHES "-NOTFOUND$")
                foreach(test_source IN LISTS test_sources)
                    if(IS_ABSOLUTE "${test_source}")
                        set(test_source_path "${test_source}")
                    else()
                        set(test_source_path "${test_source_dir}/${test_source}")
                    endif()
                    file(RELATIVE_PATH relative_test_source "${CMAKE_CURRENT_SOURCE_DIR}" "${test_source_path}")
                    if(relative_test_source MATCHES "^src/.*/tests/.*\\.(cpp|hpp|h)$" OR
                       relative_test_source MATCHES "^tests/(support|common)/.*\\.(cpp|hpp|h)$")
                        string(APPEND lines "TEST_SOURCE\t${relative_test_source}\t${label}\n")
                    endif()
                endforeach()
            endif()
        endforeach()
    endforeach()
    file(WRITE "${path}" "${lines}")
endfunction()

function(sparkle_collect_install_targets compiled_out interface_out)
    get_property(module_targets GLOBAL PROPERTY SPARKLE_MODULE_TARGETS)
    set(compiled_targets)
    set(interface_targets)
    foreach(target IN LISTS module_targets)
        get_target_property(kind "${target}" SPARKLE_MODULE_KIND)
        if(kind STREQUAL "interface")
            list(APPEND interface_targets "${target}")
        else()
            list(APPEND compiled_targets "${target}")
        endif()
    endforeach()
    set(${compiled_out} "${compiled_targets}" PARENT_SCOPE)
    set(${interface_out} "${interface_targets}" PARENT_SCOPE)
endfunction()

function(sparkle_register_module_tests module_target)
    if(NOT TARGET "${module_target}")
        message(FATAL_ERROR "sparkle_register_module_tests requires an existing module target: ${module_target}")
    endif()
    if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
        set_property(GLOBAL APPEND PROPERTY SPARKLE_MODULE_TEST_DIRS
            "${CMAKE_CURRENT_SOURCE_DIR}/tests|${module_target}"
        )
    endif()
endfunction()

function(sparkle_add_module_headers target)
    set_property(TARGET ${target} APPEND PROPERTY SPARKLE_MODULE_HEADERS ${ARGN})
endfunction()
