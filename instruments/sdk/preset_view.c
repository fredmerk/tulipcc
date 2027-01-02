/* SPDX-License-Identifier: MIT */
#include "preset_view.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* The GUI owner uses the same value snapshot as the rest of the product
 * screen. The submit callback sends a bounded copy to the control owner. */
static struct {
    modula_header *bar;
    const mx_view *view;
    bool (*submit)(unsigned, unsigned, const char *, bool);
    lv_obj_t *search, *save, *destination, *field, *hint, *next, *commit, *cancel;
    char options[PRESET_COUNT*(PRESET_NAME_MAX+6)+1];
    uint32_t revision, save_selection;
    unsigned match;
    bool waiting, overwrite;
} picker;

static const char *slot_name(unsigned slot) {
    const mx_preset_slot *entry=&picker.view->presets[slot];
    if (entry->status==PRESET_EMPTY) return "EMPTY";
    if (entry->status!=PRESET_OK) return "INVALID";
    if (*entry->name) return entry->name;
    return slot<PRESET_USER ? "Factory" : "User";
}

static void caption(lv_obj_t *button, const char *name) {
    lv_label_set_text(lv_obj_get_child(button,0),name);
}

static lv_obj_t *button(lv_obj_t *root,const char *label,int x,int y,int width,lv_event_cb_t action) {
    lv_obj_t *obj=header_field(root,label,x,width);
    lv_obj_set_y(obj,y);
    lv_obj_add_event_cb(obj,action,LV_EVENT_CLICKED,NULL);
    return obj;
}

static void select_preset(unsigned slot) {
    if (!picker.waiting && slot<PRESET_COUNT && picker.submit(MX_PROGRAM,slot,NULL,false))
        picker.waiting=true;
}

static bool matches(const char *name,const char *query) {
    for (;*name;name++) {
        unsigned i=0;
        while (name[i] && query[i] &&
               tolower((unsigned char)name[i])==tolower((unsigned char)query[i])) i++;
        if (!query[i]) return true;
    }
    return false;
}

static void lookup(lv_event_t *event) {
    const char *query=lv_textarea_get_text(picker.field);
    unsigned start=event && lv_event_get_target(event)==picker.next ?
        (picker.match+1)%PRESET_COUNT : 0;
    unsigned number=0, count=0;
    picker.match=PRESET_NONE;
    if (isdigit((unsigned char)*query)) {
        const char *p=query;
        while (isdigit((unsigned char)*p) && number<=PRESET_COUNT) number=number*10+*p++-'0';
        if (!*p && number && number<=PRESET_COUNT) {
            picker.match=number-1;
            count=1;
        }
    }
    if (!count && *query) {
        for (unsigned i=0;i<PRESET_COUNT;i++) {
            unsigned slot=(start+i)%PRESET_COUNT;
            if (picker.view->presets[slot].status==PRESET_OK && matches(slot_name(slot),query)) {
                if (!count) picker.match=slot;
                count++;
            }
        }
    }
    if (count) {
        lv_dropdown_set_selected(picker.bar->preset,picker.match);
        lv_label_set_text_fmt(picker.hint,"%03u  %s",picker.match+1,slot_name(picker.match));
    } else {
        lv_dropdown_set_selected(picker.bar->preset,picker.view->preset_cursor);
        lv_label_set_text_static(picker.hint,*query ? "No match" : "Type a number or part of a name");
    }
    lv_obj_set_state(picker.next,LV_STATE_DISABLED,count<2);
    lv_obj_set_state(picker.commit,LV_STATE_DISABLED,!count);
}

static void search_action(lv_event_t *event) {
    bool cancel=lv_event_get_target(event)==picker.cancel || lv_event_get_code(event)==LV_EVENT_CANCEL;
    if (!cancel && picker.match>=PRESET_COUNT) return;
    lv_dropdown_close(picker.bar->preset);
    if (cancel) lv_dropdown_set_selected(picker.bar->preset,picker.view->preset_cursor);
    else select_preset(picker.match);
}

