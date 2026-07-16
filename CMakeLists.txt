# Build as a MacroQuest custom plugin.
# Clone this repository to <MacroQuest>/plugins/MQ2Lockpick and configure
# MacroQuest with MQ_BUILD_CUSTOM_PLUGINS enabled.

include("../../src/Plugin.cmake")

add_library(MQ2Lockpick SHARED
    MQ2Lockpick.cpp
)

set_target_properties(MQ2Lockpick PROPERTIES
    FOLDER "custom/plugins"
)

target_Plugin_props(MQ2Lockpick)
