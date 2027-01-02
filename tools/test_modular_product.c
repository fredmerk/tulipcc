/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "product.h"
#include "lvgl.h"
#include "native_storage.h"
#include "amy.h"
#include "amy_midi.h"
#include "amy_voice_control.h"
#include "modula_ui/header.h"
#include "modula_ui/midi_input_view.h"
#undef assert
#define assert(expr) do { if (!(expr)) { fprintf(stderr,"Assertion %d: %s\n",__LINE__,#expr); exit(1); } } while (0)
static mx_view ui;
static const preset_store *real_disk;
static bool fail, armed;
static unsigned writes;
static bool replace(const char *name,const uint8_t *p,size_t size) {
    if (!strncmp(name,"ms-",3)) {
        writes++;
        if (fail) return false;
    }
    return real_disk->replace(name,p,size);
}
static bool capture(bool enabled) {
    assert(armed!=enabled);
    armed=enabled;
    return true;
}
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
static bool close_ui(void) {
    extern void mx_screen_unmount(void);
    if (mx_screen_ready()) mx_screen_unmount();
    return true;
}
static midi_settings live_route;
static void route(midi_settings *s,bool restore) {
    if (restore) live_route=*s;
    else *s=live_route;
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
static void learn_cc(unsigned cc,unsigned channel,bool admitted) {
    uint8_t msg[]={0xb0+channel-1,cc,100};
    mx_learn_input(msg,sizeof(msg),admitted);
}
static void learn_test(void) {
    unsigned count=writes;
    assert(!audio && ui.learnable && ui.bank==1);
    assert(command(MX_RECORD,25,0) && armed);
    assert(!command(MX_RECORD,1,0) && ui.recording==25);
    uint8_t key[]={0x90,64,90}, pc[]={0xc0,7};
    mx_learn_input(key,3,true);
    mx_learn_input(pc,2,true);
    unsigned reserved[]={0,32,64,120,123,127,6,38,96,101};
    for (unsigned i=0;i<sizeof(reserved)/sizeof(*reserved);i++) learn_cc(reserved[i],1,true);
    learn_cc(72,1,false);
    learn_cc(73,2,true);
    assert(command(MX_RECORD,25,0) && !armed && writes==count && ui.params[24].cc==2);
    assert(command(MX_RECORD,1,0));
    learn_cc(2,1,true);
    assert(!command(MX_RECORD,1,0) && ui.conflict==25 && writes==count);
    assert(command(MX_RECORD,1,0));
    learn_cc(20,1,true);
    mx_learn_lost();
    mx_tick();
    assert(mx_snapshot(&ui) && !ui.recording && !armed && writes==count);
    assert(command(MX_RECORD,1,0));
    learn_cc(24,1,true);
    assert(command(MX_DISARM,0,0) && !armed && writes==count);
    assert(command(MX_RECORD,25,0));
    learn_cc(28,1,true);
    learn_cc(29,1,true);
    learn_cc(64,1,true);
    mx_tick();
    assert(mx_snapshot(&ui) && ui.candidate==29 && ui.heard_channel==1);
    assert(command(MX_RECORD,25,0) && !armed && ui.params[24].cc==2 && ui.params[24].draft_cc==29);
    assert(command(MX_RECORD,2,0));
    learn_cc(29,1,true);
    assert(!command(MX_RECORD,2,0) && ui.conflict==25 && ui.changes==1);
    assert(command(MX_RECORD,2,0));
    learn_cc(22,1,true);
    assert(command(MX_RECORD,2,0) && ui.changes==2 && writes==count);
    assert(command(MX_DISARM,0,0) && !ui.changes && ui.params[24].draft_cc==2);
    assert(command(MX_LEARN_SAVE,0,0) && writes==count);
    assert(command(MX_RECORD,25,0));
    learn_cc(29,1,true);
    assert(command(MX_RECORD,25,0) && command(MX_RECORD,2,0));
    learn_cc(22,1,true);
    assert(!command(MX_LEARN_SAVE,0,0) && armed);
    assert(command(MX_RECORD,2,0) && writes==count);
    fail=true;
    assert(!command(MX_LEARN_SAVE,0,0) && ui.params[24].cc==2 && ui.changes==2 && writes==count+1);
    fail=false;
    assert(command(MX_LEARN_SAVE,0,0) && !ui.changes && ui.params[24].cc==29 &&
           ui.params[1].cc==22 && writes==count+2);
    assert(command(MX_LEARN_SAVE,0,0) && writes==count+2);
    assert(command(MX_FORGET,2,0) && ui.changes==1 && ui.params[1].draft_cc==-1);
    assert(!audio && command(MX_RECORD,1,0));
    learn_cc(7,1,true);
    assert(command(MX_LEAVE,0,0) && !armed && ui.bank==1 && writes==count+2);
    assert(ui.params[24].value==3 && ui.params[24].cc==29 && ui.params[0].cc==-1);
    assert(ui.params[1].cc==22);
    assert(command(MX_PICK,32,0) && ui.params[0].cc==-1);
    assert(command(MX_MAINTAIN,2000,0) && command(MX_RECORD,1,0));
    learn_cc(29,1,true);
    assert(command(MX_RECORD,1,0) && command(MX_LEARN_SAVE,0,0) && command(MX_LEAVE,0,0));
    assert(ui.params[0].cc==29 && ui.params[0].value==500);
    assert(command(MX_MAINTAIN,2000,0) && command(MX_FORGET,1,0));
    assert(command(MX_LEARN_SAVE,0,0) && command(MX_LEAVE,0,0) && ui.params[0].cc==-1);
    assert(command(MX_PICK,1,0) && ui.params[24].cc==29);
    puts("PASS silent MIDI Learn, reserved CC, conflicts, failed write, cancel, mapping-only and isolation");
}
static void learn_route_test(void) {
    /* Two distinct driver identities. A temporary controller must work on
     * immediate return without replacing the saved device or channel. */
    live_route=(midi_settings){.channel=1,.id={'A'},.label="TRS"};
    assert(command(MX_MIDI_SAVE,0,0));
    unsigned count=writes;
    live_route=(midi_settings){.channel=2,.id={'B'},.label="USB"};
    assert(command(MX_MAINTAIN,2000,0) && !strcmp(ui.device,"USB") && ui.channel==2);
    assert(command(MX_RECORD,1,0));
    learn_cc(20,2,true);
    assert(command(MX_RECORD,1,0) && command(MX_LEARN_SAVE,0,0) && ui.learn_result==2 && writes==count+1);
    assert(command(MX_DISARM,0,0) && command(MX_LEAVE,0,0));
    assert(ui.dirty && ui.channel==2 && !strcmp(ui.device,"USB") && live_route.id[0]=='B');
    assert(ui.saved_channel==1 && !strcmp(ui.saved_device,"TRS") && ui.params[0].cc==20);
    uint8_t pan[]={0xb1,20,127};
    assert(mx_input(pan,sizeof(pan),live_route.channel));
    mx_tick();
    assert(mx_snapshot(&ui) && ui.params[0].value==ui.params[0].high);
    assert(command(MX_MAINTAIN,2000,0) && command(MX_RECORD,1,0));
    learn_cc(20,2,true);
    assert(command(MX_RECORD,1,0) && command(MX_LEARN_SAVE,0,0) && ui.learn_result==1 && writes==count+1);
    assert(command(MX_LEAVE,0,0) && live_route.id[0]=='B');
    assert(command(MX_PICK,32,0) && live_route.id[0]!='B');
    assert(command(MX_PICK,1,0) && live_route.id[0]=='A' && ui.channel==1 && !ui.dirty);
    assert(writes==count+1);
    puts("PASS Learn uses the live route on exit and keeps the saved route on reselection");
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

static lv_obj_t *find_label(lv_obj_t *obj,const char *text,bool visible) {
    if (lv_obj_has_flag(obj,LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(obj,&lv_label_class) && lv_label_get_text(obj) &&
        !strcmp(lv_label_get_text(obj),text) && (!visible || lv_obj_is_visible(obj)))
        return lv_obj_get_parent(obj);
    for (unsigned i=0;i<lv_obj_get_child_count(obj);i++) {
        lv_obj_t *found=find_label(lv_obj_get_child(obj,i),text,visible);
        if (found) return found;
    }
    return NULL;
}

static lv_obj_t *by_label(lv_obj_t *obj,const char *text) {
    return find_label(obj,text,false);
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

static lv_indev_data_t sample;

static void read_pointer(lv_indev_t *input,lv_indev_data_t *data) {
    (void)input;
    *data=sample;
}

static void pointer(lv_indev_t *input,int x,int y,bool down) {
    sample=(lv_indev_data_t){.point={x,y},.state=down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED};
    lv_indev_read(input);
    pump();
}

static void tap(lv_indev_t *input,int x,int y) {
    pointer(input,x,y,true);
    pointer(input,x,y,false);
}

static void capture_frame(lv_display_t *display,const uint8_t *pixels,const char *variable) {
    const char *path=getenv(variable);
    if (!path) return;
    lv_refr_now(display);
    FILE *frame=fopen(path,"wb");
    assert(frame && fwrite(pixels,1,1024*600,frame)==1024*600 && !fclose(frame));
}

static void check_noyu_fonts(lv_obj_t *root) {
    lv_obj_t *light=by_label(root,"LIGHT"), *preset=by_label(root,"001  Dream");
    assert(light && preset);
    const lv_font_t *digits=lv_obj_get_style_text_font(lv_obj_get_child(light,2),0);
    const lv_font_t *title=lv_obj_get_style_text_font(lv_obj_get_child(preset,0),0);
    assert(title==&lv_font_montserrat_18 && digits!=title);
    lv_font_glyph_dsc_t glyph;
    for (uint32_t ch='0';ch<='9';ch++) {
        assert(lv_font_get_glyph_dsc(digits,&glyph,ch,0) && glyph.resolved_font==digits);
    }
    for (const char *ch="001  Dream*";*ch;ch++) {
        assert(lv_font_get_glyph_dsc(title,&glyph,(uint32_t)*ch,0) && glyph.resolved_font==title);
    }
    assert(lv_font_get_glyph_dsc(digits,&glyph,'%',0) && glyph.resolved_font==title);
    puts("PASS NO-YU numeric glyphs, fallback and common preset label font");
}

static void check_noyu_picker(lv_obj_t *root,lv_indev_t *touch,lv_display_t *display,const uint8_t *pixels) {
    lv_obj_t *selector=find_label(root,"001  Dream",true);
    assert(selector && lv_obj_check_type(selector,&lv_dropdown_class));
    tap(touch,280,32);
    assert(lv_dropdown_is_open(selector) && by_label(root,"FIND PRESET"));
    capture_frame(display,pixels,"MX_PRESET_FRAME");
    assert(mx_screen_key("Silver",0) && lv_dropdown_get_selected(selector)==1);
    tap(touch,70,350);
    assert(!lv_dropdown_is_open(selector) && lv_dropdown_get_selected(selector)==0);

    tap(touch,280,32);
    assert(mx_screen_key("Silver",0));
    lv_obj_t *select=by_label(root,"Select");
    assert(select);
    lv_area_t action;
    lv_obj_get_coords(select,&action);
    tap(touch,(action.x1+action.x2)/2,(action.y1+action.y2)/2);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.slot==1 && by_label(root,"002  Silver Air"));

    tap(touch,280,32);
    lv_obj_t *list=lv_dropdown_get_list(selector);
    lv_obj_scroll_to_y(list,0,LV_ANIM_OFF);
    lv_obj_update_layout(list);
    assert(lv_obj_get_style_text_font(list,LV_PART_MAIN)==&lv_font_montserrat_18);
    lv_area_t bounds;
    lv_obj_get_coords(list,&bounds);
    pointer(touch,280,bounds.y2-18,true);
    pointer(touch,280,(bounds.y1+bounds.y2)/2,true);
    pointer(touch,280,bounds.y1+25,true);
    pointer(touch,280,bounds.y1+25,false);
    assert(lv_dropdown_is_open(selector) && lv_obj_get_scroll_y(list)>0);
    lv_obj_scroll_to_y(list,0,LV_ANIM_OFF);
    lv_obj_update_layout(list);
    lv_area_t label;
    lv_obj_get_coords(lv_obj_get_child(list,0),&label);
    tap(touch,label.x1+15,label.y1+9);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.slot==0 && by_label(root,"001  Dream"));
    puts("PASS NO-YU preset drop-down typography, scroll, outside cancellation, search and direct recall");
}

static void wait_for_sound(const char *name) {
    for (unsigned i=0;i<150;i++) {
        pump();
        mx_snapshot(&ui);
        if (ui.slot==64 && !strcmp(ui.presets[64].name,name) &&
            ui.presets[64].status==PRESET_OK) return;
        Sleep(2);
    }
    assert(0);
}

static void noyu_graphical(lv_obj_t *root,lv_indev_t *touch,lv_display_t *display,const uint8_t *pixels,
                           bool fonts_only) {
    capture_frame(display,pixels,"MX_NOJU_FRAME");
    if (!fonts_only) {
        assert(by_label(root,"001  Init") && by_label(root,"Noise"));
        tap(touch,142,580);
        pump(); pump();
        assert(mx_snapshot(&ui) && ui.params[24].value>0);
        assert(command(MX_RESET,0,0) && ui.params[24].value==0);
        pump();
        lv_indev_read(touch);
    }
    tap(touch,60,32);
    fire(lv_layer_top(),"32   NO-YU",LV_EVENT_CLICKED);
    pump(); pump();
    lv_indev_read(touch);
    assert(mx_snapshot(&ui) && ui.bank==32 && ui.count==8);
    assert(by_label(root,"001  Dream") && by_label(root,"X  GRAIN") && by_label(root,"Y  YANCHA"));
    assert(by_label(root,"MASTER") && by_label(root,"100%"));
    capture_frame(display,pixels,"MX_FRAME");
    if (fonts_only) {
        check_noyu_fonts(root);
        check_noyu_picker(root,touch,display,pixels);
        return;
    }
    check_noyu_fonts(root);
    check_noyu_picker(root,touch,display,pixels);

    modula_header_midi(MODULA_MIDI_ACTIVE,(modula_midi_counters){.received=3,.rx_dropped=1},lv_tick_get());
    tap(touch,673,35);
    assert(by_label(root,"MIDI   /   SESSION"));
    tap(touch,80,115);
    assert(ui.params[0].value==14);

    lv_obj_t *light=by_label(root,"LIGHT");
    assert(light);
    lv_color_t background=lv_obj_get_style_bg_color(light,LV_PART_MAIN);
    lv_color_t fill=lv_obj_get_style_bg_color(lv_obj_get_child(light,0),LV_PART_MAIN);
    pointer(touch,24,166,true);
    assert(lv_obj_has_state(light,LV_STATE_PRESSED));
    assert(lv_color_eq(background,lv_obj_get_style_bg_color(light,LV_PART_MAIN)) &&
           lv_color_eq(fill,lv_obj_get_style_bg_color(lv_obj_get_child(light,0),LV_PART_MAIN)));
    assert(ui.params[0].value==14);
    pointer(touch,64,166,true);
    pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==23);
    pointer(touch,63,166,true);
    pointer(touch,65,166,true);
    pointer(touch,64,142,true);
    pump();
    mx_snapshot(&ui);
    assert(ui.params[0].value==23);
    pointer(touch,64,142,false);
    pointer(touch,120,156,true);
    pointer(touch,123,132,true);
    pointer(touch,123,132,false);
    pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==25);
    tap(touch,80,110);
    tap(touch,80,110);
    pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==14);

    pointer(touch,80,110,true);
    lv_tick_inc(650);
    pointer(touch,80,110,true);
    pointer(touch,80,110,false);
    fire(root,"Assign X",LV_EVENT_CLICKED);
    pump();
    assert(by_label(root,"X  LIGHT"));
    pointer(touch,512,300,true);
    pointer(touch,800,150,true);
    pointer(touch,800,150,false);
    for (unsigned i=0;i<3;i++) pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==100 && ui.params[5].value>75);
    int held_y=ui.params[5].value;
    tap(touch,575,578);
    tap(touch,300,475);
    for (unsigned i=0;i<28;i++) pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==100 && ui.params[5].value==held_y);
    tap(touch,350,120);
    const uint8_t recall_pc[]={0xc0,1};
    assert(mx_input(recall_pc,sizeof(recall_pc),1));
    for (unsigned i=0;i<28;i++) pump();
    mx_snapshot(&ui);
    assert(ui.slot==1 && ui.params[0].value==90 && ui.params[5].value==0);

    assert(command(MX_ASSIGN,1,20) && command(MX_MIDI_SAVE,0,0));
    uint8_t cc[]={0xb0,20,64};
    assert(mx_input(cc,sizeof(cc),1));
    pump();
    assert(mx_snapshot(&ui) && ui.params[0].value==50 && by_label(root,"50"));

    tap(touch,806,35);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.master>35 && ui.master<65 && !by_label(root,"100%"));
    tap(touch,918,35);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.master==100 && by_label(root,"100%"));

    fire(root,LV_SYMBOL_SAVE,LV_EVENT_CLICKED);
    assert(by_label(root,"SAVE PRESET") && mx_screen_key("Aurora",0));
    assert(mx_screen_key(NULL,LV_KEY_ENTER));
    wait_for_sound("Aurora");
    assert(by_label(root,"065  Aurora") && ui.params[0].value==50);
    fire(root,LV_SYMBOL_SAVE,LV_EVENT_CLICKED);
    assert(mx_screen_key("Aurora II",0) && mx_screen_key(NULL,LV_KEY_ENTER));
    assert(by_label(root,"Overwrite?") && !strcmp(ui.presets[64].name,"Aurora"));
    assert(mx_screen_key(NULL,LV_KEY_ENTER));
    wait_for_sound("Aurora II");
    assert(by_label(root,"065  Aurora II") && ui.params[0].value==50);
    fire(root,LV_SYMBOL_SAVE,LV_EVENT_CLICKED);
    assert(mx_screen_key("Stale",0) && mx_screen_key(NULL,LV_KEY_ENTER));
    assert(by_label(root,"Overwrite?"));
    uint8_t pc[]={0xc0,1};
    assert(mx_input(pc,sizeof(pc),1) && mx_screen_key(NULL,LV_KEY_ENTER));
    pump();
    assert(mx_snapshot(&ui) && ui.slot==1 && ui.result<0 &&
           !strcmp(ui.presets[64].name,"Aurora II") && !by_label(root,"SAVE PRESET"));

    const uint8_t chord[]={48,55,60,63,67,72};
    for (unsigned i=0;i<sizeof(chord);i++) {
        uint8_t note[]={0x90,chord[i],100};
        assert(mx_input(note,sizeof(note),1));
    }
    bool heard=false;
    for (unsigned i=0;i<40;i++) {
        const int16_t *pcm=amy_simple_fill_buffer();
        for (unsigned j=0;j<AMY_BLOCK_SIZE*AMY_NCHANS;j++) heard |= pcm[j]!=0;
    }
    assert(heard);
    tap(touch,980,31);
    assert(amy_voice_panic_pending() && amy_voice_service_panic());
    for (unsigned i=0;i<6;i++) {
        const int16_t *pcm=amy_simple_fill_buffer();
        for (unsigned j=0;j<AMY_BLOCK_SIZE*AMY_NCHANS;j++) assert(!pcm[j]);
    }
    tap(touch,60,32);
    fire(lv_layer_top(),"01   NOJU",LV_EVENT_CLICKED);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.bank==1 && by_label(root,"Noise") && by_label(root,"MASTER"));
    puts("PASS NOJU / NO-YU header, pointer gestures, named save, overwrite and stale Save, MIDI CC, master and PANIC");
}