static void revert(lv_event_t *event) {
    (void)event;
    lv_dropdown_close(picker.bar->preset);
    if (picker.submit(MX_RESET,0,NULL,false)) picker.waiting=true;
}

static void retire(lv_obj_t **popup) {
    if (!*popup) return;
    lv_obj_add_flag(*popup,LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(*popup);
    *popup=NULL;
}

static void search_panel(lv_event_t *event) {
    switch (lv_event_get_code(event)) {
    case LV_EVENT_LEAVE:
        lv_dropdown_set_selected(picker.bar->preset,picker.view->preset_cursor);
        return;
    case LV_EVENT_CANCEL:
        retire(&picker.search);
        return;
    default:
        break;
    }
    if (picker.search) return;
    lv_obj_t *panel=picker.search=lv_obj_create(lv_screen_active());
    header_box_style(panel,BACKGROUND,BORDER);
    lv_obj_set_pos(panel,458,54);
    lv_obj_set_size(panel,552,508);
    header_label(panel,"FIND PRESET",20,16,&lv_font_montserrat_24,AMBER);
    picker.field=lv_textarea_create(panel);
    lv_textarea_set_one_line(picker.field,true);
    lv_textarea_set_max_length(picker.field,PRESET_NAME_MAX);
    lv_textarea_set_placeholder_text(picker.field,"001-128 or name");
    lv_obj_set_pos(picker.field,18,60);
    lv_obj_set_size(picker.field,286,52);
    lv_obj_add_state(picker.field,LV_STATE_FOCUSED);
    picker.hint=header_label(panel,"",20,134,&lv_font_montserrat_18,CREAM);
    button(panel,"Revert to saved",224,14,184,revert);
    picker.next=button(panel,"Next",314,64,96,lookup);
    picker.commit=button(panel,"Select",420,64,112,search_action);
    picker.cancel=button(panel,"Cancel",420,14,112,search_action);
    lv_obj_set_height(picker.next,44);
    lv_obj_set_height(picker.commit,44);
    lv_obj_t *keyboard=header_keyboard(panel,picker.field);
    lv_obj_set_size(keyboard,546,328);
    lv_obj_align(keyboard,LV_ALIGN_BOTTOM_MID,0,-2);
    /* Keep LVGL from defocusing the list while touch enters a query. */
    lv_obj_remove_flag(panel,LV_OBJ_FLAG_CLICK_FOCUSABLE);
    for (unsigned i=0;i<lv_obj_get_child_count(panel);i++)
        lv_obj_remove_flag(lv_obj_get_child(panel,i),LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_event_cb(picker.field,lookup,LV_EVENT_VALUE_CHANGED,NULL);
    lv_obj_add_event_cb(picker.field,search_action,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(keyboard,search_action,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(keyboard,search_action,LV_EVENT_CANCEL,NULL);
    lookup(NULL);
}

static void close_save(void) {
    if (!picker.save) return;
    if (lv_dropdown_is_open(picker.destination)) lv_dropdown_close(picker.destination);
    retire(&picker.save);
}

static unsigned destination(void) {
    return PRESET_USER + lv_dropdown_get_selected(picker.destination);
}

static void change_destination(lv_event_t *event) {
    (void)event;
    unsigned slot=destination();
    picker.overwrite=false;
    caption(picker.commit,"Save");
    lv_label_set_text_fmt(picker.hint,"%03u   %s",slot+1,slot_name(slot));
}

static void save_action(lv_event_t *event) {
    if (lv_event_get_target(event)!=picker.commit && lv_event_get_code(event)!=LV_EVENT_READY) {
        close_save();
        return;
    }
    const char *name=picker.field ? lv_textarea_get_text(picker.field) : "";
    if (picker.field && !preset_name_valid(name)) {
        lv_label_set_text_static(picker.hint,"Check name (1-12 characters)");
        return;
    }
    unsigned slot=destination();
    if (!picker.overwrite && picker.view->presets[slot].status!=PRESET_EMPTY) {
        picker.overwrite=true;
        caption(picker.commit,"Overwrite?");
        return;
    }
    if (picker.submit(MX_PRESET_SAVE_AS,slot,name,picker.overwrite)) {
        picker.waiting=true;
        close_save();
    } else lv_label_set_text_static(picker.hint,"Busy. Try again.");
}

static void open_save(lv_event_t *event) {
    (void)event;
    if (picker.waiting || picker.save) return;
    lv_obj_t *shield=picker.save=lv_obj_create(lv_screen_active());
    picker.save_selection=picker.view->preset_selection;
    lv_obj_remove_style_all(shield);
    lv_obj_remove_flag(shield,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(shield,1024,600);
    lv_obj_add_event_cb(shield,save_action,LV_EVENT_CLICKED,NULL);
    lv_obj_t *dialog=lv_obj_create(shield);
    header_box_style(dialog,BACKGROUND,BORDER);
    lv_obj_set_pos(dialog,0,64);
    lv_obj_set_size(dialog,1024,536);
    header_label(dialog,"SAVE PRESET",52,36,&lv_font_montserrat_36,AMBER);
    header_label(dialog,"Destination",54,116,&lv_font_montserrat_18,MUTED_CREAM);
    picker.destination=lv_dropdown_create(dialog);
    char slots[(PRESET_COUNT-PRESET_USER)*4+1];
    for (unsigned i=0;i<PRESET_COUNT-PRESET_USER;i++)
        snprintf(slots+4*i,5,"%03u\n",PRESET_USER+i+1);
    slots[sizeof(slots)-2]=0;
    lv_dropdown_set_options(picker.destination,slots);
    unsigned slot=picker.view->slot;
    lv_dropdown_set_selected(picker.destination,slot>=PRESET_USER ? slot-PRESET_USER : 0);
    lv_obj_set_pos(picker.destination,52,150);
    lv_obj_set_size(picker.destination,154,54);
    header_dropdown_list(picker.destination);
    lv_obj_add_event_cb(picker.destination,change_destination,LV_EVENT_VALUE_CHANGED,NULL);
    picker.hint=header_label(dialog,"",54,222,&lv_font_montserrat_18,AMBER);
    picker.field=NULL;
    picker.cancel=button(dialog,"Cancel",734,32,106,save_action);
    picker.commit=button(dialog,"Save",864,32,142,save_action);
    lv_obj_set_height(picker.cancel,48);
    lv_obj_set_height(picker.commit,48);
    if (picker.view->preset_named) {
        header_label(dialog,"Name   /   12 characters",386,116,&lv_font_montserrat_18,MUTED_CREAM);
        picker.field=lv_textarea_create(dialog);
        lv_textarea_set_one_line(picker.field,true);
        lv_textarea_set_max_length(picker.field,PRESET_NAME_MAX);
        lv_textarea_set_placeholder_text(picker.field,"Enter name");
        lv_obj_set_pos(picker.field,384,150);
        lv_obj_set_size(picker.field,316,54);
        lv_obj_add_state(picker.field,LV_STATE_FOCUSED);
        lv_obj_add_event_cb(picker.field,change_destination,LV_EVENT_VALUE_CHANGED,NULL);
        lv_obj_t *keyboard=header_keyboard(dialog,picker.field);
        lv_obj_set_size(keyboard,986,252);
        lv_obj_align(keyboard,LV_ALIGN_BOTTOM_MID,0,-18);
        lv_obj_add_event_cb(keyboard,save_action,LV_EVENT_READY,NULL);
        lv_obj_add_event_cb(keyboard,save_action,LV_EVENT_CANCEL,NULL);
        lv_obj_add_event_cb(picker.field,save_action,LV_EVENT_READY,NULL);
    }
    change_destination(NULL);
}

static void navigate(lv_event_t *event) {
    lv_obj_t *target=lv_event_get_target(event);
    if (target==picker.bar->preset) select_preset(lv_dropdown_get_selected(target));
    else {
        unsigned step=target==picker.bar->plus ? 1 : PRESET_COUNT-1;
        select_preset((picker.view->preset_cursor+step)%PRESET_COUNT);
    }
}

bool mx_preset_view_create(lv_obj_t *root,modula_header *bar,const mx_view *view,
                           bool (*submit)(unsigned,unsigned,const char *,bool)) {
    memset(&picker,0,sizeof(picker));
    if (!header_preset_controls(bar,root)) return false;
    picker.bar=bar;
    picker.view=view;
    picker.submit=submit;
    lv_obj_add_event_cb(bar->preset,search_panel,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(bar->preset,search_panel,LV_EVENT_CANCEL,NULL);
    lv_obj_add_event_cb(bar->preset,search_panel,LV_EVENT_LEAVE,NULL);
    lv_obj_add_event_cb(bar->preset,navigate,LV_EVENT_VALUE_CHANGED,NULL);
    lv_obj_add_event_cb(bar->minus,navigate,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(bar->plus,navigate,LV_EVENT_CLICKED,NULL);
    lv_obj_add_event_cb(bar->save,open_save,LV_EVENT_CLICKED,NULL);
    lv_dropdown_set_text(bar->preset,"");
    return true;
}

void mx_preset_view_sync(bool waiting) {
    if (!picker.bar) return;
    const mx_view *view=picker.view;
    picker.waiting=waiting;
    if (picker.save && picker.save_selection!=view->preset_selection) close_save();
    if (picker.revision!=view->preset_revision) {
        picker.revision=view->preset_revision;
        unsigned used=0;
        for (unsigned i=0;i<PRESET_COUNT;i++)
            used+=snprintf(picker.options+used,sizeof(picker.options)-used,
                           "%s%03u  %s",i ? "\n" : "",i+1,slot_name(i));
        lv_dropdown_set_options_static(picker.bar->preset,picker.options);
        if (picker.save) change_destination(NULL);
    }
    unsigned cursor=view->preset_cursor;
    if (!picker.search) lv_dropdown_set_selected(picker.bar->preset,cursor);
    char title[24];
    snprintf(title,sizeof(title),"%03u  %s%s",cursor+1,slot_name(cursor),view->preset_edited ? "*" : "");
    if (strcmp(lv_label_get_text(picker.bar->bold[0]),title)) {
        for (unsigned i=0;i<2;i++) {
            lv_obj_t *label=picker.bar->bold[i];
            lv_obj_set_style_text_font(label,
                lv_text_get_width(title,strlen(title),&lv_font_montserrat_18,0)>230 ?
                &lv_font_montserrat_12 : &lv_font_montserrat_18,0);
            lv_label_set_text(label,title);
            lv_obj_align(label,LV_ALIGN_CENTER,i,0);
        }
    }
    lv_obj_set_state(picker.bar->preset,LV_STATE_DISABLED,waiting);
    lv_obj_set_state(picker.bar->minus,LV_STATE_DISABLED,waiting);
    lv_obj_set_state(picker.bar->plus,LV_STATE_DISABLED,waiting);
    lv_obj_set_state(picker.bar->save,LV_STATE_DISABLED,waiting ||
                     !(view->preset_edited || (view->preset_named && view->slot>=PRESET_USER)));
}

void mx_preset_view_close(void) {
    if (!picker.bar) return;
    close_save();
    if (lv_dropdown_is_open(picker.bar->preset)) lv_dropdown_close(picker.bar->preset);
    retire(&picker.search);
    picker.bar=NULL;
}

bool mx_preset_view_key(const char *text,int key) {
    if (!picker.bar || (!picker.search && !picker.save)) return false;
    if (text && picker.field) lv_textarea_add_text(picker.field,text);
    else if (key==LV_KEY_BACKSPACE && picker.field) lv_textarea_delete_char(picker.field);
    else if (key==LV_KEY_ESC) lv_obj_send_event(picker.cancel,LV_EVENT_CLICKED,NULL);
    else if (key==LV_KEY_ENTER && !lv_obj_has_state(picker.commit,LV_STATE_DISABLED))
        lv_obj_send_event(picker.commit,LV_EVENT_CLICKED,NULL);
    return true;
}
