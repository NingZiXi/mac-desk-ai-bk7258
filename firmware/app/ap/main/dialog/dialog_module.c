#include "components/log.h"

#include "env_module.h"
#if CONFIG_LCD
#include "countdown.h"
#endif
#include "dialog_module.h"
#include "system_manager.h"
// #include "vad_module.h"
#include "protocol.h"
#include "bk_app_audio.h"

#define TAG "dialog"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

#if CONFIG_DUMP_AUDIO_TO_VFS
#include "components/bk_audio/audio_utils/vfs_util.h"

static struct vfs_util g_mic_dump_handle = {0};
#define MIC_DUMP_PCM_FILE     "/sd0/dialog_mic_dump.pcm"
#define MIC_DUMP_OPUS_FILE    "/sd0/dialog_mic_dump.opus"

static void _dialog_data_dump_open(void)
{
    bk_err_t ret = BK_OK;
    dialog_module_t *module = dialog_module_instance();
    char *file_name = NULL;

    if (module->m_mic_enc_type == AUDIO_ENC_TYPE_OPUS) {
        file_name = MIC_DUMP_OPUS_FILE;
    } else {
        file_name = MIC_DUMP_PCM_FILE;
    }

    LOGI("dump file name: %s\r\n", file_name);

    ret = vfs_util_create(&g_mic_dump_handle, file_name);
    if (BK_OK != ret) {
        LOGE("create dump file fail, ret: %d\r\n", ret);
        return;
    }
}

static void _dialog_data_dump_close(void)
{
    vfs_util_destroy(&g_mic_dump_handle);
    memset(&g_mic_dump_handle, 0, sizeof(g_mic_dump_handle));
}

static void _dialog_data_dump_mic_data(void *data, uint32_t size)
{
    uint16_t frame_len = size;
    dialog_module_t *module = dialog_module_instance();
    
    if (module->m_dump_is_start) {
        if (module->m_mic_enc_type == AUDIO_ENC_TYPE_OPUS) {
            // 2Byte len + NByte data
            vfs_util_tx_data(&g_mic_dump_handle, (uint8_t *)&frame_len, sizeof(frame_len));
            vfs_util_tx_data(&g_mic_dump_handle, data, size);
        } else {
            vfs_util_tx_data(&g_mic_dump_handle, data, size);
        }
    }
}

#define DIALOG_DATA_DUMP_OPEN()                        _dialog_data_dump_open()
#define DIALOG_DATA_DUMP_CLOSE()                       _dialog_data_dump_close()
#define DIALOG_DATA_DUMP_MIC_DATA(data, len)           _dialog_data_dump_mic_data(data, len)

#else

#define DIALOG_DATA_DUMP_OPEN()
#define DIALOG_DATA_DUMP_CLOSE()
#define DIALOG_DATA_DUMP_MIC_DATA(data, len)

#endif  //CONFIG_DUMP_AUDIO_TO_VFS

static void _dump_data_start(void)
{
    dialog_module_t *module = dialog_module_instance();

    if (module->m_dump_is_start) {
        LOGE("dump already started\r\n");
        return;
    }
    
    DIALOG_DATA_DUMP_OPEN();

    module->m_dump_is_start = true;
    
    LOGI("dump start success\r\n");

    return;
}

static void _dump_data_stop(void)
{
    dialog_module_t *module = dialog_module_instance();
    
    if (!module->m_dump_is_start) {
        LOGE("dump not started\r\n");
        return;
    }
   
    module->m_dump_is_start = false;

    DIALOG_DATA_DUMP_CLOSE();

    LOGI("dump stop success\r\n");

    return;
}

static int _mic_data_callback(unsigned char *data, unsigned int size, void *args)
{
    system_manager_module_t *system_module = system_manager_instance();
    system_status_e system_status = system_module->get_system_status();

    DIALOG_DATA_DUMP_MIC_DATA(data, size);

#if CONFIG_PROTOCOL_USE_WSS
    if (SYSTEM_STATUS_RECORDING == system_status) //录音态
#elif CONFIG_PROTOCOL_USE_MQTT
    //LOGD("[%s][%d]system_status:%d\r\n", __FUNCTION__, __LINE__, system_status);
    if (SYSTEM_STATUS_SERV_CONNECT_OK <= system_status) //配网完成态
#endif
    {
        protocol_instance()->sendAudio((uint8_t*)data, size);
    }

    return BK_OK;
}

static void _asr_result_callback(uint32_t param)
{
    char *result = (char *)param;
    
    LOGI("asr result: %s\n", result);

    if (os_strcmp(result, DEV_WAKE_WORD) == 0) {
        LOGD("wake word detected\n");
        system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_DIALOG_START);
    }
}

