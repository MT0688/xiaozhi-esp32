#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

// ==========================================
// 1. CẤU HÌNH ÂM THANH (MICRO & LOA TÍCH HỢP)
// ==========================================
#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

#define AUDIO_I2S_METHOD_SIMPLEX

#ifdef AUDIO_I2S_METHOD_SIMPLEX
#define AUDIO_I2S_MIC_GPIO_WS   GPIO_NUM_4
#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_5
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_6
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_7
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_15
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_16
#endif

// ==========================================
// 2. CẤU HÌNH NÚT BẤM & ĐÈN LED TRẠNG THÁI
// ==========================================
#define BUILTIN_LED_GPIO        GPIO_NUM_48
#define BOOT_BUTTON_GPIO        GPIO_NUM_0
#define TOUCH_BUTTON_GPIO       GPIO_NUM_NC
#define VOLUME_UP_BUTTON_GPIO   GPIO_NUM_40
#define VOLUME_DOWN_BUTTON_GPIO GPIO_NUM_39

// ==========================================
// 3. CẤU HÌNH MÀN HÌNH OLED 0.96" (I2C)
// ==========================================
#define DISPLAY_SDA_PIN GPIO_NUM_41
#define DISPLAY_SCL_PIN GPIO_NUM_42
#define DISPLAY_WIDTH   128
#define DISPLAY_HEIGHT  64
#define DISPLAY_MIRROR_X true
#define DISPLAY_MIRROR_Y true

// ==========================================
// 4. CẤU HÌNH 6 KÊNH RELAY (4 ĐÈN + 2 QUẠT)
// ==========================================
#define LAMP_1_GPIO GPIO_NUM_1   // Đèn 1 -> IN1 Relay
#define LAMP_2_GPIO GPIO_NUM_2   // Đèn 2 -> IN2 Relay
#define LAMP_3_GPIO GPIO_NUM_3   // Đèn 3 -> IN3 Relay
#define LAMP_4_GPIO GPIO_NUM_8   // Đèn 4 -> IN4 Relay

#define FAN_1_GPIO  GPIO_NUM_9   // Quạt 1 -> IN5 Relay
#define FAN_2_GPIO  GPIO_NUM_10  // Quạt 2 -> IN6 Relay

#endif // _BOARD_CONFIG_H_
