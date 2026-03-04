# Helper function to automatically scan for standard UI resources
# and embed them into the plugin via BinaryData
function(vibe_configure_resources target_name plugin_dir)
    set(resources_dir "${plugin_dir}/Resources")
    
    # Check if Resources directory exists
    if(EXISTS "${resources_dir}")
        # Initialize an empty list for binary data files
        set(binary_data_files "")
        set(has_knob_png 0)
        set(has_knob_svg 0)
        set(has_bg_png 0)
        set(has_bg_svg 0)

        # Check for specific files and set macros
        if(EXISTS "${resources_dir}/knob.png")
            list(APPEND binary_data_files "${resources_dir}/knob.png")
            set(has_knob_png 1)
        endif()

        if(EXISTS "${resources_dir}/knob.svg")
            list(APPEND binary_data_files "${resources_dir}/knob.svg")
            set(has_knob_svg 1)
        endif()

        if(EXISTS "${resources_dir}/bg.png")
            list(APPEND binary_data_files "${resources_dir}/bg.png")
            set(has_bg_png 1)
        endif()

        if(EXISTS "${resources_dir}/bg.svg")
            list(APPEND binary_data_files "${resources_dir}/bg.svg")
            set(has_bg_svg 1)
        endif()

        # If we found any assets, add them via juce_add_binary_data
        if(binary_data_files)
            # Create a unique binary data target name for this plugin
            set(binary_data_target "${target_name}_resources")
            
            # The API for juce_add_binary_data accepts the target name and then a list of files
            juce_add_binary_data(${binary_data_target} SOURCES ${binary_data_files})
            
            # Link the binary data target to the main target
            target_link_libraries(${target_name} INTERFACE ${binary_data_target})
            
            # Expose macros to the C++ code so it knows what assets exist
            target_compile_definitions(${target_name} INTERFACE
                VIBE_HAS_KNOB_PNG=${has_knob_png}
                VIBE_HAS_KNOB_SVG=${has_knob_svg}
                VIBE_HAS_BG_PNG=${has_bg_png}
                VIBE_HAS_BG_SVG=${has_bg_svg}
            )
        endif()
    else()
        # Even if the folder doesn't exist, we should set the macros to 0 to avoid undefined behavior
        target_compile_definitions(${target_name} INTERFACE
            VIBE_HAS_KNOB_PNG=0
            VIBE_HAS_KNOB_SVG=0
            VIBE_HAS_BG_PNG=0
            VIBE_HAS_BG_SVG=0
        )
    endif()
endfunction()
