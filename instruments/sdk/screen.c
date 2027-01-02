/* SPDX-License-Identifier: MIT */
#include "product.h"
#include "modula_ui/header.h"
#include <stdio.h>
#include "widgets.h"
#include "preset_view.h"
#include <stdatomic.h>
#ifdef _WIN32
void __stdcall Sleep(unsigned long);
#else
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_ui.h"
#endif
/* No code pointer may outlive its package. Only the UI owner destroys
 * the subtree and acknowledges a fence. The control owner waits without
 * holding a mailbox, driver or AMY lock. */
static atomic_uint detach, ready, finished;
static lv_obj_t *play_root, *custom, *midi_button, *busy;
static modula_header common;
static int master_target = -1;
static const mx_panel *mounted;
static mx_gesture outgoing;
static bool unsent;
static void gate_touch(bool value) {
#ifdef _WIN32
    if (value) lv_obj_add_flag(lv_layer_top(),LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(lv_layer_top(),LV_OBJ_FLAG_CLICKABLE);
#else
    native_ui_set_loading(value);
#endif
}
bool mx_screen_ready(void) { return atomic_load(&ready); }
bool mx_screen_key(const char *text,int key) {
    return !atomic_load(&detach) &&
        (mx_preset_view_key(text,key) || (mounted && mounted->key(text,key)));
}
void mx_screen_published(void) {
    unsigned expected=2;
    atomic_compare_exchange_strong(&detach,&expected,3);
}
bool mx_screen_detach(void) {
    if (atomic_load(&finished)) return true;
    atomic_store(&ready,0);
    atomic_store(&detach,1);
    for (unsigned i=0;i<750;i++) {
        if (atomic_load(&detach)==2 || atomic_load(&finished)) return true;
#ifdef _WIN32
        Sleep(2);
#else
        vTaskDelay(1);
#endif
    }
    return false;
}

static mx_view v;
static lv_obj_t *surface, *modal, *feedback, *input, *channel, *panic_button, *gear;
static lv_obj_t *sliders[6], *values[6], *captions[6];
static unsigned first, slot, target=1, assigned, cc, held, midi_feedback;
static uint32_t pressed;
static void (*panic_action)(void);
static bool waiting, editing, learning, midi_open, editing_cc;
static unsigned page;
static lv_obj_t *learn_hint,*remove_button,*transfer[3],*stage_info,*midi_status;
static lv_obj_t *midi_live[6], *midi_header;
static lv_obj_t *learn_last;
static lv_obj_t *learn_button, *target_label, *learn_status;
static unsigned displayed_recording;
enum { PICKER=100, GEAR, CONTINUE, CANCEL, BACK, FORWARD,
       BANK=111, CONTROL=200, MAP=300, LESS=400, MORE, CONFIRM, REMOVE, TRUST, EXPORT_ONE, IMPORT_BANK, MIDI, MIDI_BACK, MIDI_NEXT, LEARN, LEARN_BACK, LEARN_NEXT, ARM=500, CLEAR=600 };

static void show(lv_obj_t *obj, bool visible) {
    if (visible) lv_obj_remove_flag(obj,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj,LV_OBJ_FLAG_HIDDEN);
}
static void click(lv_event_t *ev);
static lv_obj_t *button(lv_obj_t *parent, int x, int y, int width, const char *label, unsigned cmd) {
    lv_obj_t *box=header_field(parent,"",x,width);
    lv_label_set_text(lv_obj_get_child(box,0),label);
    lv_obj_set_y(box,y);
    if (cmd) lv_obj_add_event_cb(box,click,LV_EVENT_CLICKED,(void *)(uintptr_t)cmd);
    return box;
}
static void title(lv_obj_t *parent, const char *text,int x,int y) {
    lv_label_set_text(header_label(parent,"",x,y,&lv_font_montserrat_18,CREAM),text);
}
static void dismiss(void) {
    if (modal) lv_obj_delete(modal);
    modal=NULL;
    displayed_recording=0;
}
static lv_obj_t *make_dialog(const char *name,bool cancel) {
    dismiss();
    modal=lv_obj_create(lv_layer_top());
    lv_obj_set_size(modal,1024,600);
    lv_obj_set_style_bg_opa(modal,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(modal,lv_color_hex(BACKGROUND),0);
    lv_obj_set_style_border_width(modal,0,0);
    lv_obj_set_style_radius(modal,0,0);
    lv_obj_set_style_pad_all(modal,0,0);
    lv_obj_remove_flag(modal,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(modal,click,LV_EVENT_CLICKED,(void *)(uintptr_t)CANCEL);
    lv_obj_t *box=lv_obj_create(modal);
    header_box_style(box,BACKGROUND,BORDER);
    lv_obj_set_pos(box,54,44);
    lv_obj_set_size(box,916,510);
    lv_obj_set_style_text_font(box,&lv_font_montserrat_18,0);
    lv_obj_set_style_text_color(box,lv_color_hex(CREAM),0);
    lv_obj_set_style_pad_all(box,0,0);
    title(box,name,22,20);
    if (cancel) button(box,748,10,140,"CANCEL",CANCEL);
    if (v.mode==MX_PLAY) lv_obj_move_foreground(panic_button);
    return box;
}
static lv_obj_t *dialog(const char *name) { return make_dialog(name,true); }
static lv_obj_t *caption(lv_obj_t *box,const char *s,int x,int y,unsigned color) {
    lv_obj_t *o=header_label(box,"",x,y,&lv_font_montserrat_12,color);
    lv_label_set_text(o,s);
    return o;
}
static lv_obj_t *action(lv_obj_t *box,int x,int y,int w,const char *s,unsigned cmd,bool primary) {
    lv_obj_t *o=button(box,x,y,w,s,cmd);
    lv_obj_set_height(o,40);
    lv_obj_set_style_text_font(o,&lv_font_montserrat_12,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(primary ? AMBER : PANEL),0);
    lv_obj_set_style_text_color(o,lv_color_hex(primary ? BACKGROUND : CREAM),0);
    lv_obj_set_style_border_width(o,0,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(BORDER),LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(o,lv_color_hex(BACKGROUND),LV_STATE_DISABLED);
    lv_obj_set_style_text_color(o,lv_color_hex(BORDER),LV_STATE_DISABLED);
    lv_obj_set_style_border_color(o,lv_color_hex(PANEL),LV_STATE_DISABLED);
    lv_obj_set_style_border_width(o,1,LV_STATE_DISABLED);
    return o;
}
static void enable(lv_obj_t *obj,bool on) {
    if (on) lv_obj_remove_state(obj,LV_STATE_DISABLED);
    else lv_obj_add_state(obj,LV_STATE_DISABLED);
}
static void rule(lv_obj_t *box,int x,int y,int width) {
    lv_obj_t *o=lv_obj_create(box);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o,x,y);
    lv_obj_set_size(o,width,1);
    lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(PANEL),0);
}
static void thumbnail(lv_event_t *event) {
    const mx_item *item=lv_event_get_user_data(event);
    lv_area_t box;
    lv_obj_get_coords(lv_event_get_target(event),&box);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color=lv_color_hex(item->accent);
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
        if (!(item->icon[y] & (128>>x))) continue;
        int a=box.x1+6+x*3,b=box.y1+12+y*3;
        lv_area_t pixel={a,b,a+2,b+2};
        lv_draw_rect(lv_event_get_layer(event),&paint,&pixel);
    }
}
static void picker(void) {
    lv_obj_t *box=dialog("Instruments     /     CC0 = 0     CC32 = bank - 1");
    for (unsigned i=0;i<32;i++) {
        char name[28];
        snprintf(name,sizeof(name),"%02u   %s",i+1,v.items[i].identity?v.items[i].name:"--");
        lv_obj_t *b=button(box,18+220*(i%4),65+53*(i/4),209,name,BANK+i);
        if (v.items[i].identity) {
            lv_obj_set_height(b,49);
            const mx_item *item=&v.items[i];
            lv_obj_add_event_cb(b,thumbnail,LV_EVENT_DRAW_MAIN,(void *)item);
            lv_obj_t *label=lv_obj_get_child(b,0);
            lv_obj_set_width(label,166);
            lv_obj_set_height(label,22);
            lv_label_set_long_mode(label,LV_LABEL_LONG_CLIP);
            lv_obj_align(label,LV_ALIGN_LEFT_MID,31,-10);
            label=lv_label_create(b);
            lv_label_set_text(label,item->description);
            lv_obj_set_width(label,166);
            lv_obj_set_height(label,22);
            lv_label_set_long_mode(label,LV_LABEL_LONG_CLIP);
            lv_obj_set_style_text_color(label,lv_color_hex(item->accent),0);
            lv_obj_align(label,LV_ALIGN_LEFT_MID,31,10);
        }
        if (!v.items[i].identity && v.mode==MX_PLAY) lv_obj_add_state(b,LV_STATE_DISABLED);
    }
}
static void cc_text(char *s,int cc) {
    if (cc<0) strcpy(s,"Unassigned");
    else snprintf(s,16,"CC %d",cc);
}
static void route_text(char *s,const char *device,unsigned channel) {
    if (channel) snprintf(s,64,"%.26s   /   Ch %u",device,channel);
    else snprintf(s,64,"%.26s   /   Omni",device);
}
static lv_obj_t *midi_box(bool learn) {
    char s[112];
    snprintf(s,sizeof(s),"%s    /    %.15s",learn?"MIDI Learn":"MIDI session",v.items[v.bank-1].name);
    lv_obj_t *box=make_dialog(s,false);
    caption(box,learn?"MAINTENANCE    /    AUDIO OFF":"PLAY    /    FULL SESSION",656,24,MUTED_CREAM);
    rule(box,24,100,864);
    rule(box,24,412,864);
    if (!v.recording) {
        enable(action(box,24,452,86,"Prev",learn?LEARN_BACK:MIDI_BACK,false),page!=0);
        snprintf(s,sizeof(s),"%u / %u",1+page/6,(v.count+5)/6);
        caption(box,s,126,465,CREAM);
        enable(action(box,176,452,86,"Next",learn?LEARN_NEXT:MIDI_NEXT,false),page+6<v.count);
    }
    action(box,642,452,112,"CANCEL",CANCEL,false);
    enable(action(box,770,452,118,"SAVE",learn?MX_LEARN_SAVE:MX_MIDI_SAVE,true),
           !learn || (!v.recording && v.changes));
    caption(box,learn?"SAVE writes assignments only":"SAVE writes input, channel, CCs and sound",284,465,MUTED_CREAM);
    return box;
}
static void midi_values(void) {
    char route[64],s[112];
    route_text(route,v.device,v.channel);
    snprintf(s,sizeof(s),"Active    %s    /    Sound %03u%s",route,v.slot+1,v.dirty?"    /    Edited":"");
    lv_label_set_text(midi_header,s);
    for (unsigned i=page;i<page+6 && i<v.count;i++)
        lv_label_set_text_fmt(midi_live[i-page],"%d",v.params[i].value);
}
static void midi_dialog(void) {
    char s[140],route[64];
    midi_open=true;
    editing_cc=false;
    lv_obj_t *box=midi_box(false);
    midi_header=header_label(box,"",24,49,&lv_font_montserrat_18,CREAM);
    route_text(route,v.saved_device,v.saved_channel);
    snprintf(s,sizeof(s),"Saved    %s    /    Sound %03u",route,v.saved_slot+1);
    caption(box,v.saved?s:"No saved MIDI session",24,77,MUTED_CREAM);
    caption(box,"PARAMETER",24,113,MUTED_CREAM);
    caption(box,"VALUE",275,113,MUTED_CREAM);
    caption(box,"ACTIVE CC",398,113,MUTED_CREAM);
    caption(box,"PENDING",550,113,AMBER);
    caption(box,"SAVED VALUE / CC",706,113,MUTED_CREAM);
    for (unsigned i=page;i<page+6 && i<v.count;i++) {
        int y=139+45*(i-page);
        const __typeof__(v.params[0]) *p=&v.params[i];
        action(box,24,y,218,p->label,MAP+i-page,false);
        midi_live[i-page]=header_label(box,"",275,y+9,&lv_font_montserrat_18,CREAM);
        cc_text(s,p->cc);
        title(box,s,398,y+9);
        cc_text(s,p->draft_cc);
        caption(box,p->draft_cc!=p->cc?s:"-",550,y+13,AMBER);
        char label[16];
        cc_text(label,p->saved_cc);
        snprintf(s,sizeof(s),"%d   /   %s",p->saved,label);
        caption(box,v.saved?s:"-",706,y+13,CREAM);
    }
    midi_values();
    snprintf(s,sizeof(s),"%u pending    /    Tap a parameter to edit its CC",v.changes);
    midi_status=caption(box,s,24,423,AMBER);
}
static void show_candidate(void) {
    if (!v.candidate) return;
    lv_label_set_text_fmt(learn_status,"Last CC %u    /    Ch %u    /    Tap RECORDING to finish, then SAVE",v.candidate,v.heard_channel);
    lv_label_set_text_fmt(learn_last,"CC %u",v.candidate);
}
static void learn_dialog(void) {
    char line[128];
    if (v.recording && displayed_recording==v.recording && modal) {
        show_candidate();
        return;
    }
    lv_obj_t *box=midi_box(true);
    displayed_recording=v.recording;
    route_text(line,v.device,v.channel);
    title(box,line,24,52);
    snprintf(line,sizeof(line),"%u pending",v.changes);
    caption(box,line,760,57,AMBER);
    caption(box,"PARAMETER",24,113,MUTED_CREAM);
    caption(box,"SAVED",260,113,MUTED_CREAM);
    caption(box,"PENDING",444,113,AMBER);
    caption(box,"CAPTURE",620,113,MUTED_CREAM);
    if (v.recording) strcpy(line,"Move a controller, then tap RECORDING to finish");
    else if (v.conflict && v.conflict<=v.count)
        snprintf(line,sizeof(line),"CC in use by %s. Clear that assignment first.",v.params[v.conflict-1].label);
    else strcpy(line,v.learn_result==3?"Save failed. Saved CCs unchanged. Retry or cancel.":
        v.result<0?"Capture unavailable. Check the selected MIDI input in PLAY.":
        v.learn_result==1?"No change. Nothing written.":
        v.learn_result==2?"Assignments saved. Use MIDI in PLAY to save the input and channel.":
        v.changes?"Changes pending. SAVE confirms all pages. CANCEL discards pending changes.":
        "Tap RECORD, move a controller, then tap RECORDING to finish.");
    learn_status=caption(box,line,24,423,AMBER);
    for (unsigned i=page;i<page+6 && i<v.count;i++) {
        int y=139+45*(i-page);
        const __typeof__(v.params[0]) *p=&v.params[i];
        title(box,p->label,24,y+9);
        cc_text(line,p->cc);
        title(box,line,260,y+9);
        cc_text(line,p->draft_cc);
        bool active=v.recording==i+1;
        lv_obj_t *value=caption(box,active?"Listening...":p->cc!=p->draft_cc?line:"-",444,y+13,AMBER);
        if (active) learn_last=value;
        if (!v.recording || active)
            action(box,620,y,144,active?"RECORDING":"RECORD",ARM+i,active);
        if (!v.recording && p->draft_cc>=0) action(box,780,y,108,"Clear",CLEAR+i,false);
    }
    if (v.recording) show_candidate();
}
static void update(void) {
    editing=true;
    bool music=v.mode==MX_PLAY;
    show(surface,music && !mounted);
    show(midi_button,music);
    show(feedback,!(music && mounted));
    show(input,music);
    show(channel,music);
    show(panic_button,music);
    show(gear,music);
    if (music && common.master.slider) {
        if (master_target < 0 && !lv_obj_has_state(common.master.slider,LV_STATE_PRESSED))
            lv_slider_set_value(common.master.slider,v.master,LV_ANIM_OFF);
        lv_label_set_text_fmt(common.master.value,"%u%%",v.master);
        mx_preset_view_sync(waiting);
    }
    if (music && mounted) {
        mounted->sync(&v.readout);
    } else if (music) {
        for (unsigned j=0;j<6;j++) {
            unsigned i=first+j;
            show(sliders[j],i<v.count);
            show(values[j],i<v.count);
            show(captions[j],i<v.count);
            if (i>=v.count) continue;
            lv_label_set_text(lv_obj_get_child(captions[j],0),v.params[i].label);
            lv_slider_set_range(sliders[j],v.params[i].low,v.params[i].high);
            lv_slider_set_value(sliders[j],v.params[i].value,LV_ANIM_OFF);
            if (v.params[i].cc>=0)
                lv_label_set_text_fmt(values[j],"%d    CC %d",v.params[i].value,v.params[i].cc);
            else lv_label_set_text_fmt(values[j],"%d    --",v.params[i].value);
        }
    } else if (v.mode==MX_MAINTENANCE) {
        lv_label_set_text_fmt(target_label,"Bank %02u   /   %s",target,v.items[target-1].identity ?
            v.items[target-1].name : "Empty");
        bool installed=v.items[target-1].identity!=0;
        bool available=v.learnable && v.bank==target && installed;
        enable(learn_button,available);
        enable(remove_button,installed);
        for (int i=0;i<3;i++) enable(transfer[i],installed && (i!=2 || slot>=64));
        lv_label_set_text(learn_hint,available ? "Edit controller assignments" :
            !installed ? "Install an instrument first" : "Play this bank before learning");
        lv_label_set_text(stage_info,installed ? (slot>=64 ?
            "Export uses the slot selected in PLAY" : "For sound export, select 065-128 in PLAY") :
            "Install an instrument to transfer sounds");
        if (learning && available) learn_dialog();
        if (v.staged.identity) {
            lv_obj_t *box=dialog("Trust native code only after checking the build digest");
            char hex[65];
            for (unsigned i=0;i<32;i++) snprintf(hex+i*2,3,"%02x",v.staged.digest[i]);
            char version[78];
            snprintf(version,sizeof(version),"%s   v%u   /   ABI 1   /   Schema %u",
                     v.staged.name,v.staged.version,v.staged.schema);
            title(box,version,40,96);
            title(box,v.staged.description,40,140);
            title(box,hex+32,40,258);
            hex[32]=0;
            title(box,hex,40,220);
            char label[80];
            snprintf(label,sizeof(label),"Install in %02u   /   replace %s",target,v.items[target-1].name);
            button(box,40,380,540,label,TRUST);
        }
    }
    if (v.mode==MX_RETAINED) { dismiss(); show(feedback,true); }
    lv_label_set_text_fmt(feedback,"%s   %s",v.mode==MX_RETAINED?"Stop unconfirmed - restart":
        v.result<0?"Request failed":v.result>0?"OK":"",music && v.dirty?"MIDI edited":"");
    editing=false;
}
static void submit(unsigned cmd,unsigned a,unsigned b) {
    if (waiting) return;
    if (!mx_request(v.epoch,cmd,a,b)) {
        if (midi_feedback) {
            midi_dialog();
            lv_label_set_text(midi_status,"Busy. Try again.");
        }
        midi_feedback=0;
        lv_label_set_text(feedback,"Busy - retry");
        return;
    }
    waiting=true;
    lv_label_set_text(feedback,"Working...");
}
static bool submit_preset(unsigned cmd,unsigned index,const char *name,bool overwrite) {
    if (waiting || modal || atomic_load(&detach)) return false;
    bool queued=cmd==MX_PRESET_SAVE_AS ?
        mx_request_save_as(v.epoch,v.preset_selection,index,name,overwrite) :
        mx_request(v.epoch,cmd,index,0);
    if (queued) waiting=true;
    return queued;
}
static void gesture(lv_event_t *ev) {
    lv_event_code_t code=lv_event_get_code(ev);
    if (code==LV_EVENT_PRESSED) pressed=lv_tick_get();
    if (code==LV_EVENT_PRESS_LOST) pressed=0;
    if (code!=LV_EVENT_RELEASED || !pressed || waiting) return;
    held=lv_tick_elaps(pressed);
    pressed=0;
    if (held<2000) return;
    lv_obj_t *box=dialog("ENTER MAINTENANCE MODE?");
    title(box,"This will stop your current session. Unsaved changes will be lost.",36,170);
    button(box,36,330,180,"CONTINUE",CONTINUE);
}
static void click(lv_event_t *ev) {
    unsigned cmd=(uintptr_t)lv_event_get_user_data(ev);
    if (editing || waiting || atomic_load(&detach) || lv_obj_has_state(lv_event_get_target(ev),LV_STATE_DISABLED)) return;
    if (cmd==CANCEL) {
        if (editing_cc) { midi_dialog(); return; }
        if (midi_open || learning) {
            submit(MX_DISARM,0,0);
            if (!waiting) return;
            midi_open=learning=false;
        }
        dismiss();
        if (v.staged.identity) submit(MX_CANCEL,0,0);
        return;
    }
    if (cmd>=ARM && cmd<ARM+32) { submit(MX_RECORD,cmd-ARM+1,0); return; }
    if (cmd>=CLEAR && cmd<CLEAR+32) { submit(MX_FORGET,cmd-CLEAR+1,0); return; }
    if (cmd>=BANK && cmd<BANK+32) {
        target=cmd-BANK+1;
        dismiss();
        if (v.mode==MX_PLAY) submit(MX_PICK,target,0);
        else {
            update();
            lv_label_set_text_fmt(feedback,"Bank %02u   %s",target,v.items[target-1].name);
        }
        return;
    }
    if (cmd>=CONTROL && cmd<CONTROL+6) {
        unsigned id=first+cmd-CONTROL+1;
        submit(MX_PARAMETER,id,lv_slider_get_value(sliders[cmd-CONTROL]));
        return;
    }
    if (cmd>=MAP && cmd<MAP+6) {
        if (!midi_open) { page=first; midi_open=true; }
        editing_cc=true;
        assigned=page+cmd-MAP;
        cc=v.params[assigned].draft_cc<0?0:v.params[assigned].draft_cc;
    } else if (cmd==LESS || cmd==MORE) {
        do cc=(cc+(cmd==LESS?119:1))%120; while (cc==32 || cc==64 || cc==6 || cc==38 || (cc>=96 && cc<=101));
    } else {
        switch (cmd) {
        case LEARN: learning=true; page=0; learn_dialog(); return;
        case LEARN_BACK: case MIDI_BACK:
            page=page>=6?page-6:0;
            if (learning) learn_dialog(); else midi_dialog();
            return;
        case LEARN_NEXT: case MIDI_NEXT:
            if (page+6<v.count) page+=6;
            if (learning) learn_dialog(); else midi_dialog();
            return;
        case MIDI: page=0; midi_dialog(); return;
        case MX_LEARN_SAVE: submit(cmd,0,0); return;
        case PICKER: picker(); return;
        case CONTINUE: dismiss(); submit(MX_MAINTAIN,held,0); return;
        case BACK: first=first>=6?first-6:0; break;
        case FORWARD: if (first+6<v.count) first+=6; break;
        case EXPORT_ONE: submit(MX_EXPORT,target,slot); return;
        case MX_EXPORT: submit(MX_EXPORT,target,128); return;
        case IMPORT_BANK:
            button(dialog("Merge user sounds? Matching slots will be overwritten."),40,240,260,"IMPORT",MX_IMPORT);
            return;
        case REMOVE: button(dialog("Remove selected instrument?"),40,240,260,"REMOVE",MX_REMOVE); return;
        case TRUST: dismiss(); submit(MX_INSTALL,target,0); return;
        case CONFIRM: midi_feedback=MX_ASSIGN; submit(MX_ASSIGN,assigned+1,cc); return;
        case MX_MIDI_SAVE: midi_feedback=cmd; submit(cmd,0,0); return;
        default: dismiss(); submit(cmd,target,0); return;
        }
        update();
        return;
    }
    lv_obj_t *box=dialog(v.params[assigned].label);
    char label[56];
    snprintf(label,sizeof(label),"MIDI CC  %u    (0 = unassigned)",cc);
    title(box,label,180,208);
    button(box,40,200,110,"-",LESS);
    button(box,600,200,110,"+",MORE);
    button(box,180,310,220,"APPLY",CONFIRM);
}
static lv_obj_t *maintenance;

static void stop_play(void) {
    if (v.mode==MX_PLAY && !atomic_load(&detach)) panic_action();
}

static void master_changed(lv_event_t *event) {
    if (editing || atomic_load(&detach)) return;
    master_target = lv_event_get_target(event)==common.restore_volume ? 100 :
        lv_slider_get_value(common.master.slider);
}

static void unmount_panel(void) {
    dismiss();
    if (lv_dropdown_is_open(channel)) lv_dropdown_close(channel);
    mx_preset_view_close();
    header_unbind();
    if (play_root) lv_obj_delete(play_root);
    play_root=custom=NULL;
    mounted=NULL;
    common=(modula_header){0};
    master_target=-1;
    v.panel=NULL;
    gate_touch(false);
    pressed=0;
    unsent=waiting=false;
}
void mx_screen_unmount(void) { unmount_panel(); }
void mx_screen_finish(void) {
    unmount_panel();
    atomic_store(&ready,0);
    atomic_store(&finished,1);
}
static bool mount_panel(void) {
    if (v.mode!=MX_PLAY) return true;
    play_root=lv_obj_create(lv_screen_active());
    if (!play_root) return false;
    lv_obj_t *viewport=lv_obj_create(play_root);
    if (!viewport) return false;
    custom=lv_obj_create(viewport);
    if (!custom) return false;
    lv_obj_t *containers[]={play_root,viewport,custom};
    for (unsigned i=0;i<sizeof(containers)/sizeof(containers[0]);i++) {
        lv_obj_t *obj=containers[i];
        lv_obj_remove_style_all(obj);
        lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(obj,1024,600);
    }
    if (v.panel && !v.panel->create(&widget_api,custom,stop_play,gate_touch)) return false;
    lv_obj_set_size(custom,1024,600);
    mounted=v.panel;
    /* Older NOJU packages bind their own header through the existing table.
     * Leave those layouts intact. Host-managed panels keep screen coordinates,
     * with the top strip clipped by the viewport and owned by Modula. */
    if (!header_bound()) {
        lv_obj_set_pos(viewport,0,64);
        lv_obj_set_height(viewport,536);
        lv_obj_set_pos(custom,0,-64);
        const mx_item *item=&v.items[v.bank-1];
        modula_mark identity={.suffix="XX",.accent=item->accent};
        size_t length=strlen(item->name);
        if (length>=2) for (unsigned i=0;i<2;i++) {
            char c=item->name[length-2+i];
            if (c>='a' && c<='z') c-='a'-'A';
            if ((c>='A' && c<='Z') || (c>='0' && c<='9')) identity.suffix[i]=c;
        }
        if (!header_create_chrome(&common,play_root,&identity) ||
            !mx_preset_view_create(play_root,&common,&v,submit_preset)) return false;
        lv_obj_add_event_cb(common.master.slider,master_changed,LV_EVENT_VALUE_CHANGED,NULL);
        lv_obj_add_event_cb(common.restore_volume,master_changed,LV_EVENT_CLICKED,NULL);
    }
    lv_obj_t *hit=header_mark_button(play_root);
    if (!hit) return false;
    lv_obj_add_event_cb(hit,click,LV_EVENT_CLICKED,(void *)(uintptr_t)PICKER);
    return true;
}
static void arrange(void) {
    lv_obj_move_foreground(input);
    lv_obj_move_foreground(channel);
    lv_obj_move_foreground(gear);
    lv_obj_move_foreground(midi_button);
}

static void send_edits(void) {
    if (waiting || modal || atomic_load(&detach) || v.mode!=MX_PLAY) return;
    if (master_target>=0) {
        if ((unsigned)master_target!=v.master) submit(MX_MASTER,master_target,0);
        if (waiting || (unsigned)master_target==v.master) master_target=-1;
    }
    if (!mounted || waiting) return;
    if (!unsent) unsent=mounted->take(&outgoing);
    if (unsent && mx_submit_gesture(v.epoch,&outgoing)) {
        unsent=false;
        waiting=true;
    }
}

static void sync_view(lv_timer_t *timer) {
    (void)timer;
    if (atomic_load(&finished)) return;
    if (atomic_load(&detach)==1) {
        lv_indev_t *p=lv_indev_get_next(NULL);
        if (p) { lv_indev_reset(p,NULL); lv_indev_wait_release(p); }
        unmount_panel();
        gate_touch(true);
        show(busy,true);
        lv_obj_move_foreground(busy);
        atomic_store(&detach,2);
        return;
    }
    if (atomic_load(&detach)==2) return;
    unsigned epoch=v.epoch, prior=v.slot, completed=v.completed;
    bool changed=mx_snapshot(&v);
    if (atomic_load(&detach)==2) return;
    if (atomic_load(&detach)==3) {
        if (!changed) return;
        atomic_store(&detach,0);
        gate_touch(false);
    }
    /* MIDI traffic also publishes snapshots. Only a command completion
     * acknowledges a pending dialog action. */
    if (epoch!=v.epoch || completed!=v.completed) waiting=false;
    if (!changed) {
        send_edits();
        return;
    }
    if (epoch!=v.epoch) {
        learning=midi_open=editing_cc=false;
        midi_feedback=0;
        if (custom && mounted!=v.panel) unmount_panel();
        if (!custom && !mount_panel()) {
            unmount_panel();
            show(busy,true);
            return;
        }
        arrange();
        if (lv_dropdown_is_open(channel)) lv_dropdown_close(channel);
        dismiss();
        first=0;
        pressed=0;
        lv_indev_t *indev=lv_indev_get_next(NULL);
        if (indev) lv_indev_wait_release(indev);
    }
    if (v.mode==MX_PLAY && (epoch!=v.epoch || prior!=v.slot)) slot=v.slot;
    if (v.mode==MX_MAINTENANCE && epoch!=v.epoch && v.bank) target=v.bank;
    show(maintenance,v.mode==MX_MAINTENANCE);
    update();
    if (midi_feedback && !waiting && v.mode==MX_PLAY) {
        midi_dialog();
        if (!v.accepted && midi_feedback==MX_ASSIGN && v.conflict && v.conflict<=v.count)
            lv_label_set_text_fmt(midi_status,"CC in use by %s. Clear it first.",v.params[v.conflict-1].label);
        else if (!v.accepted) lv_label_set_text(midi_status,"MIDI operation failed. Saved session unchanged.");
        else if (midi_feedback==MX_MIDI_SAVE) lv_label_set_text(midi_status,"MIDI session saved.");
        midi_feedback=0;
    } else if (midi_open && !editing_cc) midi_values();
    show(busy,false);
    atomic_store(&ready,v.mode==MX_PLAY);
    if (epoch==v.epoch) send_edits();
}

bool mx_screen(lv_obj_t **midi,lv_obj_t **selector,void (*panic)(void)) {
    atomic_store(&finished,0);
    atomic_store(&detach,0);
    atomic_store(&ready,0);
    lv_obj_t *root=lv_screen_active();
    lv_obj_set_style_bg_color(root,lv_color_hex(BACKGROUND),0);
    lv_obj_set_style_text_font(root,&lv_font_montserrat_18,0);
    lv_obj_set_style_text_color(root,lv_color_hex(CREAM),0);
    if (!header_popup_init(root)) return false;
    panic_action=panic;
    if (!panic || !header_midi_controls(root,&input,&channel)) return false;
    *midi=input;
    *selector=channel;
    gear=button(root,725,561,55,LV_SYMBOL_SETTINGS,0);
    lv_obj_add_event_cb(gear,gesture,LV_EVENT_ALL,NULL);
    panic_button=header_panic_button(stop_play);
    if (!panic_button) return false;
    midi_button=button(root,648,561,72,"MIDI",MIDI);
    show(midi_button,false);
    busy=lv_obj_create(lv_layer_top());
    header_box_style(busy,BACKGROUND,BORDER);
    lv_obj_set_size(busy,1024,600);
    /* Cover the common widgets until the first complete owner snapshot.
     * The same opaque surface fences input and hides teardown on switches. */
    lv_obj_set_style_radius(busy,0,0);
    lv_obj_set_style_border_width(busy,0,0);
    surface=lv_obj_create(root);
    maintenance=lv_obj_create(root);
    lv_obj_t *pages[]={surface,maintenance};
    for (unsigned j=0;j<2;j++) {
        header_box_style(pages[j],BACKGROUND,BORDER);
        lv_obj_set_pos(pages[j],14,75);
        lv_obj_set_size(pages[j],996,470);
        lv_obj_set_style_pad_all(pages[j],0,0);
        show(pages[j],false);
    }
    for (unsigned j=0;j<6;j++) {
        int y=76+54*j;
        captions[j]=button(surface,18,y,206,"",MAP+j);
        sliders[j]=header_slider(surface,268,y+20,510);
        lv_obj_add_event_cb(sliders[j],click,LV_EVENT_VALUE_CHANGED,(void *)(uintptr_t)(CONTROL+j));
        values[j]=header_label(surface,"",825,y+8,&lv_font_montserrat_18,CREAM);
    }
    button(surface,20,408,110,"Prev",BACK);
    button(surface,140,408,110,"Next",FORWARD);
    title(surface,"Tap a parameter name to assign MIDI CC",293,418);
    lv_obj_set_pos(maintenance,62,35);
    lv_obj_set_size(maintenance,900,506);
    title(maintenance,"MAINTENANCE",32,25);
    caption(maintenance,"Audio off       /       Musical MIDI off       /       Wi-Fi off",533,30,MUTED_CREAM);
    rule(maintenance,32,68,834);
    caption(maintenance,"INSTRUMENT",32,94,AMBER);
    target_label=header_label(maintenance,"",230,89,&lv_font_montserrat_18,CREAM);
    action(maintenance,712,80,154,"Select bank",PICKER,false);
    caption(maintenance,"INSTALLATION",32,155,MUTED_CREAM);
    caption(maintenance,"Local package",230,155,CREAM);
    action(maintenance,546,142,150,"Stage package",MX_STAGE,false);
    remove_button=action(maintenance,712,142,154,"Remove",REMOVE,false);
    rule(maintenance,32,202,834);
    caption(maintenance,"MIDI",32,237,AMBER);
    learn_hint=caption(maintenance,"",230,237,CREAM);
    learn_button=action(maintenance,712,224,154,"MIDI Learn",LEARN,false);
    rule(maintenance,32,285,834);
    caption(maintenance,"SOUNDS",32,319,AMBER);
    transfer[0]=action(maintenance,230,306,142,"Import",IMPORT_BANK,false);
    transfer[1]=action(maintenance,388,306,150,"Export bank",MX_EXPORT,false);
    transfer[2]=action(maintenance,554,306,150,"Export sound",EXPORT_ONE,false);
    stage_info=caption(maintenance,"",230,357,MUTED_CREAM);
    rule(maintenance,32,395,834);
    caption(maintenance,"SYSTEM",32,423,MUTED_CREAM);
    caption(maintenance,header_identity(),32,450,CREAM);
    action(maintenance,656,427,210,"EXIT MAINTENANCE",MX_LEAVE,true);
    feedback=caption(root,"",68,556,AMBER);
    return lv_timer_create(sync_view,16,NULL)!=NULL;
}
