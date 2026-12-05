#include "SDAudioEngine.hpp"
#include "SDFileCatalog.hpp"
#include "OpenFmEngine.hpp"
#include "board.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_audio_simple_dec_default.h"
#include "impl/esp_aac_dec.h"
#include "impl/esp_mp3_dec.h"
#include "impl/esp_flac_dec.h"
#include "impl/esp_pcm_dec.h"
#include "esp_audio_dec_reg.h"
#include "esp_audio_simple_dec_reg.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
namespace sd_engine {
namespace {
constexpr char TAG[]="SD_AUDIO";
std::atomic<bool> active{false}, stopping{false}, paused{false}, muted{false};
std::mutex lock; Info current;
void state(State s,const char *error=""){std::lock_guard<std::mutex> g(lock);current.state=s;current.error=error;}
i2s_chan_handle_t tx=nullptr; bool enabled=false; uint32_t rate=0; int gain=0;
void close_dac(){if(tx){if(enabled)i2s_channel_disable(tx);i2s_del_channel(tx);tx=nullptr; for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4})gpio_reset_pin(p);}enabled=false;rate=0;gain=0;}
bool open_dac(uint32_t hz){close_dac();for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){rtc_gpio_hold_dis(p);rtc_gpio_deinit(p);gpio_hold_dis(p);gpio_reset_pin(p);gpio_sleep_sel_dis(p);}i2s_chan_config_t c=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);c.dma_desc_num=8;c.dma_frame_num=256;c.auto_clear=true;if(i2s_new_channel(&c,&tx,nullptr)!=ESP_OK)return false;i2s_std_config_t cfg{};cfg.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(hz);cfg.clk_cfg.mclk_multiple=I2S_MCLK_MULTIPLE_256;cfg.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);cfg.gpio_cfg.mclk=I2S_GPIO_UNUSED;cfg.gpio_cfg.bclk=GPIO_NUM_2;cfg.gpio_cfg.ws=GPIO_NUM_3;cfg.gpio_cfg.dout=GPIO_NUM_4;cfg.gpio_cfg.din=I2S_GPIO_UNUSED;if(i2s_channel_init_std_mode(tx,&cfg)!=ESP_OK){close_dac();return false;}for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){gpio_set_drive_capability(p,GPIO_DRIVE_CAP_3);gpio_sleep_sel_dis(p);}if(i2s_channel_enable(tx)!=ESP_OK){close_dac();return false;}enabled=true;rate=hz;ESP_LOGI(TAG,"I2S0 stereo 16-bit, %lu Hz GPIO2/3/4",(unsigned long)hz);return true;}
bool wait_pause(){
    if(paused){
        state(State::Paused);
        // Keep the decoder and file position intact, clock silence into the DAC.
        int16_t silence[256]{};
        while(paused&&!stopping){
            size_t sent=0;
            if(!enabled || i2s_channel_write(tx,silence,sizeof(silence),&sent,100)!=ESP_OK)
                vTaskDelay(pdMS_TO_TICKS(20));
        }
        gain=0;
        if(!stopping)state(State::Playing);
    }
    if(stopping)return false;
    return true;
}
bool pcm(const uint8_t *p,size_t n,const esp_audio_simple_dec_info_t&i,uint64_t &elapsed_us){if(!i.sample_rate||i.sample_rate>192000||i.channel<1||i.channel>2||(i.bits_per_sample!=16&&i.bits_per_sample!=24&&i.bits_per_sample!=32))return false;size_t b=i.bits_per_sample/8,frame=b*i.channel;if(n%frame)return false;if(!enabled||rate!=i.sample_rate)if(!open_dac(i.sample_rate))return false;int16_t out[256];while(n&&!stopping){if(!wait_pause())return false;size_t frames=std::min<size_t>(128,n/frame);int vol=muted?0:std::max(0,std::min(100,board_codec_volume_get()));int target=vol*vol*65536/10000;for(size_t f=0;f<frames;++f){if(!vol)gain=0;else if(gain<target)gain=std::min(target,gain+256);else if(gain>target)gain=std::max(target,gain-256);for(int ch=0;ch<2;++ch){auto s=p+f*frame+(i.channel==1?0:ch)*b;int32_t v=0;if(b==2){int16_t x;memcpy(&x,s,2);v=int32_t(x)*65536;}else if(b==3){uint32_t x=uint32_t(s[0])<<8|uint32_t(s[1])<<16|uint32_t(s[2])<<24;memcpy(&v,&x,4);}else memcpy(&v,s,4);out[f*2+ch]=int16_t(int64_t(v)*gain/4294967296LL);}}size_t sent=0,len=frames*4;while(sent<len&&!stopping){size_t done=0;if(i2s_channel_write(tx,(uint8_t*)out+sent,len-sent,&done,1000)!=ESP_OK||!done)return false;sent+=done;}if(stopping)return false;p+=frames*frame;n-=frames*frame;elapsed_us+=frames*1000000ULL/i.sample_rate;{std::lock_guard<std::mutex>g(lock);current.elapsed_ms=elapsed_us/1000;current.rate=i.sample_rate;current.bits=i.bits_per_sample;current.channels=i.channel;if(i.bitrate>=1000 && i.bitrate<=50000000)current.bitrate=i.bitrate;}}return !stopping;}
void worker(void *arg){std::unique_ptr<std::string> path(static_cast<std::string*>(arg));FILE*f=nullptr;esp_audio_simple_dec_handle_t dec=nullptr;uint8_t *in=nullptr,*out=nullptr;bool success=false;const char*error="Blad dekodowania";uint64_t elapsed=0;esp_audio_type_t owned_raw=ESP_AUDIO_TYPE_UNSUPPORT;
    bool owned_wav=false;do{
 if(openfm_engine::is_running()){error="OpenFM nadal aktywne";break;}
 auto tags=sd_meta::read(*path);ESP_LOGI(TAG,"Track duration: %llu ms, file bytes: %llu",(unsigned long long)tags.duration_ms,(unsigned long long)tags.audio_end);{std::lock_guard<std::mutex>g(lock);current.tags=tags;if(tags.duration_ms && tags.audio_end>tags.audio_offset){uint64_t bps=(tags.audio_end-tags.audio_offset)*8000ULL/tags.duration_ms;if(bps>=1000 && bps<=50000000)current.bitrate=static_cast<uint32_t>(bps);}}f=fopen(path->c_str(),"rb");if(!f||!tags.audio_end||tags.audio_offset>=tags.audio_end){error="Nie mozna odczytac pliku";break;}
 auto ext=sd_catalog::extension(*path);esp_audio_simple_dec_cfg_t cfg{};esp_aac_dec_cfg_t aac=ESP_AAC_DEC_CONFIG_DEFAULT();aac.aac_plus_enable=true;
 if(ext=="mp3")cfg.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;else if(ext=="flac")cfg.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC;else if(ext=="wav")cfg.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_WAV;else if(ext=="aac"){cfg.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_AAC;cfg.dec_cfg=&aac;cfg.cfg_size=sizeof(aac);}else{error="Nieobslugiwany format";break;}
 // The registry belongs to the whole process. Register only missing codecs,
 // then remove only entries owned by this track. OpenFM's once_flag stays valid.
 esp_audio_type_t raw_type=ESP_AUDIO_TYPE_UNSUPPORT;
 esp_audio_err_t (*reg)()=nullptr;
 switch(cfg.dec_type){
   case ESP_AUDIO_SIMPLE_DEC_TYPE_MP3: raw_type=ESP_AUDIO_TYPE_MP3;reg=esp_mp3_dec_register;break;
   case ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC: raw_type=ESP_AUDIO_TYPE_FLAC;reg=esp_flac_dec_register;break;
   case ESP_AUDIO_SIMPLE_DEC_TYPE_AAC: raw_type=ESP_AUDIO_TYPE_AAC;reg=esp_aac_dec_register;break;
   case ESP_AUDIO_SIMPLE_DEC_TYPE_WAV: raw_type=ESP_AUDIO_TYPE_PCM;reg=esp_pcm_dec_register;break;
   default: break;
 }
 if(reg&&!esp_audio_dec_get_ops(raw_type)){
    auto r=reg();if(r!=ESP_AUDIO_ERR_OK&&r!=ESP_AUDIO_ERR_ALREADY_EXIST){error="Rejestracja dekodera";break;}
    if(r==ESP_AUDIO_ERR_OK)owned_raw=raw_type;
 }
 if(cfg.dec_type==ESP_AUDIO_SIMPLE_DEC_TYPE_WAV&&esp_audio_simple_check_audio_type(cfg.dec_type)!=ESP_AUDIO_ERR_OK){
    auto r=esp_wav_dec_register();if(r!=ESP_AUDIO_ERR_OK&&r!=ESP_AUDIO_ERR_ALREADY_EXIST){error="Rejestracja WAV";break;}owned_wav=r==ESP_AUDIO_ERR_OK;
 }
 if(esp_audio_simple_dec_open(&cfg,&dec)!=ESP_AUDIO_ERR_OK||!dec){error="Dekoder niedostepny (menuconfig)";break;}
 constexpr size_t CAP=32*1024;size_t oc=32*1024;
 in=(uint8_t*)heap_caps_malloc(CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 out=(uint8_t*)heap_caps_malloc(oc,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 if(!in||!out){error="Brak PSRAM";break;}
 if(fseek(f,tags.audio_offset,SEEK_SET)){error="Blad pozycji pliku";break;}
 uint64_t remaining=tags.audio_end-tags.audio_offset;
 bool any=false,failed=false;
 while(remaining&&!stopping&&!failed){
    if(!wait_pause())break;
    const size_t request=std::min<uint64_t>(CAP,remaining);
    const size_t got=fread(in,1,request,f);
    if(got!=request){error="Blad odczytu SD";failed=true;break;}
    remaining-=got;
    {std::lock_guard<std::mutex>g(lock);current.bytes+=got;}
    esp_audio_simple_dec_raw_t raw{};raw.buffer=in;raw.len=got;raw.eos=(remaining==0);
    unsigned no_progress=0;
    // Same ownership rule as Espressif's supplied simple_decoder_test.c:
    // never refill or move bytes until all input from this chunk is consumed.
    while(raw.len&&!stopping){
      if(!wait_pause())break;
      raw.consumed=0;
      esp_audio_simple_dec_out_t frame{};frame.buffer=out;frame.len=oc;
      auto ret=esp_audio_simple_dec_process(dec,&raw,&frame);
      if(ret==ESP_AUDIO_ERR_BUFF_NOT_ENOUGH){
        if(frame.needed_size<=oc||frame.needed_size>512*1024){failed=true;break;}
        auto *p=(uint8_t*)heap_caps_realloc(out,frame.needed_size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!p){error="Brak bufora PCM";failed=true;break;}out=p;oc=frame.needed_size;continue;
      }
      if(ret!=ESP_AUDIO_ERR_OK||raw.consumed>raw.len){ESP_LOGE(TAG,"Decoder ret=%d, input=%u",(int)ret,(unsigned)raw.len);failed=true;break;}
      if(frame.decoded_size){
        esp_audio_simple_dec_info_t i{};
        if(esp_audio_simple_dec_get_info(dec,&i)!=ESP_AUDIO_ERR_OK){failed=true;break;}
        state(State::Playing);
        if(!pcm(out,frame.decoded_size,i,elapsed)){error="Blad formatu PCM lub I2S";failed=true;break;}
        any=true;
      }
      if(raw.consumed){raw.len-=raw.consumed;raw.buffer+=raw.consumed;no_progress=0;}
      else if(!frame.decoded_size||++no_progress>32){error="Dekoder nie przetwarza danych";failed=true;break;}
    }
 }
 success=any&&!remaining&&!failed&&!stopping;
 // Drain the 8 DMA buffers before releasing the DAC on natural EOF.
 if(success&&enabled&&!stopping&&rate){unsigned drain=2048U*1000U/rate+20;while(drain&&!stopping){unsigned step=std::min(10U,drain);vTaskDelay(pdMS_TO_TICKS(step));drain-=step;}}
 }while(false);
 if (dec) { esp_audio_simple_dec_close(dec); }
 if (f) { fclose(f); }
 free(in); free(out); close_dac();
 if (owned_wav) { esp_wav_dec_unregister(); }
 if (owned_raw != ESP_AUDIO_TYPE_UNSUPPORT) { esp_audio_dec_unregister(owned_raw); }
 path.reset();
 state(stopping?State::Stopped:success?State::Ended:State::Error,stopping||success?"":error);
 active=false;
 vTaskDelete(nullptr);
}
}
bool start(const std::string&path){if(openfm_engine::is_running()||active.exchange(true))return false;stopping=false;paused=false;{std::lock_guard<std::mutex>g(lock);current=Info{};current.state=State::Opening;}auto *p=new(std::nothrow) std::string(path);if(!p||xTaskCreate(worker,"sd_audio",24576,p,5,nullptr)!=pdPASS){delete p;active=false;state(State::Error,"Nie mozna uruchomic zadania");return false;}return true;}
void stop(){stopping=true;paused=false;}void pause(bool p){paused=p;}void mute(bool m){muted=m;}bool running(){return active;}Info info(){std::lock_guard<std::mutex>g(lock);return current;}
}
