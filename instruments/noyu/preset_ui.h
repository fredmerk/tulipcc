/* SPDX-License-Identifier: MIT */
/* Preset interaction follows the NOJU panel. All objects are owned by
 * the NO-YU root and all writes go through the host preset worker. */
enum { NOYU_RECALL = 1, NOYU_SAVE, NOYU_REVERT };
typedef struct {
    char name[PRESET_NAME+1];
    uint8_t status;
} noyu_entry;

static struct {
    lv_obj_t *shield, *dialog, *field, *slots, *hint, *commit, *next, *cancel;
    lv_obj_t *selector, *title_label, *search, *search_shield, *minus, *plus, *save;
    noyu_entry users[PRESET_COUNT-PRESET_USER];
    char options[PRESET_COUNT*(PRESET_NAME+6)+1];
    char title[PRESET_NAME+8];
    unsigned index, match;
    bool overwrite, saving, edited, waiting;
} presets;

static const char *slot_name(unsigned slot) {
    if (slot < PRESET_USER) {
        if (slot < sizeof(factory_names) / sizeof(factory_names[0])) return factory_names[slot];
        return NULL;
    }
    return presets.users[slot-PRESET_USER].status == PRESET_OK ?
        presets.users[slot-PRESET_USER].name : NULL;
}

static const char *slot_status(unsigned slot) {
    const char *name = slot_name(slot);
    if (name) return name;
    if (slot < PRESET_USER || presets.users[slot-PRESET_USER].status == PRESET_EMPTY)
        return "EMPTY";
    return "INVALID";
}

static void caption(lv_obj_t *button, const char *text) {
    lv_label_set_text(lv_obj_get_child(button,0), text);
}

static lv_obj_t *preset_button(lv_obj_t *root, const char *label, int x, int y,
                                 int width, lv_event_cb_t callback, unsigned command) {
    lv_obj_t *button = header_field(root,label,x,width);
    lv_obj_set_y(button,y);
    lv_obj_add_event_cb(button,callback,LV_EVENT_CLICKED,(void *)(uintptr_t)command);
    return button;
}

