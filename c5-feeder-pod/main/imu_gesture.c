#include "imu_gesture.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sdkconfig.h"
#include <math.h>

enum { NO_IMU,LSM6,MPU,QMI,BMI };
enum { CLOCK_WAIT_US=80, PROBE_MS=1000 };
static int imu_sda=GPIO_NUM_11,imu_scl=GPIO_NUM_12;
static unsigned kind;
static uint8_t imu_address;
static uint32_t last;

typedef struct { float x,y,z; } vector_t;
typedef struct { vector_t up,right; } mount_t;
static mount_t mount={{0,1,0},{-1,0,0}};
static vector_t gravity;
static struct {
    calibration_t phase;
    uint32_t since,steady;
    vector_t up,anchor,mean;
} cal;

static float dot(vector_t a,vector_t b)
{
    return a.x*b.x+a.y*b.y+a.z*b.z;
}

static vector_t add_scaled(vector_t a,vector_t b,float scale)
{
    return (vector_t){a.x+b.x*scale,a.y+b.y*scale,a.z+b.z*scale};
}

static vector_t unit(vector_t a)
{
    float s=1.0f/sqrtf(fmaxf(dot(a,a),0.000001f));
    return (vector_t){a.x*s,a.y*s,a.z*s};
}

static vector_t cross(vector_t a,vector_t b)
{
    return (vector_t){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}

static bool mount_storage(mount_t *value,bool save)
{
    nvs_handle_t handle;
    if (nvs_open("pod_motion",save ? NVS_READWRITE : NVS_READONLY,&handle)!=ESP_OK)
        return false;
    size_t bytes=sizeof(*value);
    esp_err_t err=save ? nvs_set_blob(handle,"axes_v1",value,bytes) :
                         nvs_get_blob(handle,"axes_v1",value,&bytes);
    if (save && err==ESP_OK) err=nvs_commit(handle);
    nvs_close(handle);
    return err==ESP_OK && bytes==sizeof(*value) &&
           fabsf(dot(value->up,value->up)-1)<0.01f && fabsf(dot(value->right,value->right)-1)<0.01f &&
           fabsf(dot(value->up,value->right))<0.01f;
}

bool imu_calibrating(void)
{
    return cal.phase==CAL_UPRIGHT || cal.phase==CAL_RIGHT;
}

void imu_calibrate(uint32_t now)
{
    cal.phase=CAL_UPRIGHT;
    cal.since=now;
    cal.steady=0;
    ESP_LOGI("imu","Hold upright");
}

calibration_t imu_calibration(uint32_t now)
{
    if (imu_calibrating() && now-cal.since>=15000) {
        cal.phase=CAL_RETRY;
        cal.since=now;
    }
    if (!imu_calibrating() && now-cal.since>=1800) cal.phase=CAL_IDLE;
    return cal.phase;
}

static void calibrate(vector_t a,vector_t gyro,uint32_t now)
{
    vector_t axis=unit(a);
    float angle=dot(axis,cal.up);
    if (fabsf(dot(a,a)-1)>0.16f || dot(gyro,gyro)>144 ||
        (cal.phase==CAL_RIGHT && (angle>0.90f || angle< -0.1f))) {
        cal.steady=0;
        return;
    }
    if (!cal.steady || dot(axis,cal.anchor)<0.997f || now-last>50) {
        cal.anchor=cal.mean=axis;
        cal.steady=now;
        return;
    }
    cal.mean=unit(add_scaled(cal.mean,axis,0.04f));
    if (now-cal.steady<750) return;
    cal.since=now;
    cal.steady=0;
    if (cal.phase==CAL_UPRIGHT) {
        cal.up=cal.mean;
        cal.phase=CAL_RIGHT;
        ESP_LOGI("imu","Upright captured. Tilt right");
        return;
    }
    // Remove the common upright component. The remaining vector points along
    // the accelerometer response when the right edge of the screen drops.
    mount_t next={cal.up,unit(add_scaled(cal.mean,cal.up,-dot(cal.mean,cal.up)))};
    if (mount_storage(&next,true)) {
        mount=next;
        cal.phase=CAL_SAVED;
        ESP_LOGI("imu","Mount saved");
    } else {
        cal.phase=CAL_RETRY;
        ESP_LOGW("imu","Mount save failed");
    }
}

static void orientation(motion_t *m,vector_t a,vector_t gyro,uint32_t now)
{
    const float degrees=57.29578f;
    float length=sqrtf(dot(a,a));
    m->impulse=fabsf(length-1);
    if (!m->valid || now-last>=50) {
        gravity=length>0.2f ? unit(a) : mount.up;
    } else {
        // Integrate gravity in the moving sensor frame. Ignore translation
        // during shakes so a throw cannot rotate the estimated vertical.
        float dt=(now-last)*0.001f;
        gravity=unit(add_scaled(gravity,cross(gravity,gyro),dt/degrees));
        if (m->impulse<0.18f)
            gravity=unit(add_scaled(gravity,unit(a),dt*10));
    }
    float up=dot(gravity,mount.up),right=dot(gravity,mount.right);
    float front=dot(gravity,cross(mount.up,mount.right));
    m->side=right;
    m->down=up;
    m->forward=front;
    m->linear_x=dot(a,mount.right)-right;
    m->linear_y=dot(a,mount.up)-up;
    m->spin=-dot(gyro,cross(mount.up,mount.right))/degrees;
    m->pitch=-atan2f(front,sqrtf(up*up+right*right))*degrees;
    m->roll=atan2f(right,fmaxf(0.25f,up))*degrees;
    if (fabsf(m->roll)<2.5f) m->roll=0;
    m->valid=true;
}

static bool release_clock(void)
{
    gpio_set_level(imu_scl,1);
    for (unsigned elapsed=0;elapsed<CLOCK_WAIT_US;++elapsed) {
        if (gpio_get_level(imu_scl))
            return true;
        esp_rom_delay_us(1);
    }
    return false;
}

static bool clock_bit(bool out,bool *in)
{
    gpio_set_level(imu_sda,out);
    esp_rom_delay_us(5);
    bool ready=release_clock();
    if (ready) {
        esp_rom_delay_us(4);
        if (in)
            *in=gpio_get_level(imu_sda);
    }
    gpio_set_level(imu_scl,0);
    return ready;
}

static bool start_transfer(void)
{
    gpio_set_level(imu_sda,1);
    esp_rom_delay_us(3);
    if (!release_clock() || !gpio_get_level(imu_sda))
        return false;
    esp_rom_delay_us(3);
    gpio_set_level(imu_sda,0);
    esp_rom_delay_us(3);
    gpio_set_level(imu_scl,0);
    return true;
}

static bool stop_transfer(void)
{
    gpio_set_level(imu_scl,0);
    gpio_set_level(imu_sda,0);
    esp_rom_delay_us(3);
    bool ready=release_clock();
    esp_rom_delay_us(3);
    gpio_set_level(imu_sda,1);
    esp_rom_delay_us(5);
    return ready;
}

static bool send_byte(uint8_t value)
{
    for (unsigned bit=0;bit<8;++bit,value<<=1) {
        if (!clock_bit(value&0x80,NULL))
            return false;
    }
    bool nack;
    return clock_bit(true,&nack) && !nack;
}

static bool receive_byte(uint8_t *value,bool last_byte)
{
    uint8_t byte=0;
    for (unsigned bit=0;bit<8;++bit) {
        bool level;
        if (!clock_bit(true,&level))
            return false;
        byte=(byte<<1)|level;
    }
    *value=byte;
    return clock_bit(last_byte,NULL);
}

static bool read_at(uint8_t reg,uint8_t *data,size_t size)
{
    if (!start_transfer())
        return false;
    bool ok=send_byte(imu_address<<1) && send_byte(reg) &&
            start_transfer() && send_byte((imu_address<<1)|1);
    for (size_t i=0;i<size && ok;++i)
        ok=receive_byte(&data[i],i+1==size);
    return stop_transfer() && ok;
}

static bool write_at(uint8_t reg,uint8_t value)
{
    if (!start_transfer())
        return false;
    bool ok=send_byte(imu_address<<1) && send_byte(reg) && send_byte(value);
    return stop_transfer() && ok;
}

static bool bmi_start(void)
{
    if (!write_at(0x7e,0x11))
        return false;
    vTaskDelay(pdMS_TO_TICKS(5));
    if (!write_at(0x7e,0x15))
        return false;
    vTaskDelay(pdMS_TO_TICKS(85));
    return write_at(0x40,0x29) && write_at(0x41,0x05) &&
           write_at(0x42,0x29) && write_at(0x43,0x02);
}

static bool detect_imu(void)
{
    static const struct {uint8_t type,addr,who,id;} chips[]={
        {LSM6,0x6a,0x0f,0x6a},{LSM6,0x6a,0x0f,0x69},{LSM6,0x6b,0x0f,0x69},
        {LSM6,0x6b,0x0f,0x6a},{MPU,0x68,0x75,0x68},{MPU,0x69,0x75,0x68},
        {QMI,0x6b,0,0x05},{QMI,0x6a,0,0x05},
        {BMI,0x68,0,0xd1},{BMI,0x69,0,0xd1},
    };
    static const char *const names[]={"none","LSM6DS3","MPU6050","QMI8658","BMI160"};
    // A reset during a read may leave the IMU holding SDA until its byte is clocked out.
    if (!gpio_get_level(imu_sda)) {
        gpio_set_level(imu_scl,0);
        for (unsigned pulse=0;pulse<9 && !gpio_get_level(imu_sda);++pulse) {
            if (!clock_bit(true,NULL))
                break;
        }
        stop_transfer();
    }
    for (size_t i=0;i<sizeof(chips)/sizeof(chips[0]);++i) {
        imu_address=chips[i].addr;
        uint8_t id=0;
        bool ok=read_at(chips[i].who,&id,1) && id==chips[i].id;
        if (ok) {
            switch (chips[i].type) {
            case LSM6: ok=write_at(0x12,0x44)&&write_at(0x10,0x58)&&write_at(0x11,0x54);break;
            case MPU: ok=write_at(0x6b,1)&&write_at(0x1a,3)&&write_at(0x19,4)&&
                         write_at(0x1b,8)&&write_at(0x1c,8);break;
            case QMI: ok=write_at(2,0x40)&&write_at(3,0x15)&&write_at(4,0x55)&&write_at(8,3);break;
            case BMI: ok=bmi_start();break;
            }
        }
        if (ok) {
            kind=chips[i].type;
            const char *name=kind==LSM6 && id==0x6a ? "LSM6DS3TR-C" : names[kind];
            ESP_LOGI("imu","Detected %s at 0x%02x, SDA=%d SCL=%d",name,chips[i].addr,imu_sda,imu_scl);
            return true;
        }
    }
    return false;
}

static bool probe_bus(void)
{
    gpio_set_level(imu_sda,1);
    gpio_set_level(imu_scl,1);
    esp_rom_delay_us(100);
    ESP_LOGI("imu","Probe SDA=%d level=%d, SCL=%d level=%d",imu_sda,gpio_get_level(imu_sda),imu_scl,gpio_get_level(imu_scl));
    if (detect_imu()) return true;
    unsigned found=0;
    for (int addr=8;addr<0x78;++addr) {
        if (!start_transfer()) break;
        bool ack=send_byte(addr<<1);
        if (!stop_transfer()) break;
        if (ack) {
            ++found;
            imu_address=addr;
            uint8_t id=0;
            bool st=addr==0x18 || addr==0x19 || addr==0x6a || addr==0x6b;
            if ((st || addr==0x53 || addr==0x1d) && read_at(st ? 0x0f : 0,&id,1))
                ESP_LOGI("imu","Address ACK 0x%02x, ID=0x%02x",addr,id);
            else
                ESP_LOGI("imu","Address ACK 0x%02x",addr);
        }
    }
    ESP_LOGI("imu","Address scan: %u replies",found);
    return false;
}

void imu_open(void)
{
    mount_t saved;
    if (mount_storage(&saved,false)) {
        mount=saved;
        ESP_LOGI("imu","Mount loaded");
    }
    // The C5 hardware I2C pins drive the touch panel. The IMU uses a separate open-drain bus.
    gpio_set_level(imu_sda,1);
    gpio_set_level(imu_scl,1);
    const gpio_config_t config={.pin_bit_mask=(1ULL<<imu_sda)|(1ULL<<imu_scl),
        .mode=GPIO_MODE_INPUT_OUTPUT_OD,.pull_up_en=GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&config));
    if (probe_bus()) return;
    // The two open-drain leads can be interchanged on a breakout.
    imu_sda=GPIO_NUM_12;
    imu_scl=GPIO_NUM_11;
    if (probe_bus()) return;
    imu_sda=GPIO_NUM_11;
    imu_scl=GPIO_NUM_12;
    ESP_LOGW("imu","No IMU detected. Retrying with touch controls active.");
}