#if CONFIG_VAD
static int _vad_state_update_cb(int32_t vad_state)
{
    LOGI("vad state: %d\n", vad_state);

    if (vad_state == VAD_SPEECH_START) {
        LOGE("start record\r\n");
        system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_RECORD_START);
    } else if (vad_state == VAD_SPEECH_END) {
        LOGE("stop record\r\n");
        system_manager_instance()->send_msg_by_event(SYSTEM_EVENT_RECORD_END);
    }

    return 0;
}
#endif

#if CONFIG_AUDIO_PLAYER
static void _audio_player_event_handler(audio_player_event_type_t event, void *extra_info, void *args)
{
    (void)extra_info;
    (void)args;

    switch (event) {
        case AUDIO_PLAYER_EVENT_SONG_FINISH:
            CLI_LOGI("Song finished\n");
            break;

        case AUDIO_PLAYER_EVENT_SONG_START:
            CLI_LOGI("Song started\n");
            break;

        case AUDIO_PLAYER_EVENT_SONG_PAUSE:
            CLI_LOGI("Song paused\n");
            break;

        case AUDIO_PLAYER_EVENT_SONG_RESUME:
            CLI_LOGI("Song resumed\n");
            break;

        case AUDIO_PLAYER_EVENT_SONG_FAILURE:
            CLI_LOGI("Song playback failed\n");
            break;
 
        case AUDIO_PLAYER_EVENT_SONG_TICK:
            if (extra_info != NULL)
            {
                int second = *((int *)extra_info);
                CLI_LOGI("Song tick, %d\n", second);
            }
            break;

        case AUDIO_PLAYER_EVENT_SEEK_COMPLETE:
            CLI_LOGI("Seek complete event received\n");
            break;

        default:
            break;
    }
}
#endif

static s32 _dialog_init(void)
{
    dialog_module_t *module = dialog_module_instance();
    bk_err_t ret = BK_FAIL;

    if (module->m_is_init) {
        return BK_OK;
    }

    app_audio_config_t cfg = DEFAULT_APP_AUDIO_CONFIG();
    cfg.pa_ctrl_gpio = SPEAKER_PA_GPIO;
    cfg.pa_on_level = 1;
    // mac-desk-ai: the board has one mic (MIC1); MICP2/MICN2 are not connected, so there is no
    // hardware echo reference. Use software AEC (reference = playback data, mono ADC).
    cfg.aec_mode = AEC_MODE_SOFTWARE;
#if CONFIG_AUDIO_PLAYER
    cfg.audio_player_enable = true;
    cfg.audio_player_event_cb = _audio_player_event_handler;
#endif
#if CONFIG_PLAYER_SERVICE
    cfg.prompt_tone_enable = true;
    cfg.prompt_tone_dec_type = AUDIO_DEC_TYPE_MP3;  // for sounds in memory; files go by their extension
#endif
    cfg.dec_type = AUDIO_DEC_TYPE_OPUS;
    cfg.spk_sample_rate = SPK_SAMPLE_RATE;
    cfg.spk_frame_duration = SPK_FRAME_DURATION;
    cfg.enc_type = AUDIO_ENC_TYPE_OPUS;
    cfg.mic_sample_rate = MIC_SAMPLE_RATE;
    cfg.mic_rx_cb = _mic_data_callback;
#if CONFIG_WANSON_ARMINO_ASR
    cfg.asr_frame_size = 960; // Wanson_ASR_Recog 一帧 30ms，16000*30/1000*2=960
#elif CONFIG_BEKEN_KWS
    cfg.asr_frame_size = 1280; // Beken KWS asr 一帧 40ms，16000*40/1000*2=1280
#endif
    cfg.asr_result_cb = _asr_result_callback;
#if CONFIG_VAD
    cfg.vad_enable = false;  // mac-desk-ai: local VAD (eng threshold 3000) never fires with our mic level and gates the encoder; let the server VAD (listen auto) decide
    cfg.vad_state_cb = _vad_state_update_cb;
#endif
    ret = bk_app_audio_init(&cfg);
    if (BK_OK != ret) {
        LOGE("app voice init fail, ret: %d\r\n", ret);
        return ret;
    }

    if (env_module_instance()->getSpkInfo(&module->m_spk_volume) != 0 ) {
        LOGI("get spk volume fail, set default volume %d\r\n", DEFAULT_SPK_VOL);
        module->m_spk_volume = DEFAULT_SPK_VOL;
        env_module_instance()->setSpkInfo(&module->m_spk_volume);
    }

    // mac-desk-ai: something in the pipeline drops the mic digital gain to 0x1f (-21 dB) after init; force it back
    // Analog gain only uses the low 4 bits (0x0f = max; 0x10/0x20 read as 0). 0x3f measured no more signal
    // than 0x0f, just a larger DC offset, so use 0x0f.
    bk_app_audio_set_mic_gain(0x0f, 0x39);  // max analog, +12 dB digital (6 dB headroom; DRC adds the rest)

    ret = bk_app_audio_set_volume(module->m_spk_volume);
    if (BK_OK != ret) {
        LOGE("set spk volume fail, ret: %d\r\n", ret);
    }
    
    module->m_mic_enc_type = cfg.enc_type;
    module->m_is_init = true;
    LOGI("init success\r\n");
    return BK_OK;
}

