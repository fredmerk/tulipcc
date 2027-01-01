/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include "product.h"
#include "lvgl.h"
#include "native_storage.h"
#include "amy.h"
#undef assert
#define assert(expr) do { if (!(expr)) { fprintf(stderr,"Assertion %d: %s\n",__LINE__,#expr); exit(1); } } while (0)
static mx_view ui;
static bool audio;
static bool start(void) {
    assert(!audio);
    amy_config_t c = amy_default_config();
    c.audio=AMY_AUDIO_IS_NONE;
    c.midi=AMY_MIDI_IS_NONE;
    c.platform.multicore=c.platform.multithread=0;
    c.features.default_synths=c.features.startup_bleep=0;
    return audio=amy_core_init(c)==AMY_OK;
}
static bool stop(void) {
    assert(audio && amy_core_deinit()==AMY_OK);
    audio=false;
    return true;
}
static void fence(void) {}
static void route(midi_settings *s,bool restore) {
    if (!restore) s->channel=1;
}
static bool command(unsigned cmd,unsigned a,unsigned b) {
    assert(mx_request(ui.epoch,cmd,a,b));
    for (int n=0;n<2000;n++) {
        mx_tick();
        if (mx_snapshot(&ui)) return ui.result==1;
        Sleep(1);
    }
    assert(0);
    return ui.result==1;
}
static void render(void) {
    assert(audio);
    uint8_t msg[]={0x90,60,100};
    assert(mx_input(msg,3,1));
    bool heard=false;
    for (int i=0;i<12;i++) {
        int16_t *pcm=amy_simple_fill_buffer();
        for (int j=0;j<AMY_BLOCK_SIZE*AMY_NCHANS;j++) heard |= pcm[j]!=0;
    }
    assert(heard);
    msg[2]=0;
    assert(mx_input(msg,3,1));
}
static void flush(lv_display_t *d,const lv_area_t *area,uint8_t *buf) {
    (void)area;
    (void)buf;
    lv_display_flush_ready(d);
}

static lv_obj_t *by_label(lv_obj_t *obj,const char *text) {
    if (lv_obj_check_type(obj,&lv_label_class) && !strcmp(lv_label_get_text(obj),text))
        return lv_obj_get_parent(obj);
    for (unsigned i=0;i<lv_obj_get_child_count(obj);i++) {
        lv_obj_t *found=by_label(lv_obj_get_child(obj,i),text);
        if (found) return found;
    }
    return NULL;
}

static void fire(lv_obj_t *root,const char *label,lv_event_code_t code) {
    lv_obj_t *b=by_label(root,label);
    if (!b) fprintf(stderr,"Missing label [%s]\n",label);
    assert(b);
    lv_obj_send_event(b,code,NULL);
}

static void pump(void) {
    mx_tick();
    lv_tick_inc(20);
    lv_timer_handler();
}

static void graphical(void) {
    static uint8_t pixels[1024*60*4];
    lv_init();
    lv_display_t *d=lv_display_create(1024,600);
    assert(d);
    lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d,flush);
    lv_obj_t *input,*channel;
    assert(mx_screen(&input,&channel,fence));
    pump();
    lv_obj_t *root=lv_screen_active();
    lv_dropdown_open(channel);
    lv_dropdown_close(channel);
    fire(root,"MIDI",LV_EVENT_CLICKED);
    for (int i=0;i<4;i++) fire(lv_layer_top(),"Next",LV_EVENT_CLICKED);
    assert(by_label(lv_layer_top(),"Noise") && by_label(lv_layer_top(),"3    /    2"));
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    fire(root,"01  NOJU",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"32   NO-TP",LV_EVENT_CLICKED);
    pump();
    bool read=mx_snapshot(&ui);
    assert(read && ui.bank==32);
    fire(root,LV_SYMBOL_SETTINGS "  Hold 2s",LV_EVENT_PRESSED);
    lv_tick_inc(2001);
    fire(root,LV_SYMBOL_SETTINGS "  Hold 2s",LV_EVENT_RELEASED);
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    pump();
    assert(audio);
    fire(root,LV_SYMBOL_SETTINGS "  Hold 2s",LV_EVENT_PRESSED);
    lv_tick_inc(2001);
    fire(root,LV_SYMBOL_SETTINGS "  Hold 2s",LV_EVENT_RELEASED);
    fire(lv_layer_top(),"CONTINUE",LV_EVENT_CLICKED);
    pump();
    assert(!audio && mx_snapshot(&ui) && ui.mode==MX_MAINTENANCE);
    fire(root,"EXIT MAINTENANCE",LV_EVENT_CLICKED);
    pump();
    assert(audio && mx_snapshot(&ui) && ui.bank==32);
    lv_deinit();
    puts("PASS LVGL picker, long press, cancellation and maintenance exit");
}

