#include "panel_201.h"
#include "aqua_panel.h"
#include "esp_log.h"
#include "sdkconfig.h"

static i2c_master_dev_handle_t touch;

i2c_master_bus_handle_t panel_201_bus(void)
{
    i2c_master_bus_config_t cfg={.i2c_port=0,.sda_io_num=23,.scl_io_num=24,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true};
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg,&bus));
    return bus;
}

void panel_201_start(i2c_master_bus_handle_t bus)
{
    static const panel_command_t commands[]={
        {0x01,0,120,{0}}, {0x11,0,120,{0}}, {0x3a,1,0,{0x55}},
        {0x36,1,0,{CONFIG_AQUA_POD_MADCTL}}, {0x21,0,0,{0}},
        {0x13,0,10,{0}}, {0x29,0,20,{0}},
    };
    panel_start(240,296,CONFIG_AQUA_POD_Y_OFFSET,CONFIG_AQUA_POD_SPI_MHZ,-1,
                commands,sizeof(commands)/sizeof(commands[0]));
    i2c_device_config_t cfg={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=0x15,.scl_speed_hz=100000};
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus,&cfg,&touch));
    uint8_t disable_sleep[]={0xfe,1};
    if (i2c_master_transmit(touch,disable_sleep,sizeof(disable_sleep),8)!=ESP_OK)
        ESP_LOGI("panel_201","Touch the glass to wake CST816D if it has entered sleep");
    else
        ESP_LOGI("panel_201","Touch ACK at 0x15, LCD rows %d..%d",
                 CONFIG_AQUA_POD_Y_OFFSET,CONFIG_AQUA_POD_Y_OFFSET+295);
}

bool panel_201_touch(point_t *p)
{
    uint8_t reg=2,raw[5];
    if (i2c_master_transmit_receive(touch,&reg,1,raw,sizeof(raw),4)!=ESP_OK ||
        !(raw[0]&15) || (raw[1]>>6)==1)
        return false;
    int x=((raw[1]&15)<<8)|raw[2],y=((raw[3]&15)<<8)|raw[4];
    if (x>240 || y>300)
        return false;
    // The TK020F1131 reports 300 touch units from the lower edge.
    x=x==240 ? 239 : x;
    y=((300-y)*295+150)/300;
    *p=CONFIG_AQUA_POD_TOUCH_FLIP ? (point_t){239-x,295-y} : (point_t){x,y};
    return true;
}
