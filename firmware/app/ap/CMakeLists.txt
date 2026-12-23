set(incs
    ./main/ipc
    ./main/fs
    ./main/common
    ./main/boards
    ./main/system_manager
    ./main/env
    ./main/net_config
    ./main/ap_config/inc
    ./main/dialog
    ./main/ota
    ./main/protocols
    ./main/ui
)

set(srcs
    ./ap_main.c

    ./main/ipc/app_ipc.c
    ./main/fs/app_vfs.c
    ./main/boards/boards.c
    ./main/boards/crash.c
    ./main/system_manager/system_manager.c
    ./main/env/env_module.c
    ./main/net_config/net_config.c
    ./main/ota/ota_module.c
    ./main/protocols/protocol.c
    ./main/dialog/dialog_module.c
    ./main/ui/lcd_qspi_co5300.c

    ./main/ap_config/src/apconfig_example.c
    ./main/ap_config/src/webnet.c
    ./main/ap_config/src/wn_mimetype.c
    ./main/ap_config/src/wn_module.c
    ./main/ap_config/src/wn_request.c
    ./main/ap_config/src/wn_session.c
    ./main/ap_config/src/wn_utils.c
    ./main/ap_config/module/wn_module_asp.c
    ./main/ap_config/module/wn_module_auth.c
    ./main/ap_config/module/wn_module_cgi.c
    ./main/ap_config/module/wn_module_index.c
    ./main/ap_config/module/wn_module_alias.c
    ./main/ap_config/module/wn_module_log.c
    ./main/ap_config/module/wn_module_upload.c
    ./main/ap_config/module/wn_module_ssi.c
    ./main/ap_config/module/wn_module_dav.c
)

set(priv_req 
    bk_cli
    json
    media_service
    multimedia
    bk_camera
    bk_audio
    lwip_intf_v2_1
    webclient
    psa_mbedtls
    paho-mqtt
    wanson
    wanson_armino
    bk_video_player
    bk_app_camera
    bk_app_audio
    bk_app_asr
    hmac
    lvgl
    bk_motor
    ota
)

if (CONFIG_APP_CLI)
    list(APPEND incs ./main/cli)
    list(APPEND srcs 
        ./main/cli/cli_app.c
        ./main/cli/cli_app_boards.c
        ./main/cli/cli_app_env.c
        ./main/cli/cli_app_voice.c
        ./main/cli/cli_app_dialog.c
        ./main/cli/cli_app_lcd.c
    )
endif()

if (CONFIG_APP_CLI AND CONFIG_ASR_SERVICE)
    list(APPEND srcs ./main/cli/cli_app_asr_auth.c)
endif()

if (CONFIG_AUDIO_PLAYER)
    list(APPEND srcs ./main/cli/cli_app_player.c)
endif()

if (CONFIG_BUTTON)
    list(APPEND incs ./main/key)
    list(APPEND srcs ./main/key/app_key.c)
endif()

if (CONFIG_PROTOCOL_USE_WSS)
    list(APPEND srcs ./main/protocols/protocol_websocket.c)
endif()

if (CONFIG_PROTOCOL_USE_MQTT)
    list(APPEND srcs ./main/protocols/protocol_mqtt.c)
endif()

if (CONFIG_PROTOCOL_IOT_MCP)
    list(APPEND incs ./main/iot)
    list(APPEND srcs
        ./main/iot/iot_devices.c
        ./main/iot/iot_volume.c
        ./main/protocols/mcp_property.c
        ./main/protocols/mcp_server.c
    )
endif()

if (CONFIG_IOT_DEV_CAMERA)
    list(APPEND srcs ./main/iot/iot_camera.c)
endif()

if (CONFIG_LCD)
    list(APPEND incs ./main/ui ./main/sense)
    list(APPEND srcs ./main/sense/mic_level.c ./main/sense/i2c_bus.c ./main/sense/imu_qmi8658.c ./main/sense/battery.c)
    if (CONFIG_PROTOCOL_IOT_MCP)
        list(APPEND srcs ./main/iot/iot_desk.c)
    endif()
    list(APPEND srcs ./main/ui/display_module.c)
    list(APPEND srcs ./main/ui/app_ui_status.c)
    list(APPEND srcs ./main/ui/app_ui_face.c)
    list(APPEND srcs ./main/ui/face_draw.c)
    list(APPEND srcs ./main/ui/countdown.c ./main/ui/speech.c ./main/ui/chime_mp3.c)
    list(APPEND srcs ./main/ui/mac_draw.c)
    list(APPEND srcs ./main/ui/font_pix16.c)
    list(APPEND srcs ./main/ui/font_cn_28.c)
    list(APPEND srcs ./main/ui/touch_cst820.c)
endif()

armino_component_register(SRCS "${srcs}" INCLUDE_DIRS "${incs}" PRIV_REQUIRES "${priv_req}")

# Frames start in step with the panel's TE signal, see lcd_qspi_co5300.c
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=bk_lcd_qspi_frame_display")
# A crash restarts at once instead of printing all memory, see crash.c
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=bk_psram_heap_dump_data" "-Wl,--wrap=os_dump_memory_stats")