static double grain_rms(unsigned value,uint8_t pitch) {
    assert(command(MX_PARAMETER,3,value));
    mx_clear_input();
    amy_voice_request_panic();
    assert(amy_voice_service_panic());
    const uint8_t note[]={0x90,pitch,100};
    assert(mx_input(note,sizeof(note),1));
    const unsigned blocks=512;
    const unsigned samples=AMY_BLOCK_SIZE*AMY_NCHANS;
    double energy=0;
    for (unsigned i=0;i<2*blocks;i++) {
        const int16_t *pcm=amy_simple_fill_buffer();
        if (i>=blocks)
            for (unsigned j=0;j<samples;j++) energy+=(double)pcm[j]*pcm[j];
    }
    assert(energy>0);
    return sqrt(energy/(blocks*samples));
}

static void grain_levels(void) {
    assert(command(MX_PICK,32,0) && ui.count==8);
    for (unsigned preset=0;preset<3;preset++) {
        assert(command(MX_PROGRAM,preset,0) && command(MX_PARAMETER,6,0));
        for (uint8_t pitch=60;pitch<=72;pitch+=12) {
            double low=grain_rms(49,pitch), high=grain_rms(50,pitch);
            printf("GRAIN preset %u note %u: RMS 49 %.2f, 50 %.2f; step %+.2f dB\n",
                   preset+1,pitch,low,high,20*log10(high/low));
        }
    }
}