int wmain(int argc,wchar_t **argv) {
    wchar_t root[MAX_PATH];
    assert(argc==7 && GetCurrentDirectoryW(MAX_PATH,root)<MAX_PATH);
    mx_directory(root);
    const preset_store *disk=native_preset_store(root);
    mx_device d={start,stop,fence,route,CreateEventW(NULL,FALSE,FALSE,NULL)};
    assert(mx_boot(disk,&d) && mx_snapshot(&ui) && ui.mode==MX_MAINTENANCE);
    for (int i=4;i<6;i++) {
        assert(CopyFileW(argv[i],L"incoming.mxp",FALSE));
        assert(!command(MX_STAGE,0,0) && !ui.staged.identity && !audio);
        assert(!command(MX_INSTALL,1,0));
    }
    unsigned banks[]={0,1,32,2};
    for(int i=1;i<=3;i++) {
        assert(CopyFileW(argv[i],L"incoming.mxp",FALSE));
        assert(command(MX_STAGE,0,0));
        assert(command(MX_INSTALL,banks[i],0));
    }
    assert(command(MX_STAGE,0,0));
    assert(!command(MX_INSTALL,3,0) && !ui.items[2].identity);
    assert(command(MX_CANCEL,0,0));
    assert(!audio && command(MX_LEAVE,0,0) && ui.bank==1);
    render();
    uint8_t noise[]={0xb0,2,76};
    assert(mx_input(noise,3,1));
    mx_tick();
    assert(mx_snapshot(&ui) && ui.params[24].value==3);
    assert(command(MX_MIDI_SAVE,0,0));
    assert(command(MX_PARAMETER,25,1));
    assert(command(MX_SAVE,68,0));
    uint8_t msb[]={0xb0,0,0},lsb[]={0xb0,32,31},pc[]={0xc0,0};
    assert(mx_input(msb,3,1) && mx_input(lsb,3,1) && mx_input(pc,2,1));
    mx_tick();
    assert(mx_snapshot(&ui) && ui.bank==32 && ui.count==1);
    render();
    assert(command(MX_PARAMETER,1,175) && command(MX_SAVE,68,0));
    assert(command(MX_PICK,2,0) && ui.count==2);
    assert(command(MX_PARAMETER,2,7));
    render();
    assert(!command(MX_PICK,3,0) && ui.bank==2);
    assert(command(MX_PICK,1,0) && ui.params[24].value==3);
    assert(command(MX_PROGRAM,68,0) && ui.params[24].value==1);
    assert(!command(MX_MAINTAIN,1999,0) && audio);
    assert(command(MX_MAINTAIN,2000,0) && !audio);
    assert(!command(MX_PARAMETER,25,2));
    assert(command(MX_EXPORT,1,68));
    assert(CopyFileW(L"outgoing.mxb",L"incoming.mxb",FALSE));
    assert(!command(MX_IMPORT,32,128));
    assert(command(MX_IMPORT,1,128));
    FILE *bad=fopen("incoming.mxb","r+b");
    assert(bad && !fseek(bad,20,SEEK_SET));
    int byte=fgetc(bad);
    assert(byte!=EOF && !fseek(bad,20,SEEK_SET) && fputc(byte^1,bad)!=EOF && !fclose(bad));
    assert(!command(MX_IMPORT,1,128));
    assert(command(MX_EXPORT,32,128));
    assert(command(MX_REMOVE,2,0));
    assert(CopyFileW(argv[6],L"incoming.mxp",FALSE));
    assert(command(MX_STAGE,0,0) && ui.staged.version==4 && command(MX_INSTALL,2,0));
    assert(command(MX_LEAVE,0,0) && command(MX_PICK,2,0) && ui.count==1);
    assert(!command(MX_PROGRAM,68,0));
    render();
    assert(command(MX_PICK,1,0) && command(MX_MAINTAIN,2000,0));
    assert(command(MX_REMOVE,2,0));
    assert(command(MX_LEAVE,0,0) && ui.bank==1);
    assert(mx_shutdown());
    assert(mx_boot(disk,&d) && mx_snapshot(&ui) && ui.params[24].value==3);
    graphical();
    assert(mx_shutdown());
    CloseHandle(d.wake);
    puts("PASS product install, restart, PCM, PC, selection, sessions, maintenance and removal");
    return 0;
}