static float raw(uint8_t *b,int i,bool little,float scale)
{
    return (int16_t)(little ? b[i]|b[i+1]<<8 : b[i]<<8|b[i+1])*scale;
}

static void rotate(float *x,float *y,float *z)
{
    if (CONFIG_AQUA_POD_IMU_FLIP) {*y=-*y;*z=-*z;}
    for (int turn=0;turn<CONFIG_AQUA_POD_IMU_TURNS;++turn) {
        float old=*x;
        *x=*y;
        *y=-old;
    }
}

void imu_sample(motion_t *m,uint32_t now)
{
    static uint32_t last_probe;
    static unsigned failures;
    if (!kind) {
        if (now-last_probe>=PROBE_MS) {
            last_probe=now;
            detect_imu();
        }
        return;
    }
    uint8_t b[14];
    uint8_t reg=kind==LSM6 ? 0x22 : kind==MPU ? 0x3b : kind==BMI ? 0x0c : 0x35;
    bool little=kind!=MPU;
    if (!read_at(reg,b,kind==MPU ? 14 : 12)) {
        *m=(motion_t){0};
        if (++failures>=3) {
            failures=0;
            kind=NO_IMU;
            last_probe=now;
            ESP_LOGW("imu","IMU offline. Retrying with touch controls active.");
        }
        return;
    }
    failures=0;
    bool gyro_first=kind==LSM6 || kind==BMI;
    int ai=gyro_first ? 6 : 0,gi=gyro_first ? 0 : kind==MPU ? 8 : 6;
    float gs=kind==LSM6 ? 0.0175f : kind==MPU || kind==BMI ? 1/65.5f : 1/64.f;
    float ax=raw(b,ai,little,1/8192.f), ay=raw(b,ai+2,little,1/8192.f), az=raw(b,ai+4,little,1/8192.f);
    float gx=raw(b,gi,little,gs), gy=raw(b,gi+2,little,gs), gz=raw(b,gi+4,little,gs);
    rotate(&ax,&ay,&az);rotate(&gx,&gy,&gz);
    vector_t a={ax,ay,az},gyro={gx,gy,gz};
    bool capturing=imu_calibrating();
    if (capturing) calibrate(a,gyro,now);
    orientation(m,a,gyro,now);
    last=now;
    if (capturing) return;
    static uint32_t logged;
    if (now-cal.since<20000 && now-logged>=750) {
        ESP_LOGI("imu","Tilt right=%d forward=%d deg",(int)m->roll,(int)-m->pitch);
        logged=now;
    }
}