static void graphical(bool noyu,bool fonts_only) {
    static uint8_t pixels[1024*600];
    lv_init();
    lv_display_t *d=lv_display_create(1024,600);
    assert(d);
    lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB332);
    lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d,flush);
    lv_obj_t *input,*channel;
    assert(mx_screen(&input,&channel,amy_voice_request_panic));
    if (noyu) {
        assert(modula_midi_input_view_create(lv_screen_active(),input,channel,NULL,NULL,NULL));
        modula_midi_channel_view_sync(1);
    }
    lv_indev_t *touch=lv_indev_create();
    assert(touch);
    lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch,read_pointer);
    lv_refr_now(d);
    for (size_t k=1;k<sizeof(pixels);k++) assert(pixels[k]==pixels[0]);
    assert(!mx_screen_ready());
    pump();
    lv_indev_read(touch);
    lv_obj_t *root=lv_screen_active();
    if (noyu) {
        noyu_graphical(root,touch,d,pixels,fonts_only);
        mx_screen_finish();
        lv_deinit();
        return;
    }
    lv_refr_now(d);
    if (getenv("MX_FRAME")) {
        FILE *frame=fopen(getenv("MX_FRAME"),"wb");
        assert(frame && fwrite(pixels,1,sizeof(pixels),frame)==sizeof(pixels) && !fclose(frame));
    }
    lv_obj_t *panic=by_label(lv_layer_top(),"PANIC");
    assert(panic && lv_obj_get_x(panic)==947 && lv_obj_get_width(panic)==70);
    lv_dropdown_open(channel);
    lv_dropdown_close(channel);
    tap(touch,683,578);
    unsigned prior_writes=writes;
    fire(lv_layer_top(),"Pan A",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"+",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"APPLY",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && ui.params[0].cc==20 && ui.params[0].draft_cc==21);
    lv_refr_now(d);
    if (getenv("MX_MIDI")) {
        FILE *frame=fopen(getenv("MX_MIDI"),"wb");
        assert(frame && fwrite(pixels,1,sizeof(pixels),frame)==sizeof(pixels) && !fclose(frame));
    }
    for (int i=0;i<4;i++) fire(lv_layer_top(),"Next",LV_EVENT_CLICKED);
    assert(by_label(lv_layer_top(),"Noise") && by_label(lv_layer_top(),"CC 29"));
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && !ui.changes && ui.params[0].cc==20 && writes==prior_writes);
    fire(root,"MIDI",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"Pan A",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"+",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"APPLY",LV_EVENT_CLICKED);
    pump();
    fail=true;
    fire(lv_layer_top(),"SAVE",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && ui.result<0 && ui.params[0].cc==20 && ui.changes==1);
    fail=false;
    fire(lv_layer_top(),"SAVE",LV_EVENT_CLICKED);
    pump();
    assert(by_label(lv_layer_top(),"MIDI session saved."));
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && !ui.changes && ui.params[0].cc==21 && writes==prior_writes+2);
    puts("PASS uniform startup, MIDI draft, cancel, failed save and confirmed session");
    assert(by_label(root,"Noise") && by_label(root,"MASTER"));
    lv_obj_t *face=by_label(root,"MASTER");
    assert(lv_obj_get_width(face)==1024 && lv_obj_get_height(face)==600);
    lv_obj_t *volume=NULL;
    for (unsigned i=0;i<lv_obj_get_child_count(face);i++) {
        lv_obj_t *o=lv_obj_get_child(face,i);
        if (lv_obj_check_type(o,&lv_slider_class) && lv_obj_get_x(o)==775) volume=o;
    }
    assert(volume);
    tap(touch,820,35);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.master>60 && ui.master<85);
    fire(face,LV_SYMBOL_REFRESH,LV_EVENT_CLICKED);
    pump(); pump();
    assert(mx_snapshot(&ui) && ui.master==100);
    assert(command(MX_PARAMETER,25,1));
    pump();
    fire(face,LV_SYMBOL_SAVE,LV_EVENT_CLICKED);
    assert(by_label(root,"SAVE PRESET"));
    assert(mx_screen_key("MX Test",0) && mx_screen_key(NULL,LV_KEY_ENTER));
    for (unsigned i=0;i<150;i++) {
        pump();
        if (mx_snapshot(&ui) && ui.slot==64) break;
        Sleep(2);
    }
    assert(ui.slot==64 && by_label(face,"065  MX Test"));
    assert(command(MX_PARAMETER,25,2) && command(MX_RESET,0,0) && ui.params[24].value==1);
    pump();
    fire(face,LV_SYMBOL_PLUS,LV_EVENT_CLICKED);
    pump(); pump();
    assert(by_label(face,"066  EMPTY"));
    fire(face,LV_SYMBOL_MINUS,LV_EVENT_CLICKED);
    pump(); pump();
    assert(by_label(face,"065  MX Test"));
    puts("PASS original facade, named Save, Reset, empty preset, navigation and master");

    uint8_t note[]={0x90,60,105}, pedal[]={0xb0,64,127};
    assert(mx_input(note,3,1));
    assert(!mx_input(pedal,3,1));
    amy_event_midi_message_received(pedal,3,0);
    assert(command(MX_PICK,32,0));
    for (int i=0;i<6;i++) {
        int16_t *pcm=amy_simple_fill_buffer();
        for (int j=0;j<AMY_BLOCK_SIZE*AMY_NCHANS;j++) assert(!pcm[j]);
    }
    pump(); pump();
    lv_indev_read(touch);
    lv_obj_update_layout(root);
    tap(touch,60,32);
    fire(lv_layer_top(),"32   NO-TP",LV_EVENT_CLICKED);
    pump();
    bool read=mx_snapshot(&ui);
    assert(read && ui.bank==32);
    assert(by_label(root,"001  Factory") && !ui.panel && !ui.preset_named);
    assert(command(MX_PARAMETER,1,650));
    pump();
    fire(root,LV_SYMBOL_SAVE,LV_EVENT_CLICKED);
    assert(by_label(root,"SAVE PRESET") && !by_label(root,"Name   /   12 characters"));
    assert(mx_screen_key(NULL,LV_KEY_ENTER));
    wait_for_sound("");
    assert(by_label(root,"065  User") && ui.params[0].value==650);
    assert(command(MX_PROGRAM,0,0) && command(MX_PROGRAM,64,0) && ui.params[0].value==650);
    puts("PASS template inherits the selector, numbered save and recall without a panel");
    fire(root,LV_SYMBOL_SETTINGS,LV_EVENT_PRESSED);
    lv_tick_inc(2001);
    fire(root,LV_SYMBOL_SETTINGS,LV_EVENT_RELEASED);
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    pump();
    assert(audio);
    fire(root,LV_SYMBOL_SETTINGS,LV_EVENT_PRESSED);
    lv_tick_inc(2001);
    fire(root,LV_SYMBOL_SETTINGS,LV_EVENT_RELEASED);
    fire(lv_layer_top(),"CONTINUE",LV_EVENT_CLICKED);
    pump();
    assert(!audio && mx_snapshot(&ui) && ui.mode==MX_MAINTENANCE);
    assert(command(MX_LEAVE,0,0) && command(MX_PICK,1,0));
    pump();
    assert(command(MX_MAINTAIN,2000,0));
    pump();
    lv_refr_now(d);
    if (getenv("MX_STOPPED")) {
        FILE *frame=fopen(getenv("MX_STOPPED"),"wb");
        assert(frame && fwrite(pixels,1,sizeof(pixels),frame)==sizeof(pixels) && !fclose(frame));
    }
    fire(root,"MIDI Learn",LV_EVENT_CLICKED);
    fire(lv_layer_top(),"RECORD",LV_EVENT_CLICKED);
    pump();
    learn_cc(30,1,true);
    pump();
    fire(lv_layer_top(),"RECORDING",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && ui.changes==1 && ui.params[0].cc==21);
    assert(command(MX_RECORD,2,0));
    pump();
    learn_cc(31,1,true);
    pump();
    assert(by_label(lv_layer_top(),"RECORDING"));
    lv_refr_now(d);
    if (getenv("MX_LEARN")) {
        FILE *frame=fopen(getenv("MX_LEARN"),"wb");
        assert(frame && fwrite(pixels,1,sizeof(pixels),frame)==sizeof(pixels) && !fclose(frame));
    }
    fire(lv_layer_top(),"RECORDING",LV_EVENT_CLICKED);
    pump();
    assert(by_label(lv_layer_top(),"CC 30") && by_label(lv_layer_top(),"CC 31"));
    fire(lv_layer_top(),"SAVE",LV_EVENT_CLICKED);
    pump();
    assert(mx_snapshot(&ui) && ui.learn_result==2 && !ui.changes);
    assert(ui.params[0].cc==30 && ui.params[1].cc==31);
    fire(lv_layer_top(),"CANCEL",LV_EVENT_CLICKED);
    pump();
    fire(root,"EXIT MAINTENANCE",LV_EVENT_CLICKED);
    pump();
    assert(audio && mx_snapshot(&ui) && ui.bank==1 && ui.params[0].cc==30);
    mx_screen_finish();
    lv_deinit();
    puts("PASS LVGL picker, long press, cancellation and maintenance exit");
}