static s32 _dialog_start(void)
{
    dialog_module_t *module = dialog_module_instance();

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return BK_FAIL;
    }

    module->speaker_pa_control(true);
    LOGI("start success\r\n");
    return BK_OK;
}

static s32 _dialog_stop(void)
{
    dialog_module_t *module = dialog_module_instance();

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return BK_FAIL;
    }

    module->speaker_pa_control(false);
    LOGI("stop success\r\n");
    return BK_OK;
}

static s32 _dialog_deinit(void)
{
    dialog_module_t *module = dialog_module_instance();
    bk_err_t ret = BK_FAIL;

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return ret;
    }

    _dump_data_stop();

    ret = bk_app_audio_deinit();
    if (BK_OK != ret) {
        LOGE("app voice deinit fail, ret: %d\r\n", ret);
        return ret;
    }

    module->m_is_init = false;
    LOGI("deinit success\r\n");
    return BK_OK;
}

static s32 _dialog_write_speaker_data(u8 *speaker_data, uint32 speaker_data_len)
{
    dialog_module_t *module = dialog_module_instance();
    s32 ret = 0;

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return BK_FAIL;
    }

    LOGI("play data fill %d byte\r\n", speaker_data_len);

    ret = bk_app_audio_write_data(speaker_data, speaker_data_len);
    if (ret < 0) {
        LOGE("speaker write data fail, ret: %d\r\n", ret);
    }

    return ret;
}

static void _dialog_speaker_control(bool onoff)
{
    static int val = -1;

    if (val != onoff) {
        val = onoff;
        if (onoff) {
            LOGI("PA on\r\n");
            bk_app_audio_pa_control(true);
        } else {
            LOGI("PA off\r\n");
            bk_app_audio_pa_control(false);
        }
    }
}

static s32 _dialog_speaker_play_abort(void)
{
    dialog_module_t *module = dialog_module_instance();
    s32 ret = BK_FAIL;

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return ret;
    }

    _dialog_speaker_control(false);   //关闭功放
    LOGI("speaker play abort success\r\n");
    return BK_OK;
}

static void _dialog_set_spk_volume(u8 volume)
{
    if (BK_OK == bk_app_audio_set_volume(volume)) {
        LOGI("speaker volume: %d\r\n", volume);
        dialog_module_instance()->m_spk_volume = volume;
        env_module_instance()->setSpkInfo(&(dialog_module_instance()->m_spk_volume));
    } else {
        LOGE("set spk volume fail\r\n");
    }
}

static void _dialog_speaker_play_chime(void)
{
#if CONFIG_LCD
    if (!dialog_module_instance()->m_is_init) {
        return;
    }
    if (BK_OK != bk_app_audio_play_prompt_tone(PLAYER_URI_TYPE_ARRAY, (char *)chime_mp3, chime_mp3_len)) {
        LOGE("play chime fail\r\n");
    }
#endif
}

static void _dialog_speaker_play_prompt_tone(char *path)
{
    dialog_module_t *module = dialog_module_instance();
    bk_err_t ret = BK_FAIL;

    if (!module->m_is_init) {
        LOGE("module don't init\r\n");
        return;
    }

    if (path == NULL) {
        LOGE("path is NULL\r\n");
        return;
    }

    ret = bk_app_audio_play_prompt_tone(PLAYER_URI_TYPE_VFS, path, strlen(path));
    if (ret < 0) {
        LOGE("speaker play prompt tone fail, ret: %d\r\n", ret);
    }

    return;
}

static dialog_module_t g_dialog_module =
{
    .m_is_init = false,
    
    .super.init = _dialog_init,
    .super.start = _dialog_start,
    .super.stop = _dialog_stop,
    .super.deinit = _dialog_deinit,

    .write_speaker_data = _dialog_write_speaker_data,
    .speaker_pa_control = _dialog_speaker_control,
    .speaker_play_abort = _dialog_speaker_play_abort,
    .speaker_set_volume = _dialog_set_spk_volume,
    .speaker_play_prompt_tone = _dialog_speaker_play_prompt_tone,
    .speaker_play_chime = _dialog_speaker_play_chime,

    .dump_data_start    = _dump_data_start,
    .dump_data_stop     = _dump_data_stop,
};

dialog_module_t *dialog_module_instance(void)
{
    return &g_dialog_module;
}