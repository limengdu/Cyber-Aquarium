#include "aqua_panel.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

enum { STRIP=8,TILE=16,LCD_DC=1,LCD_CS=0,LCD_CLK=8,LCD_MOSI=10 };
static spi_device_handle_t spi;
static canvas_t canvas;
static uint16_t *previous,*dma;
static int offset;
static bool shown;

static void write(bool data,const void *bytes,size_t len)
{
    if (!len) return;
    gpio_set_level(LCD_DC,data);
    spi_transaction_t t={.length=len*8,.tx_buffer=bytes};
    if (len<=sizeof(t.tx_data)) {
        memcpy(t.tx_data,bytes,len);
        t.flags=SPI_TRANS_USE_TXDATA;
    }
    ESP_ERROR_CHECK(spi_device_polling_transmit(spi,&t));
}

static void command(uint8_t cmd,const void *data,size_t len)
{
    write(false,&cmd,1);
    if (len>4 && data!=dma) {
        memcpy(dma,data,len);
        data=dma;
    }
    write(true,data,len);
}

void panel_start(int w,int h,int vertical_offset,int spi_mhz,int reset,
                 const panel_command_t *commands,size_t count)
{
    canvas=(canvas_t){w,h,heap_caps_malloc(w*h*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)};
    previous=heap_caps_malloc(w*h*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    offset=vertical_offset;
    gpio_config_t pins={.mode=GPIO_MODE_OUTPUT,.pin_bit_mask=1ULL<<LCD_DC};
    if (reset>=0) pins.pin_bit_mask|=1ULL<<reset;
    ESP_ERROR_CHECK(gpio_config(&pins));
    spi_bus_config_t bus={.sclk_io_num=LCD_CLK,.mosi_io_num=LCD_MOSI,.miso_io_num=-1,
        .quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=w*STRIP*2,
        .flags=SPICOMMON_BUSFLAG_MASTER|SPICOMMON_BUSFLAG_GPIO_PINS};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO));
    dma=heap_caps_malloc(w*STRIP*2,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    ESP_ERROR_CHECK(canvas.pixels && previous && dma ? ESP_OK : ESP_ERR_NO_MEM);
    spi_device_interface_config_t device={.mode=0,.clock_speed_hz=spi_mhz*1000000,
        .spics_io_num=LCD_CS,.queue_size=1};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST,&device,&spi));
    if (reset>=0) {
        gpio_set_level(reset,0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(reset,1);
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    for (size_t i=0;i<count;++i) {
        command(commands[i].command,commands[i].data,commands[i].len);
        if (commands[i].delay)
            vTaskDelay(pdMS_TO_TICKS(commands[i].delay));
    }
}

canvas_t *panel_canvas(void) { return &canvas; }

static void transfer_area(int x,int y,int w,int h)
{
    int right=x+w-1,top=y+offset,bottom=top+h-1;
    uint8_t cols[]={x>>8,x,right>>8,right},rows[]={top>>8,top,bottom>>8,bottom};
    command(0x2a,cols,4);
    command(0x2b,rows,4);
    command(0x2c,dma,w*h*2);
}

void panel_patch(int x,int y,int w,int h,const uint16_t *pixels)
{
    if (x<0 || y<0 || w<=0 || h<=0 || x+w>canvas.w || y+h>canvas.h || h>STRIP) return;
    memcpy(dma,pixels,w*h*2);
    transfer_area(x,y,w,h);
    // A subsequent full-frame client starts from a fresh panel image.
    shown=false;
}

static void write_area(int x,int y,int w,int h)
{
    for (int i=0;i<h;++i)
        memcpy(dma+i*w,canvas.pixels+(y+i)*canvas.w+x,w*2);
    transfer_area(x,y,w,h);
}

void panel_present(void)
{
    for (int y=0;y<canvas.h;y+=STRIP) {
        int h=aqua_clamp(canvas.h-y,0,STRIP), left=canvas.w,right=0;
        if (!shown) {
            write_area(0,y,canvas.w,h);
            continue;
        }
        int start=y*canvas.w;
        if (!memcmp(canvas.pixels+start,previous+start,canvas.w*h*2))
            continue;
        for (int j=0;j<h;++j) {
            const uint16_t *new=canvas.pixels+start+j*canvas.w,*old=previous+start+j*canvas.w;
            for (int x=0;x<left;x+=TILE) {
                int w=aqua_clamp(canvas.w-x,0,TILE);
                if (memcmp(new+x,old+x,w*2)) {left=x;break;}
            }
            for (int x=canvas.w;x>right;x-=TILE) {
                int w=aqua_clamp(x,0,TILE);
                if (memcmp(new+x-w,old+x-w,w*2)) {right=x;break;}
            }
        }
        if (right>left)
            write_area(left,y,right-left,h);
    }
    uint16_t *current=canvas.pixels;
    canvas.pixels=previous;
    previous=current;
    shown=true;
}
