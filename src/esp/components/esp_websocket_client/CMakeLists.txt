# Vendored from ESP-IDF v4.4.7 (see README.md). Overrides the IDF component.
if(NOT CONFIG_WS_TRANSPORT AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    message(STATUS "Websocket transport is disabled so the esp_websocket_client component will not be built")
    idf_component_register()
    return()
endif()

idf_component_register(SRCS "esp_websocket_client.c"
                    INCLUDE_DIRS "include"
                    REQUIRES lwip esp-tls tcp_transport nghttp
                    PRIV_REQUIRES esp_timer)
