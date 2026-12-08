#include <esp_timer.h>
#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/oled_display.h"
#include "system_reset.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "mcp_server.h"
#include "lamp_controller.h"
#include "led/single_led.h"
#include "assets/lang_config.h"

#include <esp_log.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>

#ifdef SH1106
#include <esp_lcd_panel_sh1106.h>
#endif

#define TAG "CompactWifiBoard"

class CompactWifiBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t display_i2c_bus_;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    Display* display_ = nullptr;
    Button boot_button_;
    Button touch_button_;
    Button volume_up_button_;
    Button volume_down_button_;

    void InitializeDisplayI2c() {
        i2c_master_bus_config_t bus_config = {
            .i2c_port = (i2c_port_t)0,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &display_i2c_bus_));
    }

    void InitializeSsd1306Display() {
        // SSD1306 config
        esp_lcd_panel_io_i2c_config_t io_config = {
            .dev_addr = 0x3C,
            .scl_speed_hz = 400 * 1000,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
        };

        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(display_i2c_bus_, &io_config, &panel_io_));

        ESP_LOGI(TAG, "Install SSD1306 driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_NC;
        panel_config.bits_per_pixel = 1;

        esp_lcd_panel_ssd1306_config_t ssd1306_config = {
            .height = static_cast<uint8_t>(DISPLAY_HEIGHT),
        };
        panel_config.vendor_config = &ssd1306_config;

#ifdef SH1106
        ESP_ERROR_CHECK(esp_lcd_new_panel_sh1106(panel_io_, &panel_config, &panel_));
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_));
#endif
        ESP_LOGI(TAG, "SSD1306 driver installed");

        // Reset the display
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
        if (esp_lcd_panel_init(panel_) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize display");
            display_ = new NoDisplay();
            return;
        }
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_, false));

        // Set the display to on
        ESP_LOGI(TAG, "Turning display on");
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));

        display_ = new OledDisplay(panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
        touch_button_.OnPressDown([this]() {
            Application::GetInstance().StartListening();
        });
        touch_button_.OnPressUp([this]() {
            Application::GetInstance().StopListening();
        });

        volume_up_button_.OnClick([this]() {
            auto codec = GetAudioCodec();
            auto volume = codec->output_volume() + 10;
            if (volume > 100) {
                volume = 100;
            }
            codec->SetOutputVolume(volume);
            GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
        });

        volume_up_button_.OnLongPress([this]() {
            GetAudioCodec()->SetOutputVolume(100);
            GetDisplay()->ShowNotification(Lang::Strings::MAX_VOLUME);
        });

        volume_down_button_.OnClick([this]() {
            auto codec = GetAudioCodec();
            auto volume = codec->output_volume() - 10;
            if (volume < 0) {
                volume = 0;
            }
            codec->SetOutputVolume(volume);
            GetDisplay()->ShowNotification(Lang::Strings::VOLUME + std::to_string(volume));
        });

        volume_down_button_.OnLongPress([this]() {
            GetAudioCodec()->SetOutputVolume(0);
            GetDisplay()->ShowNotification(Lang::Strings::MUTED);
        });
    }

    // 物联网初始化，逐步迁移到 MCP 协议
    void InitializeTools() {
        static LampController lamp(LAMP_GPIO);
        // 1. Khởi tạo 6 chân GPIO (4 đèn + 2 quạt) ở trạng thái TẮT (0)
static const gpio_num_t kLampPins[4] = {LAMP_1_GPIO, LAMP_2_GPIO, LAMP_3_GPIO, LAMP_4_GPIO};
static const gpio_num_t kFanPins[2]  = {FAN_1_GPIO, FAN_2_GPIO};

for (int i = 0; i < 4; i++) {
    gpio_reset_pin(kLampPins[i]);
    gpio_set_direction(kLampPins[i], GPIO_MODE_OUTPUT);
    gpio_set_level(kLampPins[i], 0);
}
for (int i = 0; i < 2; i++) {
    gpio_reset_pin(kFanPins[i]);
    gpio_set_direction(kFanPins[i], GPIO_MODE_OUTPUT);
    gpio_set_level(kFanPins[i], 0);
}

// Cấu trúc dữ liệu xử lý hẹn giờ chạy ngầm (One-shot timer)
struct DeviceTimerTask {
    gpio_num_t pin;
    int target_state;
    esp_timer_handle_t timer_handle;
};

auto schedule_gpio_action = [](gpio_num_t pin, bool state, int delay_seconds) {
    if (delay_seconds <= 0) {
        gpio_set_level(pin, state ? 1 : 0);
        return;
    }
    auto* task = new DeviceTimerTask{pin, state ? 1 : 0, nullptr};
    esp_timer_create_args_t timer_args = {
        .callback = [](void* arg) {
            auto* t = static_cast<DeviceTimerTask*>(arg);
            gpio_set_level(t->pin, t->target_state);
            esp_timer_delete(t->timer_handle);
            delete t;
        },
        .arg = task,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "dev_timer"
    };
    if (esp_timer_create(&timer_args, &task->timer_handle) == ESP_OK) {
        esp_timer_start_once(task->timer_handle, (uint64_t)delay_seconds * 1000000ULL);
    } else {
        delete task;
    }
};

auto& mcp_server = McpServer::GetInstance();

// 2. Công cụ điều khiển & hẹn giờ từng ĐÈN (Có ánh xạ tên gợi nhớ)
mcp_server.AddTool("self.lamp.control",
    "Bật hoặc tắt một đèn cụ thể theo tên gọi hoặc số thứ tự (1-4), hỗ trợ hẹn giờ (delay_seconds). "
    "Danh sách ánh xạ tên đèn: "
    "1 = đèn phòng khách (đèn chính, đèn trần); "
    "2 = đèn bàn (đèn làm việc, đèn học); "
    "3 = đèn ngủ (đèn đầu giường); "
    "4 = đèn hành lang (đèn ban công, đèn bếp). "
    "Tham số: index (1-4), state (true=bật, false=tắt), delay_seconds (số giây trì hoãn, mặc định 0).",
    PropertyList({
        Property("index", kPropertyTypeInteger, 1, 4),
        Property("state", kPropertyTypeBoolean),
        Property("delay_seconds", kPropertyTypeInteger, 0, 0, 86400)
    }),
    [schedule_gpio_action](const PropertyList& properties) -> ReturnValue {
        int index = properties["index"].value<int>();
        bool state = properties["state"].value<bool>();
        int delay = properties["delay_seconds"].value<int>();
        schedule_gpio_action(kLampPins[index - 1], state, delay);
        return true;
    });

// 3. Công cụ điều khiển & hẹn giờ TẤT CẢ ĐÈN
mcp_server.AddTool("self.lamp.control_all",
    "Bật hoặc tắt toàn bộ 4 đèn cùng lúc, có hỗ trợ hẹn giờ (delay_seconds). "
    "Tham số: state (true=bật tất cả, false=tắt tất cả), delay_seconds (mặc định 0).",
    PropertyList({
        Property("state", kPropertyTypeBoolean),
        Property("delay_seconds", kPropertyTypeInteger, 0, 0, 86400)
    }),
    [schedule_gpio_action](const PropertyList& properties) -> ReturnValue {
        bool state = properties["state"].value<bool>();
        int delay = properties["delay_seconds"].value<int>();
        for (int i = 0; i < 4; i++) {
            schedule_gpio_action(kLampPins[i], state, delay);
        }
        return true;
    });

// 4. Công cụ điều khiển & hẹn giờ từng QUẠT (Có ánh xạ tên gợi nhớ)
mcp_server.AddTool("self.fan.control",
    "Bật hoặc tắt một quạt cụ thể theo tên gọi hoặc số thứ tự (1-2), hỗ trợ hẹn giờ (delay_seconds). "
    "Danh sách ánh xạ tên quạt: "
    "1 = quạt phòng khách (quạt đứng, quạt cây); "
    "2 = quạt phòng ngủ (quạt treo tường, quạt giường). "
    "Tham số: index (1-2), state (true=bật, false=tắt), delay_seconds (mặc định 0).",
    PropertyList({
        Property("index", kPropertyTypeInteger, 1, 2),
        Property("state", kPropertyTypeBoolean),
        Property("delay_seconds", kPropertyTypeInteger, 0, 0, 86400)
    }),
    [schedule_gpio_action](const PropertyList& properties) -> ReturnValue {
        int index = properties["index"].value<int>();
        bool state = properties["state"].value<bool>();
        int delay = properties["delay_seconds"].value<int>();
        schedule_gpio_action(kFanPins[index - 1], state, delay);
        return true;
    });

// 5. Công cụ điều khiển & hẹn giờ TẤT CẢ QUẠT
mcp_server.AddTool("self.fan.control_all",
    "Bật hoặc tắt toàn bộ 2 quạt cùng lúc, có hỗ trợ hẹn giờ (delay_seconds). "
    "Tham số: state (true=bật tất cả, false=tắt tất cả), delay_seconds (mặc định 0).",
    PropertyList({
        Property("state", kPropertyTypeBoolean),
        Property("delay_seconds", kPropertyTypeInteger, 0, 0, 86400)
    }),
    [schedule_gpio_action](const PropertyList& properties) -> ReturnValue {
        bool state = properties["state"].value<bool>();
        int delay = properties["delay_seconds"].value<int>();
        for (int i = 0; i < 2; i++) {
            schedule_gpio_action(kFanPins[i], state, delay);
        }
        return true;
    });
    }

public:
    CompactWifiBoard() :
        boot_button_(BOOT_BUTTON_GPIO),
        touch_button_(TOUCH_BUTTON_GPIO),
        volume_up_button_(VOLUME_UP_BUTTON_GPIO),
        volume_down_button_(VOLUME_DOWN_BUTTON_GPIO) {
        InitializeDisplayI2c();
        InitializeSsd1306Display();
        InitializeButtons();
        InitializeTools();
    }

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
#ifdef AUDIO_I2S_METHOD_SIMPLEX
        static NoAudioCodecSimplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT, AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
#else
        static NoAudioCodecDuplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
#endif
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return display_;
    }
};

DECLARE_BOARD(CompactWifiBoard);
