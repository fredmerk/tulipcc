/* SPDX-License-Identifier: MIT */
#include "product.h"
#include "modula_ui/header.h"
#include <stdio.h>
#include "widgets.h"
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
static lv_obj_t *custom, *midi_button, *master, *busy;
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
    return mounted && !atomic_load(&detach) && mounted->key(text,key);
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
static lv_obj_t *surface, *modal, *mark, *feedback, *program, *input, *channel, *panic_button, *gear;
static lv_obj_t *sliders[6], *values[6], *captions[6];
static unsigned first, slot, target=1, assigned, cc, held, midi_feedback;
static uint32_t pressed;
static void (*panic_action)(void);
static bool waiting, editing, learning;
static lv_obj_t *learn_button, *target_label, *learn_status;
static unsigned displayed_recording;
enum { PICKER=100, GEAR, CONTINUE, CANCEL, PREV, NEXT, BACK, FORWARD, RECALL, SAVE,
       PANIC, BANK, CONTROL=200, MAP=300, LESS=400, MORE, CONFIRM, REMOVE, TRUST, EXPORT_ONE, IMPORT_BANK, MIDI, MIDI_BACK, MIDI_NEXT, LEARN, LEARN_BACK, LEARN_NEXT, ARM=500, CLEAR=600 };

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
static lv_obj_t *dialog(const char *name) {
    dismiss();
    modal=lv_obj_create(lv_layer_top());
    lv_obj_set_size(modal,1024,600);
    lv_obj_set_style_bg_opa(modal,LV_OPA_70,0);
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
    button(box,748,10,140,"CANCEL",CANCEL);
    return box;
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
static void midi_dialog(void) {
    char text[150];
    const mx_item *item=&v.items[v.bank-1];
    snprintf(text,sizeof(text),"MIDI    %s v%u    /    Sound %03u    %s",item->name,item->version,
             v.slot+1,v.dirty?"Edited":"");
    lv_obj_t *box=dialog(text);
    snprintf(text,sizeof(text),"Input    %.30s    /    Channel %u (0 = Omni)",v.device,v.channel);
    title(box,text,22,55);
    if (v.saved) {
        snprintf(text,sizeof(text),"Saved    %.30s    /    Channel %u (0 = Omni)    /    Sound %03u",
                 v.saved_device,v.saved_channel,v.saved_slot+1);
        title(box,text,22,82);
    } else title(box,"No saved MIDI session",22,82);
    title(box,"Control",22,131);
    title(box,"Live value / CC",305,131);
    title(box,"Saved value / CC",606,131);
    for (unsigned i=first;i<first+6 && i<v.count;i++) {
        int y=172+(i-first)*40;
        const __typeof__(v.params[0]) *p=&v.params[i];
        button(box,22,y-7,232,p->label,MAP+i-first);
        snprintf(text,sizeof(text),"%d    /    %d",p->value,p->cc);
        title(box,text,305,y);
        if (v.saved) {
            snprintf(text,sizeof(text),"%d    /    %d",p->saved,p->saved_cc);
            title(box,text,606,y);
        }
    }
    button(box,22,435,110,"Prev",MIDI_BACK);
    button(box,148,435,110,"Next",MIDI_NEXT);
    title(box,"CC -1 = unassigned",298,447);
    button(box,693,435,180,"Save MIDI",MX_MIDI_SAVE);
}
static void learn_dialog(void) {
    char line[110];
    snprintf(line,sizeof(line),"MIDI Learn    %s    /    %.22s    /    Ch %u (0 = Omni)",
        v.items[v.bank-1].name,v.device,v.channel);
    bool candidate_only=v.recording && displayed_recording==v.recording && modal;
    lv_obj_t *box=candidate_only?NULL:dialog(line);
    if (v.recording) {
        if (v.candidate) snprintf(line,sizeof(line),"Last CC %u   /   channel %u. Tap RECORDING to save.",v.candidate,v.heard_channel);
        else strcpy(line,"Move one control. Tap RECORDING again to finish.");
    } else if (v.conflict && v.conflict<=v.count) {
        snprintf(line,sizeof(line),"CC already assigned to %s. Clear it first.",v.params[v.conflict-1].label);
    } else strcpy(line,v.result<0?"Capture or write failed. Mapping unchanged.":
        v.learn_result==1?"Mapping unchanged. No write.":
        v.learn_result==2?"Mapping saved. Use Save MIDI in PLAY to keep the input and channel.":"RECORD saves only this assignment. CANCEL leaves Learn.");
    if (!candidate_only) learn_status=header_label(box,"",20,74,&lv_font_montserrat_18,AMBER);
    lv_label_set_text(learn_status,line);
    if (candidate_only) return;
    displayed_recording=v.recording;
    for (unsigned i=first;i<first+6 && i<v.count;i++) {
        int y=119+51*(i-first);
        title(box,v.params[i].label,24,y+6);
        if (v.params[i].cc<0) strcpy(line,"Unassigned");
        else snprintf(line,sizeof(line),"CC %d",v.params[i].cc);
        title(box,line,257,y+6);
        if (!v.recording || v.recording==i+1)
            button(box,459,y,204,v.recording?"RECORDING":"RECORD",ARM+i);
        if (!v.recording && v.params[i].cc>=0) button(box,698,y,154,"Clear",CLEAR+i);
    }
    if (!v.recording) {
        button(box,22,440,110,"Prev",LEARN_BACK);
        button(box,148,440,110,"Next",LEARN_NEXT);
    }
}
static void update(void) {
    editing=true;
    bool music=v.mode==MX_PLAY;
    bool original=music && mounted;
    show(surface,music && !original);
    show(master,music && !original);
    show(midi_button,original);
    show(feedback,!original);
    show(mark,(!original && music) || v.mode==MX_MAINTENANCE);
    show(input,music);
    show(channel,music);
    show(panic_button,music);
    show(gear,music);
    if (music && original) {
        mounted->sync(&v.readout);
    } else if (music) {
        lv_slider_set_value(master,v.master,LV_ANIM_OFF);
        lv_label_set_text_fmt(lv_obj_get_child(mark,0),"%02u  %s",v.bank,v.items[v.bank-1].name);
        lv_label_set_text_fmt(program,"Sound %03u    /    Slot %03u",v.slot+1,slot+1);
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
        show(learn_button,v.learnable && v.bank==target);
        if (learning && v.learnable) learn_dialog();
        lv_label_set_text(lv_obj_get_child(mark,0),"MAINTENANCE");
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
        midi_feedback=0;
        lv_label_set_text(feedback,"Busy - retry");
        return;
    }
    waiting=true;
    lv_label_set_text(feedback,"Working...");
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
    if (cmd==PANIC && v.mode==MX_PLAY && !atomic_load(&detach)) { panic_action(); return; }
    if (editing || waiting || atomic_load(&detach)) return;
    if (cmd==MX_MASTER) {
        submit(MX_MASTER,lv_slider_get_value(master),0);
        return;
    }
    if (cmd==CANCEL) {
        dismiss();
        if (learning) { learning=false; submit(MX_DISARM,0,0); }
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
        assigned=first+cmd-MAP;
        cc=v.params[assigned].cc<0?0:v.params[assigned].cc;
    } else if (cmd==LESS || cmd==MORE) {
        do cc=(cc+(cmd==LESS?119:1))%120; while (cc==32 || cc==64 || cc==6 || cc==38 || (cc>=96 && cc<=101));
    } else {
        switch (cmd) {
        case LEARN: learning=true; first=0; learn_dialog(); return;
        case LEARN_BACK: first=first>=6?first-6:0; learn_dialog(); return;
        case LEARN_NEXT: if (first+6<v.count) first+=6; learn_dialog(); return;
        case MIDI_BACK: first=first>=6?first-6:0; update(); midi_dialog(); return;
        case MIDI_NEXT: if (first+6<v.count) first+=6; update(); midi_dialog(); return;
        case MIDI: midi_dialog(); return;
        case PICKER: picker(); return;
        case CONTINUE: dismiss(); submit(MX_MAINTAIN,held,0); return;
        case PANIC: panic_action(); return;
        case PREV: slot=(slot+127)%128; break;
        case NEXT: slot=(slot+1)%128; break;
        case BACK: first=first>=6?first-6:0; break;
        case FORWARD: if (first+6<v.count) first+=6; break;
        case RECALL: submit(MX_PROGRAM,slot,0); return;
        case SAVE:
            if (slot<64) {lv_label_set_text(feedback,"Choose 065-128");return;}
            button(dialog("Overwrite selected sound?"),40,240,260,"SAVE",MX_SAVE); return;
        case EXPORT_ONE: submit(MX_EXPORT,target,slot); return;
        case MX_EXPORT: submit(MX_EXPORT,target,128); return;
        case IMPORT_BANK:
            button(dialog("Merge user sounds? Matching slots will be overwritten."),40,240,260,"IMPORT",MX_IMPORT);
            return;
        case REMOVE: button(dialog("Remove selected instrument?"),40,240,260,"REMOVE",MX_REMOVE); return;
        case TRUST: dismiss(); submit(MX_INSTALL,target,0); return;
        case CONFIRM: dismiss(); midi_feedback=MX_ASSIGN; submit(MX_ASSIGN,assigned+1,cc); return;
        case MX_MIDI_SAVE: dismiss(); midi_feedback=cmd; submit(cmd,0,0); return;
        case MX_SAVE: dismiss(); submit(cmd,slot,0); return;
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
static void unmount_panel(void) {
    dismiss();
    if (lv_dropdown_is_open(channel)) lv_dropdown_close(channel);
    header_unbind();
    if (custom) lv_obj_delete(custom);
    custom=NULL;
    mounted=NULL;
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
    if (!v.panel) return true;
    custom=lv_obj_create(lv_screen_active());
    if (!custom) return false;
    lv_obj_set_size(custom,1024,600);
    lv_obj_set_pos(custom,0,0);
    if (!v.panel->create(&widget_api,custom,panic_action,gate_touch)) return false;
    lv_obj_set_size(custom,1024,600);
    mounted=v.panel;
    lv_obj_t *hit=lv_obj_create(custom);
    lv_obj_remove_style_all(hit);
    lv_obj_set_pos(hit,9,8);
    lv_obj_set_size(hit,106,47);
    lv_obj_add_event_cb(hit,click,LV_EVENT_CLICKED,(void *)(uintptr_t)PICKER);
    return true;
}
static void arrange(void) {
    bool original=mounted!=NULL;
    lv_obj_set_pos(input,original?511:396,original?17:14);
    lv_obj_set_size(input,original?140:165,38);
    lv_obj_set_pos(channel,original?695:574,original?17:14);
    lv_obj_set_size(channel,original?58:95,38);
    lv_dropdown_set_symbol(channel,original?NULL:LV_SYMBOL_DOWN);
    lv_obj_set_pos(gear,original?725:690,original?561:14);
    lv_obj_set_width(gear,original?55:170);
    lv_label_set_text(lv_obj_get_child(gear,0),original?LV_SYMBOL_SETTINGS:LV_SYMBOL_SETTINGS "  Hold 2s");
    lv_obj_move_foreground(input);
    lv_obj_move_foreground(channel);
    lv_obj_move_foreground(gear);
    lv_obj_move_foreground(midi_button);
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
    unsigned epoch=v.epoch, prior=v.slot;
    bool changed=mx_snapshot(&v);
    if (atomic_load(&detach)==2) return;
    if (atomic_load(&detach)==3) {
        if (!changed) return;
        atomic_store(&detach,0);
        show(busy,false);
        gate_touch(false);
    }
    if (mounted && !waiting && !modal && epoch==v.epoch && !atomic_load(&detach)) {
        if (!unsent) unsent=mounted->take(&outgoing);
        if (unsent && mx_submit_gesture(v.epoch,&outgoing)) {
            unsent=false;
            waiting=true;
        }
    }
    if (!changed) return;
    waiting=false;
    if (epoch!=v.epoch) {
        learning=false;
        midi_feedback=0;
        if (mounted && mounted!=v.panel) unmount_panel();
        if (!mounted && !mount_panel()) {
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
    if (midi_feedback && v.mode==MX_PLAY && !waiting) {
        if (v.result<0 && midi_feedback==MX_ASSIGN && v.conflict && v.conflict<=v.count) {
            char warning[96];
            snprintf(warning,sizeof(warning),"CC already assigned to %s",v.params[v.conflict-1].label);
            dialog(warning);
        } else if (v.result<0) dialog("MIDI operation failed");
        else if (midi_feedback==MX_MIDI_SAVE) dialog("MIDI session saved");
        else midi_dialog();
        midi_feedback=0;
    }
    atomic_store(&ready,v.mode==MX_PLAY);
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
    mark=button(root,18,14,235,"MODULA",PICKER);
    *midi=input=button(root,396,14,165,"Input",0);
    *selector=channel=lv_dropdown_create(root);
    lv_obj_set_pos(channel,574,14);
    lv_obj_set_size(channel,95,44);
    header_box_style(channel,PANEL,BORDER);
    lv_obj_set_style_pad_ver(channel,6,0);
    lv_obj_set_style_text_align(channel,LV_TEXT_ALIGN_CENTER,0);
    header_dropdown_list(channel);
    gear=button(root,690,14,170,LV_SYMBOL_SETTINGS "  Hold 2s",0);
    lv_obj_add_event_cb(gear,gesture,LV_EVENT_ALL,NULL);
    panic_button=button(lv_layer_top(),PANIC_X,PANIC_Y,PANIC_WIDTH,"PANIC",0);
    header_box_style(panic_button,0xc00000,0xff8060);
    lv_obj_set_pos(panic_button,PANIC_X,PANIC_Y);
    lv_obj_set_size(panic_button,PANIC_WIDTH,PANIC_HEIGHT);
    lv_obj_set_style_text_font(panic_button,&lv_font_montserrat_18,0);
    lv_obj_set_style_text_color(panic_button,lv_color_white(),0);
    lv_obj_set_style_bg_color(panic_button,lv_color_hex(0x800000),LV_STATE_PRESSED);
    lv_obj_add_event_cb(panic_button,click,LV_EVENT_PRESSED,(void *)(uintptr_t)PANIC);
    midi_button=button(root,648,561,72,"MIDI",MIDI);
    show(midi_button,false);
    master=header_slider(root,275,33,90);
    lv_slider_set_range(master,0,100);
    lv_obj_add_event_cb(master,click,LV_EVENT_VALUE_CHANGED,(void *)(uintptr_t)MX_MASTER);
    busy=lv_obj_create(lv_layer_top());
    header_box_style(busy,BACKGROUND,BORDER);
    lv_obj_set_size(busy,1024,600);
    title(busy,"Switching...",421,276);
    show(busy,false);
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
    program=header_label(surface,"",20,22,&lv_font_montserrat_18,AMBER);
    button(surface,320,12,62,"-",PREV);
    button(surface,390,12,62,"+",NEXT);
    button(surface,465,12,115,"Recall",RECALL);
    button(surface,590,12,105,"Save",SAVE);
    button(surface,705,12,105,"Reset",MX_RESET);
    button(surface,820,12,150,"Save MIDI",MX_MIDI_SAVE);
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
    button(surface,800,408,145,"MIDI",MIDI);
    title(maintenance,header_identity(),40,12);
    title(maintenance,"OFFLINE    /    Audio and musical MIDI stopped    /    Wi-Fi off",40,45);
    title(maintenance,"Choose a bank, stage a trusted package, then verify its fingerprint.",40,102);
    target_label=header_label(maintenance,"",40,135,&lv_font_montserrat_18,AMBER);
    button(maintenance,40,170,210,"Select bank",PICKER);
    button(maintenance,270,170,210,"Stage package",MX_STAGE);
    button(maintenance,500,170,210,"Remove",REMOVE);
    button(maintenance,40,250,210,"Export bank",MX_EXPORT);
    button(maintenance,270,250,210,"Export sound",EXPORT_ONE);
    button(maintenance,500,250,210,"Import",IMPORT_BANK);
    title(maintenance,"Export sound uses the slot selected in PLAY. Only slots 065-128 are writable.",40,312);
    button(maintenance,40,370,320,"EXIT MAINTENANCE",MX_LEAVE);
    learn_button=button(maintenance,400,370,270,"MIDI Learn",LEARN);
    feedback=header_label(root,"Starting...",24,564,&lv_font_montserrat_18,AMBER);
    return lv_timer_create(sync_view,16,NULL)!=NULL;
}
