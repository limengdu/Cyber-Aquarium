#include "panel_500.h"
#include "lagoon_art.h"
#include "miniz.h"
#include <string.h>
#include "driver/gpio.h"
#include "driver/dedic_gpio.h"
#include "hal/dedic_gpio_cpu_ll.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "soc/gpio_struct.h"

enum { WR=8, RS=9, RST=10, TX_BYTES=PANEL_W*STRIP_ROWS*sizeof(uint16_t) };
_Static_assert(PANEL_W==854 && PANEL_H==480,"Unexpected panel size");
static const int data_pins[8]={1,0,25,7,23,24,11,12};
static dedic_gpio_bundle_handle_t data_bus;
static uint16_t *strip;
static uint32_t plan_us,paint_us,sent_pixels;
static tank_frame_t frame;
extern const uint8_t packed_start[] __asm__("_binary_lagoon_pack_start");
extern const uint8_t packed_end[] __asm__("_binary_lagoon_pack_end");

static const struct {
    uint8_t command,length,delay_ms,bytes[21];
} sequence[]={
#include "ili9806g_init.inc"
};

static void bus(uint8_t value)
{
    dedic_gpio_cpu_ll_write_all(value);
}

static void send_byte(int type,uint8_t value)
{
    gpio_set_level(RS,type);
    bus(value);
    esp_rom_delay_us(4);
    gpio_set_level(WR,0);
    esp_rom_delay_us(1);
    gpio_set_level(WR,1);
    esp_rom_delay_us(1);
    esp_rom_delay_us(4);
}

static void window(uint8_t cmd,int first,int last)
{
    send_byte(0,cmd);
    send_byte(1,first>>8);
    send_byte(1,first);
    send_byte(1,last>>8);
    send_byte(1,last);
}

static void IRAM_ATTR send_pixels(const uint8_t *src,size_t bytes)
{
    const uint32_t wr=1u<<WR;
    gpio_set_level(RS,1);
    esp_rom_delay_us(5);
    // Latch on WR rising. Guard both edges at 240 MHz and leave other pins untouched.
    for (size_t i=0;i<bytes;i++) {
        GPIO.out_w1tc.val=wr;
        dedic_gpio_cpu_ll_write_all(src[i]);
        __asm__ volatile (".rept 12\n nop\n .endr\n" ::: "memory");
        GPIO.out_w1ts.val=wr;
        __asm__ volatile (".rept 8\n nop\n .endr\n" ::: "memory");
    }
}

static void paint(void)
{
    static tank_area_t windows[MAX_WINDOWS];
    for (int b=0;b<BAND_COUNT;b++) {
        unsigned count=tank_windows(&frame,b,windows);
        for (unsigned i=0;i<count;i++) {
            tank_area_t a=windows[i];
            tank_compose(&frame,strip,&a);
            int width=a.right-a.left,rows=a.bottom-a.top;
            sent_pixels+=width*rows;
            window(0x2a,a.left,a.right-1);
            window(0x2b,a.top,a.bottom-1);
            send_byte(0,0x2c);
            send_pixels((const uint8_t *)strip,width*rows*sizeof(*strip));
        }
    }
}

void panel_500_present(const tank_view_t *view)
{
    static unsigned frames;
    uint32_t start=esp_timer_get_time();
    tank_render(&frame,view);
    uint32_t drawn=esp_timer_get_time();
    paint();
    plan_us+=drawn-start;
    paint_us+=(uint32_t)esp_timer_get_time()-drawn;
    if (++frames==61) ESP_LOGI("tank5","Average plan %lu us, draw and display %lu us, %lu pixels",
                               (unsigned long)(plan_us/frames),(unsigned long)(paint_us/frames),
                               (unsigned long)(sent_pixels/frames));
}

static void load_art(void)
{
    size_t size=ART_SIZE, input=packed_end-packed_start;
    uint8_t *art=heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    // The ROM inflater's dictionaries are too large for the display task stack.
    tinfl_decompressor *dec=heap_caps_malloc(sizeof(*dec),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(art && dec ? ESP_OK:ESP_ERR_NO_MEM);
    tinfl_init(dec);
    tinfl_status ret=tinfl_decompress(dec,packed_start,&input,art,art,&size,
                                      TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    heap_caps_free(dec);
    ESP_ERROR_CHECK(ret==TINFL_STATUS_DONE && size==ART_SIZE ? ESP_OK:ESP_ERR_INVALID_RESPONSE);
    tank_frame_init(&frame,art);
}

void panel_500_start(void)
{
    uint64_t mask=0;
    for (int i=0;i<8;++i) mask|=1ULL<<data_pins[i];
    const gpio_config_t conf={
        .pin_bit_mask=mask|(1ULL<<WR)|(1ULL<<RS)|(1ULL<<RST),
        .mode=GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&conf));
    gpio_set_level(RST,0);
    gpio_set_level(WR,1);
    gpio_set_level(RS,1);
    // All eight dedicated outputs belong to this single-core task, in panel bit order.
    const dedic_gpio_bundle_config_t config={
        .gpio_array=data_pins,.array_size=8,.flags.out_en=1,
    };
    ESP_ERROR_CHECK(dedic_gpio_new_bundle(&config,&data_bus));
    bus(0);
    vTaskDelay(pdMS_TO_TICKS(120));
    gpio_set_level(RST,1);
    vTaskDelay(pdMS_TO_TICKS(200));
    for (size_t i=0;i<sizeof(sequence)/sizeof(sequence[0]);++i) {
        send_byte(0,sequence[i].command);
        for (int j=0;j<sequence[i].length;j++) send_byte(1,sequence[i].bytes[j]);
        if (sequence[i].delay_ms)
            vTaskDelay(pdMS_TO_TICKS(sequence[i].delay_ms+100));
    }
    load_art();
    strip=heap_caps_malloc(TX_BYTES,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(strip ? ESP_OK:ESP_ERR_NO_MEM);
    ESP_LOGI("tank5","Lagoon 854x480 8-bit GPIO, MADCTL 0x%02x",CONFIG_TANK5_MADCTL);
#ifdef CONFIG_TANK5_COLOR_TEST
    tank_color_check(&frame);
    paint();
    vTaskDelay(pdMS_TO_TICKS(2000));
    tank_frame_init(&frame,frame.art);
#endif
}