static void close_preset_dialog(void) {
    if (!presets.shield) return;
    if (lv_dropdown_is_open(presets.slots)) lv_dropdown_close(presets.slots);
    lv_obj_add_flag(presets.shield,LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(presets.shield);
    presets.shield = presets.dialog = NULL;
}

static void queue_preset(unsigned op, unsigned index) {
    if (lv_dropdown_is_open(presets.selector)) lv_dropdown_close(presets.selector);
    pending.operation = op;
    pending.slot = index;
    presets.waiting = true;
    lv_obj_add_state(presets.selector, LV_STATE_DISABLED);
    lv_obj_add_state(presets.minus, LV_STATE_DISABLED);
    lv_obj_add_state(presets.plus, LV_STATE_DISABLED);
    close_preset_dialog();
    lv_label_set_text_fmt(status_label,"%s",op == NOYU_SAVE ? "Saving..." : "Loading...");
}

static unsigned fold(unsigned c) {
    return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c;
}

static bool contains_name(const char *name, const char *query) {
    for (; *name; name++) {
        unsigned i = 0;
        while (name[i] && query[i] && fold(name[i]) == fold(query[i])) i++;
        if (!query[i]) return true;
    }
    return false;
}

static void find_name(lv_event_t *event) {
    const char *query = lv_textarea_get_text(presets.field);
    unsigned start = event && lv_event_get_target(event) == presets.next ?
        (presets.match+1) % PRESET_COUNT : 0;
    unsigned number = 0, count = 0;
    presets.match = PRESET_NONE;
    if (*query >= '0' && *query <= '9') {
        const char *p = query;
        while (*p >= '0' && *p <= '9' && number <= PRESET_COUNT) number = number*10 + *p++ - '0';
        if (!*p && number && number <= PRESET_COUNT) {
            count = 1;
            presets.match = number-1;
        }
    }
    if (!count && *query) {
        for (unsigned i = 0; i < PRESET_COUNT; i++) {
            unsigned slot = (start+i) % PRESET_COUNT;
            const char *name = slot_name(slot);
            if (name && contains_name(name,query)) {
                if (!count) presets.match = slot;
                count++;
            }
        }
    }
    if (count) {
        lv_dropdown_set_selected(presets.selector,presets.match);
        lv_label_set_text_fmt(presets.hint,"%03u  %s",presets.match+1,slot_status(presets.match));
    } else {
        lv_dropdown_set_selected(presets.selector,presets.index);
        lv_label_set_text_static(presets.hint,*query ? "No match" : "Type a number or part of a name");
    }
    lv_obj_set_state(presets.next,LV_STATE_DISABLED,count<2);
    lv_obj_set_state(presets.commit,LV_STATE_DISABLED,!count);
}

static void finish_search(lv_event_t *event) {
    if (!presets.search || presets.waiting) return;
    lv_obj_t *target = lv_event_get_target(event);
    if (target == presets.cancel || target == presets.search_shield ||
        lv_event_get_code(event) == LV_EVENT_CANCEL) {
        lv_indev_t *input = lv_event_get_indev(event);
        if (target == presets.search_shield && input) lv_indev_wait_release(input);
        lv_dropdown_set_selected(presets.selector,presets.index);
        lv_dropdown_close(presets.selector);
    } else if (presets.match < PRESET_COUNT) {
        queue_preset(NOYU_RECALL,presets.match);
    }
}

static void revert_search(lv_event_t *event) {
    (void)event;
    if (presets.search && !presets.waiting) queue_preset(NOYU_REVERT,presets.index);
}

static void open_search(void) {
    if (presets.search) return;
    lv_dropdown_set_selected(presets.selector,presets.index);
    /* LVGL places the scrolling list on the screen above this module-owned
     * shield. The search and its callbacks stay with the module root. */
    lv_obj_t *shield = presets.search_shield = lv_obj_create(panel_root);
    lv_obj_remove_style_all(shield);
    lv_obj_remove_flag(shield,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_set_size(shield,1024,600);
    lv_obj_add_event_cb(shield,finish_search,LV_EVENT_PRESSED,NULL);
    lv_obj_t *panel = presets.search = lv_obj_create(shield);
    header_box_style(panel,BACKGROUND,BORDER);
    lv_obj_set_pos(panel,458,54);
    lv_obj_set_size(panel,552,508);
    header_label(panel,"FIND PRESET",20,16,&lv_font_montserrat_24,AMBER);
    presets.field = lv_textarea_create(panel);
    lv_textarea_set_one_line(presets.field,true);
    lv_textarea_set_max_length(presets.field,PRESET_NAME);
    lv_textarea_set_placeholder_text(presets.field,"001-128 or name");
    lv_obj_set_pos(presets.field,18,60);
    lv_obj_set_size(presets.field,286,52);
    lv_obj_add_state(presets.field,LV_STATE_FOCUSED);
    presets.hint = header_label(panel,"",20,134,&lv_font_montserrat_18,CREAM);
    preset_button(panel,"Revert to saved",224,14,184,revert_search,0);
    presets.next = preset_button(panel,"Next",314,64,96,find_name,0);
    presets.commit = preset_button(panel,"Select",420,64,112,finish_search,0);
    presets.cancel = preset_button(panel,"Cancel",420,14,112,finish_search,0);
    lv_obj_set_height(presets.next,44);
    lv_obj_set_height(presets.commit,44);
    lv_obj_t *kb = lv_keyboard_create(panel);
    lv_keyboard_set_textarea(kb,presets.field);
    lv_obj_set_style_text_font(kb,&lv_font_montserrat_18,LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb,lv_color_hex(PANEL),0);
    lv_obj_set_style_bg_color(kb,lv_color_hex(BACKGROUND),LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb,lv_color_hex(CREAM),LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb,lv_color_hex(BORDER),LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_size(kb,546,328);
    lv_obj_align(kb,LV_ALIGN_BOTTOM_MID,0,-2);
    lv_obj_remove_flag(panel,LV_OBJ_FLAG_CLICK_FOCUSABLE);
    for (unsigned i = 0; i < lv_obj_get_child_count(panel); i++)
        lv_obj_remove_flag(lv_obj_get_child(panel,i),LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_event_cb(presets.field,find_name,LV_EVENT_VALUE_CHANGED,NULL);
    lv_obj_add_event_cb(presets.field,finish_search,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(kb,finish_search,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(kb,finish_search,LV_EVENT_CANCEL,NULL);
    find_name(NULL);
}

static void preset_list_event(lv_event_t *event) {
    switch (lv_event_get_code(event)) {
    case LV_EVENT_READY:
        open_search();
        break;
    case LV_EVENT_CANCEL:
        if (presets.search) {
            lv_obj_add_flag(presets.search_shield,LV_OBJ_FLAG_HIDDEN);
            lv_obj_delete_async(presets.search_shield);
            presets.search = presets.search_shield = NULL;
        }
        break;
    case LV_EVENT_LEAVE:
        lv_dropdown_set_selected(presets.selector,presets.index);
        break;
    case LV_EVENT_VALUE_CHANGED:
        if (!presets.waiting && !presets.shield) {
            unsigned slot = lv_dropdown_get_selected(presets.selector);
            if (slot < PRESET_COUNT) queue_preset(NOYU_RECALL,slot);
        }
        break;
    default:
        break;
    }
}

static void create_preset_selector(lv_obj_t *root, const lv_font_t *font) {
    lv_obj_t *selector = presets.selector = lv_dropdown_create(root);
    header_box_style(selector,AMBER,BORDER);
    lv_obj_set_pos(selector,166,12);
    lv_obj_set_size(selector,236,40);
    ((lv_dropdown_t *)selector)->symbol = NULL;
    lv_dropdown_set_options_static(selector,"001  Dream");
    lv_dropdown_set_text(selector,"");
    presets.title_label = header_label(selector,"001  Dream",0,0,font,BACKGROUND);
    lv_obj_center(presets.title_label);
    lv_obj_t *list = ((lv_dropdown_t *)selector)->list;
    header_box_style(list,PANEL,BORDER);
    lv_obj_add_flag(list,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_hor(list,18,0);
    lv_obj_set_style_pad_ver(list,12,0);
    lv_obj_set_style_text_color(list,lv_color_hex(CREAM),0);
    lv_obj_set_style_text_font(list,&lv_font_montserrat_24,0);
    lv_obj_set_style_bg_color(list,lv_color_hex(AMBER),LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(list,LV_OPA_COVER,LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list,lv_color_hex(BACKGROUND),LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_add_event_cb(selector,preset_list_event,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(selector,preset_list_event,LV_EVENT_CANCEL,NULL);
    lv_obj_add_event_cb(selector,preset_list_event,LV_EVENT_LEAVE,NULL);
    lv_obj_add_event_cb(selector,preset_list_event,LV_EVENT_VALUE_CHANGED,NULL);
}

static void update_destination(lv_event_t *event) {
    (void)event;
    if (!presets.shield) return;
    unsigned slot = PRESET_USER + lv_dropdown_get_selected(presets.slots);
    presets.overwrite = false;
    caption(presets.commit,"Save");
    if (slot < PRESET_COUNT)
        lv_label_set_text_fmt(presets.hint,"%03u  %s",slot+1,slot_status(slot));
}

static void preset_dialog_action(lv_event_t *event) {
    if (!presets.shield || presets.waiting) return;
    lv_obj_t *target = lv_event_get_target(event);
    lv_event_code_t code = lv_event_get_code(event);
    if (target == presets.cancel || target == presets.shield || code == LV_EVENT_CANCEL) {
        close_preset_dialog();
        return;
    }
    if (lv_obj_has_state(presets.commit,LV_STATE_DISABLED)) return;
    unsigned slot = lv_dropdown_get_selected(presets.slots);
    const char *name = lv_textarea_get_text(presets.field);
    if (!named(name) || slot >= PRESET_COUNT-PRESET_USER) {
        lv_label_set_text_static(presets.hint,"Check name (1-12 characters)");
        return;
    }
    if (!presets.overwrite && presets.users[slot].status != PRESET_EMPTY) {
        presets.overwrite = true;
        caption(presets.commit,"Overwrite?");
        return;
    }
    pending.overwrite = presets.overwrite;
    strcpy(pending.name,name);
    queue_preset(NOYU_SAVE,slot+PRESET_USER);
}

static void open_save_dialog(void) {
    presets.overwrite = false;
    lv_obj_t *shield = presets.shield = lv_obj_create(panel_root);
    lv_obj_remove_style_all(shield);
    lv_obj_remove_flag(shield,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(shield,1024,600);
    lv_obj_add_event_cb(shield,preset_dialog_action,LV_EVENT_CLICKED,NULL);
    lv_obj_t *box = presets.dialog = lv_obj_create(shield);
    header_box_style(box,BACKGROUND,BORDER);
    lv_obj_set_pos(box,35,66);
    lv_obj_set_size(box,954,478);
    header_label(box,"SAVE PRESET",28,18,&lv_font_montserrat_24,AMBER);
    presets.slots = lv_dropdown_create(box);
    header_box_style(presets.slots,PANEL,BORDER);
    lv_obj_set_pos(presets.slots,30,78);
    lv_obj_set_size(presets.slots,300,48);
    header_dropdown_list(presets.slots);
    presets.field = lv_textarea_create(box);
    lv_textarea_set_one_line(presets.field,true);
    lv_textarea_set_max_length(presets.field,PRESET_NAME);
    lv_textarea_set_placeholder_text(presets.field,"Enter name");
    lv_textarea_set_accepted_chars(presets.field,
        " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!\"#$%&'()+,-./:;<=>?@[\\]^_" "\x60" "{|}~");
    lv_obj_set_pos(presets.field,348,78);
    lv_obj_set_size(presets.field,350,48);
    lv_obj_add_state(presets.field,LV_STATE_FOCUSED);
    presets.hint = header_label(box,"",33,149,&lv_font_montserrat_18,AMBER);
    presets.cancel = preset_button(box,"Cancel",705,16,95,preset_dialog_action,0);
    presets.commit = preset_button(box,"Save",811,16,121,preset_dialog_action,0);
    lv_obj_t *kb = lv_keyboard_create(box);
    lv_keyboard_set_textarea(kb,presets.field);
    lv_obj_set_size(kb,916,280);
    lv_obj_align(kb,LV_ALIGN_BOTTOM_MID,0,-12);
    lv_obj_add_event_cb(kb,preset_dialog_action,LV_EVENT_READY,NULL);
    lv_obj_add_event_cb(kb,preset_dialog_action,LV_EVENT_CANCEL,NULL);
    char slots[(PRESET_COUNT-PRESET_USER)*4];
    for (unsigned i = 0; i < PRESET_COUNT-PRESET_USER; i++) {
        unsigned n = PRESET_USER + i + 1;
        slots[4*i] = '0' + n/100;
        slots[4*i+1] = '0' + n/10%10;
        slots[4*i+2] = '0' + n%10;
        slots[4*i+3] = '\n';
    }
    slots[sizeof(slots)-1] = 0;
    lv_dropdown_set_options(presets.slots,slots);
    lv_dropdown_set_selected(presets.slots,presets.index>=PRESET_USER ? presets.index-PRESET_USER : 0);
    lv_obj_add_event_cb(presets.slots,update_destination,LV_EVENT_VALUE_CHANGED,NULL);
    lv_obj_add_event_cb(presets.field,update_destination,LV_EVENT_VALUE_CHANGED,NULL);
    update_destination(NULL);
}

static void preset_entry_action(lv_event_t *event) {
    if (presets.shield || presets.search || presets.waiting) return;
    unsigned command = (uintptr_t)lv_event_get_user_data(event);
    if (command < 2)
        queue_preset(NOYU_RECALL,(presets.index+(command ? 1 : PRESET_COUNT-1))%PRESET_COUNT);
    else if (presets.edited && !presets.saving) open_save_dialog();
}

static bool key_panel(const char *text, int key) {
    if (!presets.shield && !presets.search) return false;
    if (text) lv_textarea_add_text(presets.field,text);
    else if (key == LV_KEY_BACKSPACE) lv_textarea_delete_char(presets.field);
    else if (key == LV_KEY_ESC) lv_obj_send_event(presets.cancel,LV_EVENT_CLICKED,NULL);
    else if (key == LV_KEY_ENTER) lv_obj_send_event(presets.commit,LV_EVENT_CLICKED,NULL);
    return true;
}

static void sync_presets(const noyu_entry *entries,unsigned cursor,const char *name,
                         bool saving,bool edited,bool empty) {
    if (!*presets.options || memcmp(entries,presets.users,sizeof(presets.users))) {
        if (lv_dropdown_is_open(presets.selector)) lv_dropdown_close(presets.selector);
        memcpy(presets.users,entries,sizeof(presets.users));
        size_t used = 0;
        for (unsigned i = 0; i < PRESET_COUNT; ++i) {
            int n = snprintf(presets.options+used,sizeof(presets.options)-used,
                             "%s%03u  %s",i ? "\n" : "",i+1,slot_status(i));
            if (n < 0 || (size_t)n >= sizeof(presets.options)-used) break;
            used += n;
        }
        lv_dropdown_set_options_static(presets.selector,presets.options);
    }
    presets.index = cursor < PRESET_COUNT ? cursor : 0;
    presets.waiting = false;
    presets.edited = edited;
    presets.saving = saving;
    if (!lv_dropdown_is_open(presets.selector)) lv_dropdown_set_selected(presets.selector,presets.index);
    lv_obj_remove_state(presets.selector, LV_STATE_DISABLED);
    lv_obj_remove_state(presets.minus, LV_STATE_DISABLED);
    lv_obj_remove_state(presets.plus, LV_STATE_DISABLED);
    lv_obj_set_state(presets.save,LV_STATE_DISABLED,!edited || saving);
    char title[sizeof(presets.title)] = {0};
    snprintf(title,sizeof(title),"%03u  %s%s",presets.index+1,
             empty ? slot_status(presets.index) : name,edited ? "*" : "");
    if (memcmp(title,presets.title,sizeof(title))) {
        memcpy(presets.title,title,sizeof(title));
        lv_label_set_text(presets.title_label,presets.title);
    }
}