int wmain(int argc,wchar_t **argv) {
    wchar_t root[MAX_PATH];
    bool fonts_only=argc==4 && !wcscmp(argv[3],L"--noyu-fonts");
    bool noyu=fonts_only || (argc==4 && !wcscmp(argv[3],L"--noyu"));
    assert((argc==7 || argc==3 || noyu) && GetCurrentDirectoryW(MAX_PATH,root)<MAX_PATH);
    mx_directory(root);
    real_disk=native_preset_store(root);
    preset_store wrapper={real_disk->read,replace};
    const preset_store *disk=&wrapper;
    mx_device d={start,stop,fence,route,CreateEventW(NULL,FALSE,FALSE,NULL),close_ui,capture};
    assert(mx_boot(disk,&d) && mx_snapshot(&ui) && ui.mode==MX_MAINTENANCE);
    if (argc==3 || noyu) {
        for(int i=1;i<=2;i++) {
            assert(CopyFileW(argv[i],L"incoming.mxp",FALSE));
            assert(command(MX_STAGE,0,0) && command(MX_INSTALL,i==1?1:32,0));
        }
        assert(command(MX_LEAVE,0,0) && ui.bank==1);
        if (noyu) {
            if (getenv("MX_GRAIN_LEVELS")) grain_levels();
            else graphical(true,fonts_only);
            assert(mx_shutdown());
            CloseHandle(d.wake);
            return 0;
        }
        assert(command(MX_PARAMETER,25,3) && command(MX_MIDI_SAVE,0,0));
    } else {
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
        assert(command(MX_MAINTAIN,2000,0));
        assert(CopyFileW(argv[1],L"incoming.mxp",FALSE));
        assert(command(MX_STAGE,0,0) && command(MX_INSTALL,1,0) && command(MX_LEAVE,0,0));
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
    }
    assert(command(MX_PARAMETER,25,1) && command(MX_MAINTAIN,2000,0));
    learn_test();
    learn_route_test();
    assert(mx_shutdown());
    assert(mx_boot(disk,&d) && mx_snapshot(&ui) && ui.params[24].value==3);
    assert(ui.params[24].cc==29 && ui.params[0].cc==20);
    assert(ui.channel==1 && live_route.id[0]=='A');
    graphical(false,false);
    assert(mx_shutdown());
    CloseHandle(d.wake);
    if (argc==7) puts("PASS product install, restart, PCM, PC, selection, sessions, maintenance and removal");
    else puts("PASS menu profile with existing NOJU and NO-TP packages");
    return 0;
}
